#pragma once
// joma's side of one connection: turns a typed command into a tagged request,
// then prints every line the server sends until the reply with that tag.

#include "sys/Stream.h"

#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>

class Client{
    Stream s;
    std::string buf;                            // received but not used yet: may hold the start of the next reply
    long next_tag = 1;

    static constexpr size_t max_line = 8192;    // same limits as the server (notes/protocol.md)
    static constexpr size_t max_value = 1 << 20;
    public:

    Client(const std::string& host, const std::string& port)
        : s(Stream::connect(AList(host, port))){}

    // Sends one typed command and prints the answer.
    // Returns the reply's status word: "OK", "NO" or "BAD".
    // Throws std::invalid_argument (nothing was sent) if the quoting is wrong.
    std::string request(std::string_view typed){
        std::string tag = "a" + std::to_string(next_tag);
        std::string req = build(tag, typed);    // if this throws, the tag number is not used up
        ++next_tag;
        s.send_all(req);

        while(true){
            std::string line = read_line();
            std::printf("%s\n", line.c_str());
            print_literal(line);                // "a4 OK {3}" is followed by 3 raw bytes
            if(line.starts_with(tag + " ")){    // "* ..." lines don't end the answer
                std::string_view rest = std::string_view(line).substr(tag.size() + 1);
                return std::string(rest.substr(0, rest.find(' ')));
            }
        }
    }

    void follow(){
        while(true){
            std::string line = read_line();
            std::printf("%s\n", line.c_str());
        }
    }
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    private:

    // PUT greeting "hello world"  ->  a1 PUT greeting {11}\r\nhello world\r\n
    // The quoted part must be the last word: the protocol puts the literal last.
    static std::string build(const std::string& tag, std::string_view typed){
        while(!typed.empty() && (typed.back() == ' ' || typed.back() == '\r')) typed.remove_suffix(1);

        size_t open = typed.find('"');
        if(open == std::string_view::npos){
            return tag + " " + std::string(typed) + "\r\n";
        }
        if(typed.back() != '"' || typed.size() - 1 == open){
            throw std::invalid_argument("a quoted value must be the last word and end with \"");
        }
        if(open == 0 || typed[open - 1] != ' '){
            throw std::invalid_argument("put a space before the quoted value");
        }
        std::string_view head = typed.substr(0, open);                 // "PUT greeting "
        std::string_view value = typed.substr(open + 1, typed.size() - open - 2);
        return tag + " " + std::string(head) + "{" + std::to_string(value.size()) + "}\r\n"
             + std::string(value) + "\r\n";
    }

    // One reply line without its \r\n. Bytes after it stay in buf for the next call.
    std::string read_line(){
        size_t end;
        while((end = buf.find('\n')) == std::string::npos){
            if(buf.size() > max_line) throw std::runtime_error("reply line too long");
            fill();
        }
        std::string line = buf.substr(0, end);
        buf.erase(0, end + 1);
        if(!line.empty() && line.back() == '\r') line.pop_back();
        return line;
    }

    // If the line ends in {n}, read the n bytes and the \r\n after them, and print the bytes.
    void print_literal(const std::string& line){
        if(line.size() < 3 || line.back() != '}') return;
        size_t open = line.rfind('{');
        if(open == std::string::npos || (open != 0 && line[open - 1] != ' ')) return;

        std::string digits = line.substr(open + 1, line.size() - open - 2);
        if(digits.empty() || digits.find_first_not_of("0123456789") != std::string::npos) return;
        size_t n = std::strtoull(digits.c_str(), nullptr, 10);
        if(digits.size() > 7 || n > max_value) throw std::runtime_error("reply value too large");

        while(buf.size() < n + 2) fill();
        std::fwrite(buf.data(), 1, n, stdout);
        std::printf("\n");
        if(buf.compare(n, 2, "\r\n") != 0) throw std::runtime_error("value not followed by \\r\\n");
        buf.erase(0, n + 2);
    }

    // Append whatever the next recv brings. A close in the middle of an answer is an error.
    void fill(){
        char chunk[4096];
        size_t n = s.recv_some(chunk, sizeof chunk);
        if(n == 0) throw std::runtime_error("the server closed the connection");
        buf.append(chunk, n);
    }
};
