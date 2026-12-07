// Layer 0 tests: the system wrappers, the network wrappers and the thread wrappers.

#include "check.h"
#include "sys/Channel.h"
#include "sys/CondVar.h"
#include "sys/Listener.h"
#include "sys/Lock.h"
#include "sys/Threads.h"

#include <fcntl.h>
#include <memory>
#include <string_view>
#include <unistd.h>
#include <vector>

// ---------- desc ----------

TEST(desc_closes_its_fd) {
    int fd = dup(0);
    { desc d(fd); }
    CHECK(fcntl(fd, F_GETFD) == -1);   // the fd is gone after ~desc
}

TEST(desc_move_leaves_the_source_empty) {
    desc a(dup(0));
    desc b(std::move(a));
    CHECK(a.get() == -1);
    CHECK(b.get() != -1);
}

TEST(desc_move_assign_closes_the_old_fd) {
    desc a(dup(0));
    int old = a.get();
    a = desc(dup(0));
    CHECK(fcntl(old, F_GETFD) == -1);
}

// ---------- AList ----------

TEST(alist_localhost_has_addresses) {
    AList al("localhost", "80");
    int n = 0;
    for (const auto& p : al) { (void)p; ++n; }
    CHECK(n >= 1);
}

TEST(alist_bad_host_throws) {
    bool threw = false;
    try { AList al("no-such-host.invalid", "80"); } catch (const std::exception&) { threw = true; }
    CHECK(threw);
}

// ---------- Listener and Stream ----------

TEST(stream_sends_and_receives) {
    auto l = Listener::open("5171");
    AList al("localhost", "5171");
    Stream client = Stream::connect(al);
    Stream server = l.accept();

    client.send_all("a1 PING\r\n");
    char buf[64];
    size_t n = server.recv_some(buf, sizeof buf);
    CHECK(std::string_view(buf, n) == "a1 PING\r\n");
}

TEST(recv_returns_zero_when_the_peer_closes) {
    auto l = Listener::open("5172");
    AList al("localhost", "5172");
    Stream server = [&] {
        Stream client = Stream::connect(al);
        return l.accept();
    }();                                  // the client Stream is destroyed here → closed
    char buf[16];
    CHECK(server.recv_some(buf, sizeof buf) == 0);
}

TEST(send_all_sends_a_megabyte) {
    auto l = Listener::open("5173");
    AList al("localhost", "5173");
    Stream client = Stream::connect(al);
    Stream server = l.accept();

    std::string big(1'000'000, 'x');
    size_t received = 0;
    {
        Thread reader([&] {
            char buf[65536];
            while (received < big.size()) received += server.recv_some(buf, sizeof buf);
        });
        client.send_all(big);
    }                                     // ~Thread joins the reader
    CHECK(received == big.size());
}

// ---------- Thread ----------

TEST(thread_runs_the_job_and_joins) {
    int value = 0;
    { Thread t([&] { value = 42; }); }    // ~Thread waits for the job
    CHECK(value == 42);
}

TEST(thread_survives_an_exception_in_the_job) {
    { Thread t([] { throw std::runtime_error("boom (expected in this test)"); }); }
    CHECK(true);                          // reaching this line is the test
}

// ---------- Mutex and Lock ----------

TEST(lock_protects_a_shared_counter) {
    Mutex m;
    long counter = 0;
    {
        std::vector<std::unique_ptr<Thread>> ts;
        for (int i = 0; i < 8; ++i)
            ts.push_back(std::make_unique<Thread>([&] {
                for (int k = 0; k < 100000; ++k) { Lock l(m); ++counter; }
            }));
    }
    CHECK(counter == 800000);
}

TEST(locking_twice_in_one_thread_throws) {
    Mutex m;
    Lock first(m);
    bool threw = false;
    try { Lock second(m); } catch (const std::system_error&) { threw = true; }
    CHECK(threw);
}

// ---------- CondVar ----------

TEST(condvar_wakes_a_waiter) {
    Mutex m;
    CondVar cv;
    bool ready = false, saw_ready = false;
    {
        Thread waiter([&] {
            Lock l(m);
            while (!ready) cv.wait(l);
            saw_ready = true;
        });
        usleep(50000);
        { Lock l(m); ready = true; }
        cv.signal();
    }
    CHECK(saw_ready);
}

// ---------- Channel ----------

TEST(channel_sums_one_to_100000_with_four_workers) {
    Channel<long> ch(16);
    long sums[4] = {0, 0, 0, 0};
    {
        std::vector<std::unique_ptr<Thread>> ts;
        for (int i = 0; i < 4; ++i)
            ts.push_back(std::make_unique<Thread>([&, i] {
                while (auto x = ch.pop()) sums[i] += *x;
            }));
        for (long k = 1; k <= 100000; ++k) ch.push(k);
        ch.close();
    }
    CHECK(sums[0] + sums[1] + sums[2] + sums[3] == 5000050000L);
}

TEST(channel_is_first_in_first_out) {
    Channel<int> ch(8);
    ch.push(1); ch.push(2); ch.push(3);
    CHECK(*ch.pop() == 1);
    CHECK(*ch.pop() == 2);
    CHECK(*ch.pop() == 3);
}

TEST(channel_close_delivers_leftovers_then_nothing) {
    Channel<int> ch(8);
    ch.push(7);
    ch.close();
    auto first = ch.pop();
    auto second = ch.pop();
    CHECK(first && *first == 7);
    CHECK(!second);
}

TEST(channel_push_after_close_throws) {
    Channel<int> ch(8);
    ch.close();
    bool threw = false;
    try { ch.push(1); } catch (const std::exception&) { threw = true; }
    CHECK(threw);
}

TEST(channel_moves_streams) {
    auto l = Listener::open("5174");
    AList al("localhost", "5174");
    Stream client = Stream::connect(al);
    Channel<Stream> ch(2);
    ch.push(l.accept());                  // a move-only item goes in...
    auto s = ch.pop();                    // ...and comes out still connected
    client.send_all("hi");
    char buf[8];
    CHECK(s && s->recv_some(buf, sizeof buf) == 2);
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    return run_all();
}
