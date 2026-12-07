// A slowed-down Channel you can watch: one producer, N workers, printed as it happens.
//
//   ./demo_channel [workers] [capacity] [items] [produce_ms] [work_ms]
//   ./demo_channel 2 3 10 100 600     (defaults: workers are slower than the producer)
//
// Try: work_ms smaller than produce_ms (workers sleep in pop), a capacity of 1
// (the producer waits in push), or more workers than items (some get nothing).

#include "sys/Channel.h"
#include "sys/Lock.h"
#include "sys/Threads.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <unistd.h>
#include <vector>

static Mutex print_mutex;
static const auto start = std::chrono::steady_clock::now();

static long ms_since_start() {
    auto d = std::chrono::steady_clock::now() - start;
    return std::chrono::duration_cast<std::chrono::milliseconds>(d).count();
}

// printf with a timestamp; the lock keeps lines from different threads whole.
static void say(const char* fmt, ...) {
    Lock l(print_mutex);
    std::printf("%6ld ms  ", ms_since_start());
    va_list args;
    va_start(args, fmt);
    std::vprintf(fmt, args);
    va_end(args);
    std::printf("\n");
}

int main(int argc, char** argv) {
    int workers    = argc > 1 ? std::atoi(argv[1]) : 2;
    size_t cap     = argc > 2 ? std::atoi(argv[2]) : 3;
    int items      = argc > 3 ? std::atoi(argv[3]) : 10;
    int produce_ms = argc > 4 ? std::atoi(argv[4]) : 100;
    int work_ms    = argc > 5 ? std::atoi(argv[5]) : 600;

    say("start: %d workers, capacity %zu, %d items, a new item every %d ms, %d ms of work each",
        workers, cap, items, produce_ms, work_ms);

    Channel<int> ch(cap);
    {
        std::vector<std::unique_ptr<Thread>> pool;
        for (int w = 1; w <= workers; ++w)
            pool.push_back(std::make_unique<Thread>([&, w] {
                say("            worker %d: pop() ... (sleeps if the channel is empty)", w);
                while (auto item = ch.pop()) {
                    say("            worker %d: got item %d, working", w, *item);
                    usleep(work_ms * 1000);
                    say("            worker %d: done with item %d, pop() again", w, *item);
                }
                say("            worker %d: pop() returned nothing (closed and empty), exiting", w);
            }));

        for (int i = 1; i <= items; ++i) {
            usleep(produce_ms * 1000);
            long before = ms_since_start();
            ch.push(i);
            long waited = ms_since_start() - before;
            if (waited > 5)
                say("producer: pushed item %d after waiting %ld ms (the channel was full)", i, waited);
            else
                say("producer: pushed item %d", i);
        }
        say("producer: close()");
        ch.close();
    }   // each ~Thread joins its worker here
    say("all workers joined, end");
}
