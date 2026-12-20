#pragma once
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "sys/Lock.h"
#include "app/Glob.h"

class KeySpace{
    Mutex m;
    std::map<std::string, std::string, std::less<>> data;

    public:
    void put(const std::string& k, std::string v){
        Lock l(m);
        data.insert_or_assign(k, std::move(v));
    }

    std::optional<std::string> get(const std::string& k){
        Lock l(m);
        auto it = data.find(k);
        if(it == data.end()) return std::nullopt;
        return it->second;
    }

    bool del(const std::string& k){
        Lock l(m);
        return data.erase(k) == 1;
    }

    std::vector<std::string> scan(std::string_view pattern, size_t limit){
        std::string_view prefix = pattern.substr(0, pattern.find_first_of("*?"));
        std::vector<std::string> out;
        Lock l(m);
        for(auto it = data.lower_bound(prefix);
            it != data.end() && it->first.starts_with(prefix) && out.size() < limit; ++it){
            if(glob_match(pattern, it->first)) out.push_back(it->first);
        }
        return out;
    }
};
