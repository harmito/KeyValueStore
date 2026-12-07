#pragma once
#include "Lock.h"

class CondVar{
    pthread_cond_t raw;
    public:

    CondVar(){
        if(int rc = pthread_cond_init(&raw, nullptr); rc != 0){
            throw std::system_error(rc, std::generic_category(), "pthread_cond_init");
        }
    }
    ~CondVar(){
        if(int rc = pthread_cond_destroy(&raw); rc != 0){
            std::fprintf(stderr, "pthread_cond_destroy: %s\n", std::strerror(rc));
        }
    }

    void wait(Lock& l){
        if(int rc = pthread_cond_wait(&raw, l.mutex().native()); rc != 0){
            throw std::system_error(rc, std::generic_category(), "pthread_cond_wait");
        }
    }
    void signal(){
        pthread_cond_signal(&raw);
    }
    void broadcast(){
        pthread_cond_broadcast(&raw);
    }

    CondVar(const CondVar&) = delete;
    CondVar& operator=(const CondVar&) = delete;
    CondVar(CondVar&&) = delete;
    CondVar& operator=(CondVar&&) = delete;
};
