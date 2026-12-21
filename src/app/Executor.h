#pragma once
#include "KeySpace.h"
#include "proto/RequestReader.h"
class Executor{
    KeySpace& ks;

    public:

    explicit Executor(KeySpace& ks) : ks(ks) { }

    std::string run(const Request& rg){


        std::string tag = rg.words[0];
        std::string cmd = rg.words[1];
        for(auto& i : cmd){
            i = toupper(i);
        }

        if(cmd == "GET"){

            auto v = ks.get(rg.words[2]);
            if(!v){
                return tag + " NO not-found\r\n";
            }
            return tag + " OK {" + std::to_string(v->size()) + "}\r\n" + *v + "\r\n";
        }else if(cmd == "PUT"){
            
            std::optional<int64_t> ttl;
            if(rg.words.size() == 5){
                ttl = std::stoll(rg.words[4]);
            }
            ks.put(rg.words[2],rg.value,ttl);
            return tag + " OK\r\n";
        }else if(cmd == "DEL"){

            if(!ks.del(rg.words[2])){
                return tag + " NO not-found\r\n";
            }
            return tag + " OK\r\n";
        }else if(cmd == "TOUCH"){

            std::optional<int64_t> ttl;
            if(isdigit(rg.words[3][0])){
                ttl = std::stoll(rg.words[3]);
            }
            if(!ks.touch(rg.words[2],ttl)){
                return tag + " NO not-found\r\n";
            }
            return tag + " OK\r\n";
        }else if(cmd == "TTL"){

            int64_t left = ks.ttl(rg.words[2]);
            if(left == NOT_FOUND){
                return tag + " NO not-found\r\n";
            }
            if(left == NO_TIMEOUT){
                return tag + " OK NEVER\r\n";
            }
            return tag + " OK " + std::to_string(left) + "\r\n";
        }else if(cmd == "SCAN"){

            size_t limit = SIZE_MAX;
            if(rg.words.size() == 5){
                limit = std::stoull(rg.words[4]);
            }
            auto keys = ks.scan(rg.words[2],limit);
            std::string out;
            for(auto& k : keys){
                out += "* KEY " + k + "\r\n";
            }
            return out + tag + " OK " + std::to_string(keys.size()) + "\r\n";
        }else if(cmd == "PING"){
            return tag + " OK PONG\r\n";
        }

        return tag + " NO not-implemented\r\n";
    }
};  