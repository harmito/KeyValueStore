#pragma once

#include "sys/PollSet.h"
#include "sys/Listener.h"
#include "sys/Stream.h"
#include "proto/RequestReader.h"
#include "sys/Buffer.h"
#include "app/KeySpace.h"
#include "proto/Recognizer.h"
#include <unordered_map>

struct Connection{
    Stream s;
    bool closing = false;
    RequestReader reader;
    Recognizer rq;
    Buffer b;

    Connection(Stream s1) : s(std::move(s1)){}
};
class Reactor{
    Listener l;
    PollSet poller;
    std::unordered_map<int,Connection> mp;
    std::vector<int> brakes;

    public:
    
    explicit Reactor(const std::string port) : l(Listener::open(port)){
        l.set_nonblocking();
        poller.add(l.get());
    }

    void run(){
        while(1){
            for(auto p : poller.wait(-1)){
                if(p.fd == l.get()){
                    accept_all();
                }else{
                    handle_Client(p);

                }
            }

            for(auto i : brakes){
                if(mp.find(i) != mp.end()){
                    mp.erase(i);
                    poller.remove(i);
                }
            }
            brakes.clear();
        }
    }

    private:
        void accept_all(){

            while(auto p = l.try_accept()){
                poller.add(p->get());
                mp.insert({p->get(),Connection(std::move(*p))});

            }
        }
        void handle_Client(const Event& e){

           
            Connection& c = mp.at(e.fd);
            if(e.error){
                c.closing = 1;
                brakes.push_back(e.fd);
                return;
            }
            if(e.readable){
                try{
                    char chunk[4096];
                    while(auto n = c.s.try_recv(chunk, sizeof chunk)){
                        if(*n == 0){ c.closing = true; brakes.push_back(e.fd); break; }
                        c.reader.feed(chunk, *n);
                    }

                    while(auto req = c.reader.next()){
                        
                        Recognizer::Reply rp = c.rq.reply_to(*req);
                
                        if(rp.bad_rq || rp.close) {
                            c.b.append(rp.text);
                            poller.set_write(e.fd,1);
                        }
                        if(rp.close){
                            c.closing = 1;
                            //brakes.push_back(e.fd);
                            break;
                        }
                    }
                } catch(std::exception& ex){
                    std::fprintf(stderr, "client %d: %s\n", e.fd, ex.what());
                }
            }

            if(e.writable){
                try{
                    if(auto snd = c.s.try_send(c.b.data())){
                        c.b.consume(*snd);
                    }
                    if(c.b.empty()){
                        poller.set_write(e.fd,0);
                        if(c.closing) brakes.push_back(e.fd);
                    }
                } catch(std::exception& ex){
                    std::fprintf(stderr, "client %d: %s\n", e.fd, ex.what());
                }
                
            }   
        
        }
    

};