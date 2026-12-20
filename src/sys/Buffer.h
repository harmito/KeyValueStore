#pragma once
#include <string>

class Buffer{
    size_t start=0;
    std::string s;

    public:
    void append(std::string_view s1){
        s += s1;
    }
    std::string_view data(){
        return std::string_view(s.data() + start,s.size() - start);
    }
    void consume(size_t n){
        start += n;
        if(start >= s.size()){
            start = 0;
            s.clear();
        }else if(start >= (size_t)s.size()/2){ //moving the start at the beginning to reduce memory consumption
            s.erase(0,start);
            start = 0;
        }
    
    }
    bool empty(){
        return start == s.size();
    }
};