// joma: the jomakv client.
//   ./joma [-h host] [-p port]               interactive: one command per line, Ctrl-D to stop
//   ./joma [-h host] [-p port] COMMAND ...   one-shot: send one command and exit
// Exit status: 0 if the (last) reply was OK, 1 if it was NO or BAD, 2 if joma couldn't talk to the server.

#include "Client.h"

#include <cstdio>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <strings.h>
#include <unistd.h>

static void usage(const char* prog){
    std::fprintf(stderr, "usage: %s [-h host] [-p port] [COMMAND ...]\n", prog);
}

// True if the first word of the line is QUIT, in any case.
static bool is_quit(const std::string& line){
    size_t start = line.find_first_not_of(' ');
    return start != std::string::npos && strncasecmp(line.c_str() + start, "quit", 4) == 0
        && (line.size() == start + 4 || line[start + 4] == ' ');
}

int main(int argc, char** argv){
    std::setvbuf(stdout, nullptr, _IOLBF, 0);             // replies and errors stay in order when piped
    std::string host = "localhost";
    std::string port = "5150";

    int opt;
    while((opt = getopt(argc, argv, "+h:p:")) != -1){   // '+': stop at the first word that isn't an option
        switch(opt){
            case 'h': host = optarg; break;
            case 'p': port = optarg; break;
            default: usage(argv[0]); return 2;
        }
    }

    try{
        Client c(host, port);

        if(optind < argc){                                // one-shot: the rest of argv is the command
            std::string typed = argv[optind];
            for(int i = optind + 1; i < argc; ++i){
                typed += ' ';
                typed += argv[i];
            }
            bool ok = c.request(typed) == "OK";
            if(ok && strcasecmp(argv[optind], "watch") == 0) c.follow();
            return ok ? 0 : 1;
        }

        bool prompt = isatty(STDIN_FILENO);               // no prompts when a script pipes commands in
        std::string status = "OK";
        std::string line;
        while(true){
            if(prompt){
                std::printf("joma> ");
                std::fflush(stdout);
            }
            if(!std::getline(std::cin, line)) break;
            if(line.find_first_not_of(" \r") == std::string::npos) continue;
            try{
                status = c.request(line);
            }catch(const std::invalid_argument& e){       // bad quoting: nothing was sent, keep going
                std::fprintf(stderr, "joma: %s\n", e.what());
                continue;
            }
            if(is_quit(line) && status == "OK") break;
        }
        if(prompt) std::printf("\n");
        return status == "OK" ? 0 : 1;
    }catch(const std::exception& e){
        std::fprintf(stderr, "joma: %s\n", e.what());
        return 2;
    }
}
