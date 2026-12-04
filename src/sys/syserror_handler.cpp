#include "syserror_handler.h"


int sys_check(int status, const char* call){
    if(status == -1){
        throw std::system_error(errno, std::generic_category(), call);
    }
    return status;
} 