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
            ks.put(rg.words[2],rg.value);
            return tag + " OK\r\n";
        }

        return tag + " NO not-implemented\r\n";
    }
};  