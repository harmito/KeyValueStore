#pragma once
#include "Lock.h"

class CondVar{
    pthread_cond_t raw;
    public:

    CondVar(){
        pthread_condattr_t attr;
        pthread_condattr_init(&attr);
        pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
        int rc = pthread_cond_init(&raw, &attr);
        pthread_condattr_destroy(&attr);
        if (rc != 0) {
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

    bool wait_until(Lock& l, int64_t deadline_ms){
        timespec t{deadline_ms/1000,(deadline_ms % 1000) * 1000000};
        int rc = pthread_cond_timedwait(&raw,l.mutex().native(),&t);
        if(rc == 0) return true;
        if(rc == ETIMEDOUT) return false;
        throw std::system_error(rc, std::generic_category(), "pthread_cond_timedwait");
    }
    CondVar(const CondVar&) = delete;
    CondVar& operator=(const CondVar&) = delete;
    CondVar(CondVar&&) = delete;
    CondVar& operator=(CondVar&&) = delete;
};
