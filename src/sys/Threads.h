#pragma once

#include <pthread.h>
#include <functional>
#include <memory>
#include <iostream>
#include <cstring>
#include <cstdio>
#include <system_error>
class Thread{

    pthread_t t;
    std::unique_ptr<std::function<void()>>job;
    public:

    explicit Thread(std::function<void()> job1) {
        job = std::make_unique<std::function<void()>>(std::move(job1));
        if(int rc = pthread_create(&t, nullptr, Thread::c,job.get()); rc != 0){
            throw std::system_error(rc,std::generic_category(),"pthread_create");
        }
    }
    ~Thread(){
        int rc = pthread_join(t, nullptr);
        if(rc!=0){
            std::fprintf(stderr,"pthread_join: %s\n", std::strerror(rc));
        }
    }
    static void* c(void* p){
        auto* f = static_cast<std::function<void()>*>(p);
        try{
            (*f)();
           
        }catch(std::exception& e){
            std::fprintf(stderr,"call function failed");
        }
         return nullptr;
    }

    Thread(const Thread& oth) = delete;
    Thread& operator= (const Thread& oth)= delete;
};

