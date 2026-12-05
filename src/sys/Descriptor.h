#pragma once
#include <iostream>
#include <unistd.h>
class desc{
    int d;
    public:
    explicit desc(const int d) : d(d){};
    explicit desc(){
        d = -1;
    };
  
    ~desc();
    desc(const desc&) = delete;
    desc& operator=(const desc&) = delete;
    desc(desc&& other) noexcept;
    desc& operator=(desc&&) noexcept;
    int get() const;
};