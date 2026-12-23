#pragma once
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "sys/Lock.h"
#include "app/Glob.h"
#include "sys/Threads.h"
#include <set>
#include "sys/CondVar.h"
#include "Change.h"


struct element{
    std::string value;
    std::optional<int64_t> deadline;
};
class KeySpace{
    Mutex m;


    #define NOT_FOUND -1
    #define NO_TIMEOUT -2
    #define OK 1
    #define NO 0
    std::map<std::string,element , std::less<>> data;
    std::set<std::pair<int64_t,std::string>> due;
    CondVar cv;
    bool stopping = false;


    std::function<void(const Change& c)> hook;
    std::unique_ptr<Thread> Ticker;


    bool del_timeout(int64_t now){
        
        while(!due.empty() && due.begin()->first <= now){
            auto it = data.find(due.begin()->second);
            hook({due.begin()->second, "expire"});
            due.erase(due.begin());
            
            if(it != data.end()){
                data.erase(it);
            }
        }
        return true;
    }
    public:

    KeySpace(std::function<void(const Change&)> h) : hook(std::move(h)){
        Ticker = std::make_unique<Thread>([this]{ expire_loop(); });
    }
    ~KeySpace(){
        stop();
    }
    void put(const std::string& k, std::string v,std::optional<int64_t> ttl){
        Lock l(m);
        int64_t now = now_ms();

        del_timeout(now);
    
        element e = {std::move(v), (ttl ? *ttl + now : ttl)};

        if(data.find(k) != data.end()){
            element& p = data.at(k);
            if(p.deadline){
                due.erase(due.find({*p.deadline,k}));
            }
        }
        data.insert_or_assign(k, e);
        if(ttl) {
            int64_t deadline = *ttl + now;
            auto [pos,_] = due.insert({deadline,k});
            if(pos == due.begin()){
                cv.signal();
            }
        }
        hook({k, "put"});
        del_timeout(now);
    }
  
    std::optional<std::string> get(const std::string& k){
        Lock l(m);

        del_timeout(now_ms());
        auto it = data.find(k);
        if(it == data.end()) return std::nullopt;

        
        return it->second.value;
    }

    bool del(const std::string& k){
        Lock l(m);
        del_timeout(now_ms());
        auto it = data.find(k);
        if (it == data.end()) return false;
        if (it->second.deadline) due.erase({*it->second.deadline, k});
        data.erase(it);
        hook({k, "del"});
        return true;
    }


   
    
    std::vector<std::string> scan(std::string_view pattern, size_t limit){
        std::string_view prefix = pattern.substr(0, pattern.find_first_of("*?"));
        std::vector<std::string> out;
        Lock l(m);

        del_timeout(now_ms());
        for(auto it = data.lower_bound(prefix);
            it != data.end() && it->first.starts_with(prefix) && out.size() < limit; ++it){
            if(glob_match(pattern, it->first)) out.push_back(it->first);
        }
        return out;
    }


    bool touch(const std::string& k, std::optional<int64_t> ttl){

        Lock l(m);
        int64_t now = now_ms();
        del_timeout(now);
        auto it = data.find(k);
        if (it == data.end()) return 0;

        if (it->second.deadline) due.erase({*it->second.deadline, k});
        if (ttl) {
            int64_t d = now + *ttl;
            it->second.deadline = d;
            auto [pos, _] = due.insert({d, k});
            if (pos == due.begin()) cv.signal();
        } else {
            it->second.deadline = std::nullopt;
        }
        hook({k, "touch"});
        return 1; // ok
    }

    int64_t ttl(const std::string& k){
        Lock l(m);


        int64_t now = now_ms();
        del_timeout(now);
        if(data.find(k) == data.end()){
            return NOT_FOUND;
        }

        element& e = data.at(k);
        if(!e.deadline){
            return NO_TIMEOUT;
        }

        return *e.deadline - now;
    }
   


    inline int64_t now_ms() {
        timespec t{};
        sys_check(clock_gettime(CLOCK_MONOTONIC, &t), "clock_gettime");
        return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
    }
    void expire_loop(){

        Lock l(m);
        while(!stopping){
            del_timeout(now_ms());
            if(due.empty()){
                cv.wait(l);
            }else{
                cv.wait_until(l, due.begin()->first);
            }
        }
    }

    void stop(){
        Lock l(m);
        stopping = true;
        cv.signal();
    }
};
