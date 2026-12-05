#pragma once
#include <netdb.h>
#include <iostream>
#include <string>
#include <stdexcept>
struct ALIterator{
    addrinfo* nod;
    explicit ALIterator(addrinfo* start) : nod(start){}
    addrinfo& operator*() const {return *nod;}
    ALIterator& operator++() {nod = nod->ai_next; return *this;}
    bool operator != (const ALIterator& o) const{
        return nod != o.nod;
    }
};
class AList{
    addrinfo hints{};
    addrinfo* res = nullptr;
    public:
    explicit AList(const std::string path, const std::string port){
        hints.ai_family   = AF_UNSPEC; 
        hints.ai_socktype = SOCK_STREAM;

        int rc = getaddrinfo(path.c_str(), port.c_str(),&hints,&res);
        if(rc != 0){
            throw std::runtime_error("getaddrinfo: " + std::string(gai_strerror(rc)));
        }
    };
    explicit AList(const std::string port){
        hints.ai_family   = AF_INET; 
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_flags = AI_PASSIVE;
        int rc = getaddrinfo(nullptr, port.c_str(),&hints,&res);
        if(rc != 0){
            throw std::runtime_error("getaddrinfo: " + std::string(gai_strerror(rc)));
        }
    }
    ~AList(){
        if(res != nullptr) freeaddrinfo(res);
    }

    AList(const AList& oth) = delete;
    AList(AList&& oth) noexcept{
        if(res != oth.res){
            if(res != nullptr) freeaddrinfo(res);
            res = oth.res;
            
            oth.res = nullptr;
        }
    }
    AList& operator = (AList&& oth) noexcept{
        if(res == oth.res) return *this;
        if(res != nullptr) freeaddrinfo(res);
        res = oth.res;
        
        oth.res = nullptr;
        return *this;
    }
    AList& operator=(const AList& oth) = delete;
    ALIterator begin() const {
        return ALIterator(res);
    }
    ALIterator end() const{
        return ALIterator(nullptr);
    }

};