#pragma once
#include "AddressList.h"
#include <sys/socket.h>
#include "Descriptor.h"
#include "syserror_handler.h"
#include <system_error>
#include "Stream.h"

class Listener{
    desc skd;
    public:

  
    explicit Listener(desc a): skd(std::move(a)){}
    static Listener open(std::string path){
        AList al(path);
        for(const auto& p : al){
            desc sk = desc(socket(p.ai_family,p.ai_socktype,p.ai_protocol));
            if(sk.get() == -1){
                continue;
            }
            int one = 1;
            setsockopt(sk.get(), SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
            if(bind(sk.get(), p.ai_addr, p.ai_addrlen) == -1){

                continue;
            }
            
            if(listen(sk.get(),5) != -1){
                Listener pl(std::move(sk));
                return pl;
            }
        }
        throw std::runtime_error("couldn't find anything to listen to");
    }

    int err(){
        return (skd.get() == -1);
    }
    Stream accept(){
        sockaddr_storage peer{};
        socklen_t len = sizeof peer;

        Stream sd(sys_check(::accept(skd.get(),reinterpret_cast<sockaddr*>(&peer),&len),"accept"));
        return sd;
    }
    
};  