#pragma once

#include <map>
#include <iostream>
#include <set>
#include "Glob.h"
class Watches{
    std::map<int64_t, std::set<std::string>> patterns;    
    public:
    void add(int64_t id, const std::string& pattern){
        patterns[id].insert(pattern);
    }
    bool remove(int64_t id, const std::string& pattern){
        if(patterns.find(id) != patterns.end()){
            if(patterns[id].find(pattern) != patterns[id].end()){
                patterns[id].erase(pattern);
                return true;
            }
            return false;
        }
        return false;
    } 
    void drop(int64_t id){
        if(patterns.find(id) != patterns.end()){
            patterns.erase(id);
        }
    }                 
    bool wants(int64_t id, std::string_view key){
        if(patterns.find(id) != patterns.end()){
            for(auto i : patterns[id]){
                if(glob_match(i,key)) return true;
            }
        }
        return false;
    }
};