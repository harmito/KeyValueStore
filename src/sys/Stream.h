#pragma once
#include "AddressList.h"
#include <sys/socket.h>
#include "Descriptor.h"
#include "syserror_handler.h"
#include <system_error>
#include <cstring>
#include <string_view>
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
};