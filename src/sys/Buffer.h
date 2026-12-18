#pragma once
#include <string>

class Buffer{
    size_t start=0;
    std::string s;

    public:
    void append(std::string_view s1){
        s += s1;
    }
    std::string data(){
        return s.substr(start);
    }
    void consume(size_t n){
        start += n;
        if(start >= s.size()){
            start = 0;
            s.clear();
        }
    
    }
    bool empty(){
        return start == s.size();
    }
};