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
             
            if(listen(sk.get(),SOMAXCONN) != -1){
                Listener pl(std::move(sk));
                return pl;
            }
        }
        throw std::runtime_error("couldn't find anything to listen to");
    }

    int get(){
        return skd.get();
    }
    int err(){
        return (skd.get() == -1);
    }
    std::optional<Stream> try_accept(){
        sockaddr_storage peer{};
        socklen_t len = sizeof peer;
        int a = ::accept(skd.get(),reinterpret_cast<sockaddr*>(&peer),&len);
        if(a == -1 && (errno == EAGAIN || errno == EINTR || errno == ECONNABORTED || errno == EWOULDBLOCK)){
            return std::nullopt;
        }else if(a == -1){
            sys_check(a,"accept");
        }
        Stream sd(a);
        sd.set_nonblocking();
        return sd;
    }
    Stream accept(){
        sockaddr_storage peer{};
        socklen_t len = sizeof peer;

        Stream sd(sys_check(::accept(skd.get(),reinterpret_cast<sockaddr*>(&peer),&len),"accept"));
        return sd;
    }
    
    uint64_t port(){
        sockaddr_in a{};
        socklen_t n = sizeof a;

        getsockname(skd.get(), (sockaddr*)&a, &n);
        return ntohs(a.sin_port);
    }

    void set_nonblocking(){
        int flags = sys_check(fcntl(skd.get(), F_GETFL),"fcntl");           // read the current flags
        sys_check(fcntl(skd.get(), F_SETFL, flags | O_NONBLOCK),"fcntl");   // add one, keep the others
    }
};  