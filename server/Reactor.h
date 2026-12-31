#pragma once

#include "sys/PollSet.h"
#include "sys/Listener.h"
#include "sys/Stream.h"
#include "proto/RequestReader.h"
#include "sys/Buffer.h"
#include "app/KeySpace.h"
#include "proto/Recognizer.h"
#include "sys/ResultQueue.h"
#include "sys/Pipe.h"
#include "Jobs.h"
#include "sys/Channel.h"
#include <unordered_map>
#include "sys/Threads.h"
#include "app/Executor.h"
#include "app/Change.h"
#include "app/Watches.h"
#include "app/KSView.h"
struct Connection{
    Stream s;
    bool closing = false;
    RequestReader reader;
    Recognizer rq;
    Buffer b;


    uint64_t id;
    bool busy = false;
    std::deque<Request> waiting;

    std::unique_ptr<KSView> kview; 
    Connection(Stream s1, int id) : s(std::move(s1)), id(id) {}


};
class Reactor{
    Listener l;
    PollSet poller;
    std::unordered_map<int,Connection> mp;
    std::vector<int> brakes;
    Pipe pip;
    ResultQueue<Result> results;
    int queue_Size = 1024;
    int number_Workers = 10;
    Channel<Job> jobs;
    Watches watcher;
    bool verbose;
    KeySpace ks;
    Executor eex;
    

    void on_change(const Change& a){
        if(verbose) std::fprintf(stderr, "updated %s %s\n", a.reason.c_str(), a.key.c_str());
        Result r;
        r.fd = 0;
        r.id = 0;
        if(a.reason == "touch"){
            return;
        }
        r.text = "* EVENT " + a.reason + " " + a.key + "\r\n";
        r.key1 = a.key;
        results.push(std::move(r),pip);
    }
    std::vector<std::unique_ptr<Thread>> workers;
    int counter = 0;
    public:
    
    explicit Reactor(const std::string port, bool verbose) : l(Listener::open(port)), jobs(queue_Size), verbose(verbose), ks([this](const Change& c){on_change(c);}), eex(ks){
        l.set_nonblocking();
        poller.add(pip.read_fd());
        poller.add(l.get());


        for(int w = 1; w <= number_Workers; ++w){
            workers.push_back(std::make_unique<Thread>([this, w]{ work(w); }));
        }

        std::fprintf(stdout, "%u\n", l.port());
        std::fflush(stdout);
    }
    ~Reactor(){
        jobs.close();
    }

    void run(){
        while(1){
            for(auto p : poller.wait(-1)){
                if(p.fd == l.get()){
                    accept_all();

                }else if (pip.read_fd() == p.fd){
                    handle_Results();
                }
                else{
                    handle_Client(p);

                }
            }

            for(auto i : brakes){
                if(mp.find(i) != mp.end()){
                    watcher.drop(mp.at(i).id);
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
                mp.insert({p->get(),Connection(std::move(*p), ++counter)});

            }
        }
        void pump(int fd, Connection& c){
            while(!c.busy && !c.closing && !c.waiting.empty()){
                Request req = std::move(c.waiting.front());
                c.waiting.pop_front();

                Recognizer::Reply rp = c.rq.reply_to(req);
        
                if(rp.bad_rq || rp.close) {
                    if(c.kview) c.kview->fail();
                    c.b.append(rp.text);
                    poller.set_write(fd,1);
                    if(rp.close){
                        c.closing = 1;
                        c.waiting.clear();
                        break;
                    }
                }
                else{

                    std::string cmd = req.words[1];
                    for(auto& i : cmd){
                        i = toupper(i);
                    }
                    if(cmd == "WATCH"){
                        watcher.add(c.id, req.words[2]);
                        c.b.append(req.words[0] + " OK watching over " + req.words[2] + "\r\n");
                        poller.set_write(fd,1);
                    }else if(cmd == "UNWATCH"){
                        if(watcher.remove(c.id, req.words[2])) c.b.append(req.words[0] + " OK\r\n");
                        else c.b.append(req.words[0] + " NO not-watching\r\n");
                        poller.set_write(fd,1);
                    }else if(cmd == "BEGIN"){
                        if(c.kview) c.b.append(req.words[0] + " NO in-transaction\r\n");
                        else{
                            c.kview = std::make_unique<KSView>(ks);
                            c.b.append(req.words[0] + " OK\r\n");
                        }
                        poller.set_write(fd,1);
                    }else if(cmd == "ABORT"){
                        if(!c.kview) c.b.append(req.words[0] + " NO no-transaction\r\n");
                        else{
                            c.kview.reset();
                            c.b.append(req.words[0] + " OK\r\n");
                        }
                        poller.set_write(fd,1);
                    }else{
                        jobs.push({fd,c.id, std::move(req), std::move(c.kview)});
                        c.busy = true;
                    }
                 
                }
            }
        }
        void handle_Client(const Event& e){

           
            Connection& c = mp.at(e.fd);
            if(e.error){
                c.closing = 1;
                brakes.push_back(e.fd);
                return;
            }
            if(e.readable && !c.closing){
                try{
                    char chunk[4096];
                    while(auto n = c.s.try_recv(chunk, sizeof chunk)){
                        if(*n == 0){ c.closing = true; brakes.push_back(e.fd); break; }
                        c.reader.feed(chunk, *n);
                    }

                    while(auto req = c.reader.next()){
                        
                        c.waiting.push_back(std::move(*req));
                       
                    }

                    pump(e.fd,c);
                } catch(std::exception& ex){
                    c.closing = true; brakes.push_back(e.fd);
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
                    c.closing = true; brakes.push_back(e.fd);
                    std::fprintf(stderr, "client %d: %s\n", e.fd, ex.what());
                }
                
            }   
        
        }
        

        void handle_Results(){

            pip.drain();

            std::deque<Result> d = results.take_all();

            for(auto& i : d){

                if(i.fd == 0 && i.id == 0){
                    for(auto& [fd, c] : mp){
                        if(c.closing) continue;
                        if(!watcher.wants(c.id, i.key1)) continue;

                        c.b.append(i.text);
                        poller.set_write(fd, true);
                    }
                }
                else{
                    auto it = mp.find(i.fd);
                    if(it == mp.end() || it->second.id != i.id) continue;

                    Connection& c = it->second;
                    c.b.append(i.text);
                    poller.set_write(i.fd, true);
                    
                    c.kview = std::move(i.kview);
                    c.busy = false;
                    pump(i.fd, c);
                }
            }

        }

        void work(int w){
            while(auto job = jobs.pop()){
                
                std::string text = eex.run(job->rq, job->kview);                     
                results.push(Result{job->fd, job->id, std::move(text), "", std::move(job->kview)}, pip); 
            }   
        }

};