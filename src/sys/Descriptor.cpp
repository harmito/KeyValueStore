#include "Descriptor.h"


desc::~desc(){if (d!=-1) close(d);}

desc::desc(desc&& other) noexcept : d(other.d){
    other.d = -1;
}
int desc::get() const { return d; }
desc& desc::operator = (desc&& other){
    d = other.d;
    other.d = -1;
    return *this;
}
int desc::get(){
    return d;
}