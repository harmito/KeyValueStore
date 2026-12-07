#pragma once
#include <deque>
#include "Lock.h"
#include "CondVar.h"
#include <optional>
template<class T>
class Channel{  
    std::deque<T> c;
    CondVar not_empty, not_full;
    size_t capacity;
    Mutex m;
    bool closed;
    public:

    explicit Channel(size_t capacity) : capacity(capacity){
        closed = false;
        
    }
    void push(T s){
        Lock l(m);
        while(c.size() == capacity &&!closed) not_full.wait(l);
        if(closed) throw std::runtime_error("push on a closed Channel");
        c.push_back(std::move(s));
        not_empty.signal();
    }

    void close(){
        {
            Lock l(m);
            closed = true;
        }
        not_empty.broadcast();
        not_full.broadcast();
    }
    std::optional<T> pop(){
        Lock l(m);
        while((int)c.size() == 0 && !closed) not_empty.wait(l);

        if(c.size() == 0){
            return std::nullopt;
        }
        T client1 = std::move(c.front());
        c.pop_front();
        not_full.signal();
        return client1;
  
    }




};