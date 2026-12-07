#pragma once

#include <pthread.h>
#include <cstdio>
#include <cstring>
#include <system_error>

class Mutex{
    pthread_mutex_t raw;
    public:

    Mutex(){
        pthread_mutexattr_t attr;
        pthread_mutexattr_init(&attr);
        pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK);
        int rc = pthread_mutex_init(&raw, &attr);
        pthread_mutexattr_destroy(&attr);
        if(rc != 0){
            throw std::system_error(rc, std::generic_category(), "pthread_mutex_init");
        }
    }
    ~Mutex(){
        if(int rc = pthread_mutex_destroy(&raw); rc != 0){
            std::fprintf(stderr, "pthread_mutex_destroy: %s\n", std::strerror(rc));
        }
    }

    void lock(){
        if(int rc = pthread_mutex_lock(&raw); rc != 0){
            throw std::system_error(rc, std::generic_category(), "pthread_mutex_lock");
        }
    }
    void unlock(){
        if(int rc = pthread_mutex_unlock(&raw); rc != 0){
            std::fprintf(stderr, "pthread_mutex_unlock: %s\n", std::strerror(rc));
        }
    }
    pthread_mutex_t* native(){
        return &raw;
    }

    Mutex(const Mutex&) = delete;
    Mutex& operator=(const Mutex&) = delete;
    Mutex(Mutex&&) = delete;
    Mutex& operator=(Mutex&&) = delete;
};

class Lock{
    Mutex& m;
    public:

    explicit Lock(Mutex& m) : m(m){
        m.lock();
    }
    ~Lock(){
        m.unlock();
    }
    Mutex& mutex(){
        return m;
    }

    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};
