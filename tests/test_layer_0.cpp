// Layer 0 tests: the system wrappers, the network wrappers and the thread wrappers.

#include "check.h"
#include "proto/Recognizer.h"
#include "proto/RequestReader.h"
#include "sys/Channel.h"
#include "sys/CondVar.h"
#include "sys/Listener.h"
#include "sys/Lock.h"
#include "sys/Threads.h"

#include <algorithm>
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

// ---------- RequestReader ----------

// Feeds the bytes in pieces of `step` and collects every request the reader hands back.
static std::vector<Request> read_all(std::string_view bytes, size_t step) {
    RequestReader reader;
    std::vector<Request> out;
    for (size_t i = 0; i < bytes.size(); i += step) {
        size_t n = std::min(step, bytes.size() - i);
        reader.feed(bytes.data() + i, n);
        while (auto r = reader.next()) out.push_back(std::move(*r));
    }
    return out;
}

TEST(reader_gives_the_same_requests_one_byte_at_a_time) {
    std::string_view bytes = "a1 PUT k {5}\r\nhello\r\na2 GET k\r\n";
    for (size_t step : {size_t(1), size_t(3), bytes.size()}) {
        auto rs = read_all(bytes, step);
        CHECK(rs.size() == 2);
        CHECK(rs[0].words == std::vector<std::string>({"a1", "PUT", "k"}));
        CHECK(rs[0].has_value && rs[0].value == "hello");
        CHECK(rs[1].words == std::vector<std::string>({"a2", "GET", "k"}));
        CHECK(!rs[1].has_value);
    }
}

TEST(reader_keeps_line_ends_inside_a_value) {
    auto rs = read_all("a1 PUT k {6}\r\nab\r\ncd\r\n", 1);
    CHECK(rs.size() == 1 && rs[0].value == "ab\r\ncd");
}

TEST(reader_holds_a_partial_value_until_the_rest_arrives) {
    RequestReader reader;
    reader.feed("a1 PUT k {5}\r\nhel", 17);
    CHECK(!reader.next());                // the line is in, the value isn't yet
    reader.feed("lo\r\n", 4);
    auto r = reader.next();
    CHECK(r && r->value == "hello");
}

TEST(reader_ignores_blank_lines_and_extra_spaces) {
    auto rs = read_all("\r\n\r\na1   GET   k\r\n", 1);
    CHECK(rs.size() == 1 && rs[0].words == std::vector<std::string>({"a1", "GET", "k"}));
}

TEST(reader_refuses_a_huge_literal_without_reading_it) {
    auto rs = read_all("a1 PUT k {4294967295}\r\n", 1);
    CHECK(rs.size() == 1 && rs[0].error == "value-too-large");
}

TEST(reader_refuses_a_line_that_never_ends) {
    std::string flood(RequestReader::max_line + 10, 'x');
    auto rs = read_all(flood, 1000);
    CHECK(rs.size() == 1 && rs[0].error == "line-too-long");
}

TEST(reader_refuses_a_value_without_its_line_end) {
    auto rs = read_all("a1 PUT k {2}\r\nabc\r\n", 1);
    CHECK(rs.size() == 1 && rs[0].error == "bad-literal");
}

// ---------- Recognizer ----------

// What the server answers to these bytes, as one string.
static std::string answer(std::string_view bytes) {
    Recognizer rec;
    std::string out;
    for (auto& r : read_all(bytes, 1)) out += rec.reply_to(r).text;
    return out;
}

TEST(recognizer_confirms_commands_and_their_arguments) {
    CHECK(answer("a1 PING\r\n") == "a1 OK recognised PING\r\n");
    CHECK(answer("a2 put greeting {11}\r\nhello world\r\n") == "a2 OK recognised PUT key=greeting bytes=11\r\n");
    CHECK(answer("a3 PUT s TTL 60000 {3}\r\nabc\r\n") == "a3 OK recognised PUT key=s ttl=60000 bytes=3\r\n");
    CHECK(answer("a4 INCRBY visits -5\r\n") == "a4 OK recognised INCRBY key=visits amount=-5\r\n");
    CHECK(answer("a5 SCAN user:* LIMIT 10\r\n") == "a5 OK recognised SCAN pattern=user:* limit=10\r\n");
    CHECK(answer("a6 TOUCH k never\r\n") == "a6 OK recognised TOUCH key=k ms=NEVER\r\n");
    CHECK(answer("a7 QUIT\r\n") == "a7 OK BYE\r\n");
}

TEST(recognizer_names_what_is_wrong) {
    CHECK(answer("a1 FLY away\r\n") == "a1 BAD unknown-command\r\n");
    CHECK(answer("a2 GET\r\n") == "a2 BAD wrong-arguments\r\n");
    CHECK(answer("a3 PUT k\r\n") == "a3 BAD wrong-arguments\r\n");            // no value
    CHECK(answer("a4 GET {x\r\n") == "a4 BAD bad-key\r\n");
    CHECK(answer("a5 INCRBY k 99999999999999999999\r\n") == "a5 BAD wrong-arguments\r\n");
    CHECK(answer("a-1 PING\r\n") == "* BAD bad-tag\r\n");
    CHECK(answer("a6 PUT k {4294967295}\r\n") == "a6 BAD value-too-large\r\n");
}

TEST(recognizer_accepts_peer_commands_only_after_hello) {
    CHECK(answer("p1 TREE 0\r\n") == "p1 NO not-a-peer\r\n");
    CHECK(answer("p1 HELLO n2\r\np2 APPLY user:7 1733400000123.4.n2 DEL\r\n")
          == "p1 OK recognised HELLO node=n2\r\n"
             "p2 OK recognised APPLY key=user:7 version=1733400000123.4.n2 op=DEL\r\n");
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    return run_all();
}
