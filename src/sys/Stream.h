#pragma once
#include "AddressList.h"
#include <sys/socket.h>
#include "Descriptor.h"
#include "syserror_handler.h"
#include <system_error>
#include <cstring>
#include <string_view>
#include <optional>
#include <fcntl.h>
class Stream{
    desc sd;

    public:
    explicit Stream(desc a): sd(std::move(a)){}
    explicit Stream(int a){
        desc pl(a);
        sd = std::move(pl);
    }

    int get() const{
        return sd.get();
    }
    int err(){
        return (sd.get() == -1);
    }

    static Stream  connect(const AList& lista){
        for(const auto& p : lista){
            try{
                Stream sd(sys_check(socket(p.ai_family,p.ai_socktype,p.ai_protocol),"socket"));
                sys_check(::connect(sd.get(),p.ai_addr,p.ai_addrlen),"connect");

                return sd;
            } catch(std::system_error& e){
                //ignore this for now
            }
        }
        throw std::runtime_error("couldn't connect to anything");
    }
    std::optional<ssize_t> try_send(std::string_view buf){
        ssize_t a = send(sd.get(),buf.data(),buf.size(),MSG_NOSIGNAL);

        if(a == -1 && (errno == EAGAIN || errno == EINTR || errno == EWOULDBLOCK)){
            return std::nullopt;
        }else if(a == -1){
            sys_check(a,"send");
        }
        return a;

    }
    void send_all(std::string_view data){
        int total = data.size();
       
        const char* buf = data.data();
        while(total){
            try{
                int a = sys_check(send(sd.get(), buf, total,MSG_NOSIGNAL),"send");
            
            
                buf += a;
                total -= a;
            }catch(std::system_error& e){
                if(e.code().value() == EINTR){}
                else throw;
            }
            
        }
    }
    size_t recv_some(char* buf, size_t cap){
        while(1){
            try{
                int n = sys_check(recv(sd.get(),buf,cap,0),"recv");
                return n;
            }catch(std::system_error& e){
                if(e.code().value() == EINTR){
                    
                    //retry
                }
                else throw; //else throw so recv_some only returns a >= 0 value
            }
        }
    }
    std::optional<size_t> try_recv(char* buf, size_t cap){
        ssize_t n = recv(sd.get(),buf,cap,0);

        if(n == -1 && (errno == EAGAIN || errno == EINTR || errno == EWOULDBLOCK)){
            return std::nullopt;
        }else if(n == -1){
            sys_check(n,"recv");
        }
        return n;
    }

    void set_nonblocking(){
        int flags = sys_check(fcntl(sd.get(), F_GETFL),"fcntl");           // read the current flags
        sys_check(fcntl(sd.get(), F_SETFL, flags | O_NONBLOCK),"fcntl");   // add one, keep the others
    }
};