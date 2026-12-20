#pragma once

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include "Descriptor.h"
#include "syserror_handler.h"

class Pipe {
    desc rd, wr;

public:
    Pipe() {
        int fds[2];
        sys_check(pipe2(fds, O_NONBLOCK | O_CLOEXEC), "pipe2");
        rd = desc(fds[0]);
        wr = desc(fds[1]);
    }

    int read_fd() const {
        return rd.get();
    }

    void notify() {
        char byte = 'x';
        while(1){
            ssize_t n = ::write(wr.get(), &byte, 1);
            if (n >= 0) return;
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) return; 
            sys_check(-1, "write");
        }
    }

    void drain() {
        char buf[256];
        while(1) {
            ssize_t n = ::read(rd.get(), buf, sizeof buf);
            if (n > 0) continue;
            if (n == 0) return;
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) return;
            sys_check(-1, "read");
        }
    }
};