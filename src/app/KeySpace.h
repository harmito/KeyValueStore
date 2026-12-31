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
#include "sys/syserror_handler.h"

struct element{
    std::string value;
    std::optional<int64_t> deadline;
    uint64_t version = 0;
};

struct Entry{
    std::optional<element> e;
    std::optional<uint64_t> version;
    std::string reason;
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
    uint64_t last_version = 0;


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

    void apply(const std::string& k, const Entry& x){
        auto it = data.find(k);
        if(it == data.end() && !x.e) return;

        if(it != data.end() && it->second.deadline){
            due.erase({*it->second.deadline, k});
        }

        if(x.e){
            element e = *x.e;
            e.version = ++last_version;
            if(e.deadline){
                auto [pos, _] = due.insert({*e.deadline, k});
                if(pos == due.begin()) cv.signal();
            }
            data.insert_or_assign(k, std::move(e));
        }else{
            data.erase(it);
        }
        hook({k, x.reason});
    }
    public:

    KeySpace(std::function<void(const Change&)> h) : hook(std::move(h)){
        Ticker = std::make_unique<Thread>([this]{ expire_loop(); });
    }
    ~KeySpace(){
        stop();
    }
    std::optional<element> get_key(const std::string& k){
        Lock l(m);

        del_timeout(now_ms());
        auto it = data.find(k);
        if(it == data.end()) return std::nullopt;

        return it->second;
    }

    bool commit(const std::map<std::string,Entry>& view){
        Lock l(m);
        del_timeout(now_ms());

        for(auto& [k, x] : view){
            if(!x.version) continue;
            auto it = data.find(k);
            uint64_t now_version = (it == data.end() ? 0 : it->second.version);
            if(now_version != *x.version) return false;
        }

        for(auto& [k, x] : view){
            if(!x.reason.empty()) apply(k, x);
        }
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
