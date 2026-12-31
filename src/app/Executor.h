#pragma once
#include "KeySpace.h"
#include "proto/RequestReader.h"
#include "KSView.h"
class Executor{
    KeySpace& ks;

    public:

    explicit Executor(KeySpace& ks) : ks(ks) { }

    std::string run(const Request& rg, std::unique_ptr<KSView>& kview){

        std::string tag = rg.words[0];
        std::string cmd = rg.words[1];
        for(auto& i : cmd){
            i = toupper(i);
        }

        if(cmd == "COMMIT"){
            if(!kview) return tag + " NO no-transaction\r\n";

            std::unique_ptr<KSView> v = std::move(kview);
            if(v->has_failed()) return tag + " NO failed\r\n";
            if(!v->commit()) return tag + " NO conflict\r\n";
            return tag + " OK\r\n";
        }

        if(kview) return run_on(*kview, tag, cmd, rg);

        while(1){
            KSView v(ks);
            std::string reply = run_on(v, tag, cmd, rg);
            if(!v.has_changes() || v.commit()) return reply;
        }
    }

    private:

    std::string run_on(KSView& view, const std::string& tag, const std::string& cmd, const Request& rg){

        if(cmd == "GET"){

            auto v = view.get(rg.words[2]);
            if(!v){
                return tag + " NO not-found\r\n";
            }
            return tag + " OK {" + std::to_string(v->size()) + "}\r\n" + *v + "\r\n";
        }else if(cmd == "PUT"){
            
            std::optional<int64_t> ttl;
            if(rg.words.size() == 5){
                ttl = std::stoll(rg.words[4]);
            }
            view.put(rg.words[2],rg.value,ttl);
            return tag + " OK\r\n";
        }else if(cmd == "INSERT"){

            std::optional<int64_t> ttl;
            if(rg.words.size() == 5){
                ttl = std::stoll(rg.words[4]);
            }
            if(!view.insert(rg.words[2],rg.value,ttl)){
                return tag + " NO exists\r\n";
            }
            return tag + " OK\r\n";
        }else if(cmd == "REPLACE"){

            std::optional<int64_t> ttl;
            if(rg.words.size() == 5){
                ttl = std::stoll(rg.words[4]);
            }
            if(!view.replace(rg.words[2],rg.value,ttl)){
                return tag + " NO not-found\r\n";
            }
            return tag + " OK\r\n";
        }else if(cmd == "INCRBY"){

            int64_t sum = 0;
            std::string why = view.incrby(rg.words[2], std::stoll(rg.words[3]), sum);
            if(!why.empty()){
                return tag + " NO " + why + "\r\n";
            }
            return tag + " OK " + std::to_string(sum) + "\r\n";
        }else if(cmd == "DEL"){

            if(!view.del(rg.words[2])){
                return tag + " NO not-found\r\n";
            }
            return tag + " OK\r\n";
        }else if(cmd == "TOUCH"){

            std::optional<int64_t> ttl;
            if(isdigit(rg.words[3][0])){
                ttl = std::stoll(rg.words[3]);
            }
            if(!view.touch(rg.words[2],ttl)){
                return tag + " NO not-found\r\n";
            }
            return tag + " OK\r\n";
        }else if(cmd == "TTL"){

            int64_t left = view.ttl(rg.words[2]);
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
            auto keys = view.scan(rg.words[2],limit);
            std::string out;
            for(auto& k : keys){
                out += "* KEY " + k + "\r\n";
            }
            return out + tag + " OK " + std::to_string(keys.size()) + "\r\n";
        }else if(cmd == "PING"){
            return tag + " OK PONG\r\n";
        }

        view.fail();
        return tag + " NO not-implemented\r\n";
    }
};  