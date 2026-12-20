#pragma once
#include <poll.h>
#include <cerrno>
#include <vector>
#include "syserror_handler.h"

struct Event{
    int fd;
    bool readable;   // also true when the other side closed
    bool writable;
    bool error;
};

// Never closes the fds; whoever owns the fd does that.
class PollSet{
    std::vector<pollfd> fds;

    pollfd* find(int fd){
        for(auto& p : fds){
            if(p.fd == fd) return &p;
        }
        return nullptr;
    }

    void set_bit(int fd, short bit, bool on){
        pollfd* p = find(fd);
        if(!p) return;
        if(on) p->events |= bit;
        else   p->events &= ~bit;
    }

    public:
    void add(int fd){
        if(find(fd)) return;
        fds.push_back({fd, POLLIN, 0});
    }

    void set_read(int fd, bool on){ set_bit(fd, POLLIN, on); }

    // Keep it on only while a reply is waiting to be sent.
    void set_write(int fd, bool on){ set_bit(fd, POLLOUT, on); }

    // poll skips fd -1; the next wait() erases it.
    void remove(int fd){
        pollfd* p = find(fd);
        if(p) p->fd = -1;
    }

    // timeout -1 = wait forever
    std::vector<Event> wait(int timeout){
        std::erase_if(fds, [](const pollfd& p){ return p.fd == -1; });

        int n = poll(fds.data(), fds.size(), timeout);
        if(n == -1 && errno == EINTR) return {};     // interrupted by a signal
        sys_check(n, "poll");

        std::vector<Event> out;
        for(auto& p : fds){
            if(p.revents == 0) continue;
            out.push_back({p.fd,
                           (p.revents & (POLLIN | POLLHUP)) != 0,
                           (p.revents & POLLOUT) != 0,
                           (p.revents & (POLLERR | POLLNVAL)) != 0});
        }
        return out;
    }
};
