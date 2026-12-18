#pragma once

#include <unistd.h>      // fork, execv, pipe2, dup2, _exit, read, pid_t
#include <fcntl.h>       // O_CLOEXEC
#include <signal.h>      // kill, SIGTERM
#include <sys/wait.h>    // waitpid, WIFEXITED, WEXITSTATUS

#include <string>
#include <vector>
#include "sys/Descriptor.h"        // desc for the read end
#include "sys/syserror_handler.h"  // sys_check
#include <cstring>

class Process{
    pid_t pid = -1;
    desc rd;
    public:
    explicit Process(std::vector<std::string> argv){

        int fd1[2];
        sys_check(pipe2(fd1, O_CLOEXEC),"pipe2");
        rd = desc(fd1[0]);
        desc wr = desc(fd1[1]);
        char** args;
       
        std::vector<char*> lol;
    
        for(auto& i : argv){
            lol.push_back(const_cast<char*>(i.c_str()));
        }
        lol.push_back(nullptr);

        args = lol.data();
        pid = sys_check(fork(),"fork");
        
        if(pid == 0){
            dup2(wr.get(), STDOUT_FILENO);
            execv(args[0],args);
            _exit(127);
        }
        
    }
    ~Process(){
        if(pid > 0){
            kill(pid,SIGTERM);
            int status;
            waitpid(pid,&status,0);
        }
    }
    std::string read_line(){
        char buf[256];
        ssize_t n;
        std::string result;
        while(1){
            n = read(rd.get(), buf,sizeof buf);
            if(n <= 0){
                if(n == 0){
                    throw std::runtime_error("child closed stdout before a full line");
                }
                //do something idk yet
                if(errno == EINTR){
                    continue;
                }
               
                throw std::system_error(errno, std::generic_category(), "read");
            }
            if(buf[n-1]=='\n'){
                
                result.append(buf,n - 1);
                break;
            }
            
            result.append(buf,n);
        }
        
        return result;
    }

};
