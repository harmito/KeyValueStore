#pragma once
#include <cstdint>
#include <string>
#include "proto/RequestReader.h"
struct Job{
    int fd;
    uint64_t id;
    Request rq;
    Job (int fd, uint64_t id, Request rq) : fd(fd), id(id), rq(std::move(rq)) {}
};

struct Result{
    int fd;
    uint64_t id;
    std::string text;
    std::string key1;
};