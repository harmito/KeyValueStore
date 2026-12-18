#pragma once
// jomad, Layer 0: one acceptor thread, N worker threads, a Channel between them.

#include "proto/Recognizer.h"
#include "proto/RequestReader.h"
#include "sys/Channel.h"
#include "sys/Listener.h"
#include "sys/Threads.h"

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

// One accepted connection on its way to a worker: the socket plus a number for the logs.
struct Client{
    long id;
    Stream stream;
};

class Server{
    Listener listener;
    Channel<Client> pending;                        // accepted, waiting for a free worker
    std::vector<std::unique_ptr<Thread>> workers;   // declared after pending, so destroyed (joined) before it
    long next_id = 1;                               // only the acceptor touches it

    public:

    Server(const std::string& port, int nworkers, size_t queue_capacity)
        : listener(Listener::open(port)), pending(queue_capacity){
        for(int w = 1; w <= nworkers; ++w){
            workers.push_back(std::make_unique<Thread>([this, w]{ work(w); }));
        }
        std::fprintf(stdout, "%u\n", listener.port());
        std::fflush(stdout);

        
    }

    // Stop handing out clients; ~Thread then waits for each worker to finish its current one.
    ~Server(){
        pending.close();
    }

    // The acceptor: take a connection, hand it to the workers, repeat.
    void run(){
        while(true){
            Stream s = listener.accept();
            long id = next_id++;
            std::fprintf(stderr, "client %ld: connected, waiting for a worker\n", id);
            pending.push(Client{id, std::move(s)});
        }
    }

    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    uint16_t get_port(){
        return listener.port();
    }
    private:

    // A worker: serve one client at a time until the Channel is closed.
    void work(int w){
        while(auto c = pending.pop()){
            std::fprintf(stderr, "client %ld: served by worker %d\n", c->id, w);
            try{
                serve(c->stream);
                std::fprintf(stderr, "client %ld: left\n", c->id);
            }catch(const std::exception& e){
                std::fprintf(stderr, "client %ld: dropped (%s)\n", c->id, e.what());
            }
        }   // c's Stream is destroyed here, which closes the socket
    }

    // Feed whatever arrives to the reader and answer every complete request, until the client closes.
    void serve(Stream& s){
        RequestReader reader;                       // one per connection: it holds this client's partial request
        Recognizer recognizer;                      // one per connection: it remembers HELLO
        char chunk[4096];
        while(true){
            size_t n = s.recv_some(chunk, sizeof chunk);
            if(n == 0) return;                      // the client closed the connection
            reader.feed(chunk, n);

            while(auto req = reader.next()){
                Recognizer::Reply reply = recognizer.reply_to(*req);
                s.send_all(reply.text);
                if(reply.close) return;             // QUIT, or a framing error the stream can't recover from
            }
        }
    }
};
