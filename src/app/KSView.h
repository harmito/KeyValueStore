#pragma once

#include <charconv>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include "app/Glob.h"
#include "KeySpace.h"

class KSView{
    KeySpace& ks;
    std::map<std::string,Entry> data;
    bool failed = false;

    Entry& load(const std::string& k){
        auto it = data.find(k);
        if(it != data.end()) return it->second;

        Entry x;
        x.e = ks.get_key(k);
        x.version = (x.e ? x.e->version : 0);
        return data[k] = std::move(x);
    }

    bool alive(const Entry& x, int64_t now){
        if(!x.e) return false;
        return !x.e->deadline || *x.e->deadline > now;
    }
    public:

    explicit KSView(KeySpace& ks): ks(ks){}

    void put(const std::string& k, std::string v,std::optional<int64_t> ttl){
        element e = {std::move(v), (ttl ? *ttl + ks.now_ms() : ttl)};

        Entry& x = data[k];
        x.e = std::move(e);
        x.reason = "put";
    }

    bool insert(const std::string& k, std::string v,std::optional<int64_t> ttl){
        Entry& x = load(k);
        if(alive(x, ks.now_ms())){
            failed = true;
            return false;
        }
        put(k, std::move(v), ttl);
        return true;
    }

    bool replace(const std::string& k, std::string v,std::optional<int64_t> ttl){
        Entry& x = load(k);
        if(!alive(x, ks.now_ms())){
            failed = true;
            return false;
        }
        put(k, std::move(v), ttl);
        return true;
    }

    std::string incrby(const std::string& k, int64_t amount, int64_t& sum){
        Entry& x = load(k);
        if(!alive(x, ks.now_ms())) x.e = element{"0", std::nullopt};

        const std::string& v = x.e->value;
        int64_t old = 0;
        auto [end, ec] = std::from_chars(v.data(), v.data() + v.size(), old);
        if(ec != std::errc() || end != v.data() + v.size()){
            failed = true;
            return "not-integer";
        }
        if(__builtin_add_overflow(old, amount, &sum)){
            failed = true;
            return "overflow";
        }
        x.e->value = std::to_string(sum);
        x.reason = "put";
        return "";
    }

    std::optional<std::string> get(const std::string& k){
        Entry& x = load(k);
        if(!alive(x, ks.now_ms())) return std::nullopt;

        return x.e->value;
    }

    bool del(const std::string& k){
        Entry& x = load(k);
        if(!alive(x, ks.now_ms())){
            failed = true;
            return false;
        }
        x.e.reset();
        x.reason = "del";
        return true;
    }

    bool touch(const std::string& k, std::optional<int64_t> ttl){
        int64_t now = ks.now_ms();
        Entry& x = load(k);
        if(!alive(x, now)){
            failed = true;
            return false;
        }
        x.e->deadline = (ttl ? *ttl + now : ttl);
        if(x.reason.empty()) x.reason = "touch";
        return true;
    }

    int64_t ttl(const std::string& k){
        int64_t now = ks.now_ms();
        Entry& x = load(k);
        if(!alive(x, now)) return NOT_FOUND;
        if(!x.e->deadline) return NO_TIMEOUT;

        return *x.e->deadline - now;
    }

    std::vector<std::string> scan(const std::string& pattern, size_t limit){
        if(!has_changes()) return ks.scan(pattern, limit);

        int64_t now = ks.now_ms();
        auto keys = ks.scan(pattern, SIZE_MAX);
        std::set<std::string> all(keys.begin(), keys.end());
        for(auto& [k, x] : data){
            if(x.reason.empty()) continue;
            if(!alive(x, now)) all.erase(k);
            else if(glob_match(pattern, k)) all.insert(k);
        }

        std::vector<std::string> out;
        for(auto& k : all){
            if(out.size() == limit) break;
            out.push_back(k);
        }
        return out;
    }

    bool has_changes(){
        for(auto& [k, x] : data){
            if(!x.reason.empty()) return true;
        }
        return false;
    }

    void fail(){ failed = true; }
    bool has_failed(){ return failed; }
    bool commit(){ return ks.commit(data); }
};
