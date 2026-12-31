#pragma once
#include <cstdint>
#include <string>
#include <memory>
#include "proto/RequestReader.h"
#include "app/KSView.h"
struct Job{
    int fd;
    uint64_t id;
    Request rq;
    std::unique_ptr<KSView> kview;
    Job (int fd, uint64_t id, Request rq, std::unique_ptr<KSView> kview) : fd(fd), id(id), rq(std::move(rq)), kview(std::move(kview)) {}
};

struct Result{
    int fd;
    uint64_t id;
    std::string text;
    std::string key1;
    std::unique_ptr<KSView> kview;
};