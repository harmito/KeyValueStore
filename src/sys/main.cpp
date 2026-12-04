#include <iostream>
#include "Descriptor.h"
#include "syserror_handler.h"

int main(){

    try{
        desc d(sys_check(close(-1),"close"));
    }catch (std::exception& e){
        std::cout << e.what() << '\n';
    }
}