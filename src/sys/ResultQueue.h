#pragma once

#include <deque>
#include "Lock.h"
#include "Pipe.h"
template<class T>  class ResultQueue{
    std::deque<T> c;
    
    Mutex m;
    public:

    void push(T s, Pipe& pipe){
        Lock l(m);
        pipe.notify();
        c.push_back(std::move(s));
        
    }
    std::deque<T> take_all(){
        std::deque<T> out;
        {
            Lock l(m);
            out.swap(c);
        }
        return out;
    }
};