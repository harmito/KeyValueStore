// jomad: the jomakv server.
//   ./jomad [-p port] [-w workers] [-q queue capacity] [-v]

#include "Reactor.h"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>
#include <unistd.h>

static void usage(const char* prog){
    std::fprintf(stderr, "usage: %s [-p port] [-w workers] [-q queue capacity] [-v]\n", prog);
}

int main(int argc, char** argv){
    std::string port = "5150";
    int workers = 4;
    size_t queue = 16;
    bool verbose = false;

    int opt;
    while((opt = getopt(argc, argv, "p:w:q:vh")) != -1){
        switch(opt){
            case 'p': port = optarg; break;
            case 'w': workers = std::atoi(optarg); break;
            case 'q': queue = std::atoi(optarg); break;
            case 'v': verbose = true; break;
            default: usage(argv[0]); return opt == 'h' ? 0 : 1;
        }
    }
    if(workers < 1 || queue < 1){
        usage(argv[0]);
        return 1;
    }

    try{
        Reactor server(port, verbose);
        server.run();
    }catch(const std::exception& e){
        std::fprintf(stderr, "jomad: %s\n", e.what());
        return 1;
    }
}
