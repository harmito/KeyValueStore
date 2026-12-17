#pragma once
// Turns bytes, in whatever pieces TCP delivers them, into complete requests:
// one line, plus the literal's bytes when the line ends in {n}.
// It only frames the stream; Recognizer decides what the words mean.

#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct Request{
    std::vector<std::string> words;     // tag, command, arguments; the {n} word itself is removed
    bool has_value = false;
    std::string value;                  // the literal's bytes, when has_value
    std::string error;                  // non-empty: a framing error, and the connection must close
};

class RequestReader{
    std::string buf;                    // received but not used yet
    Request pending;                    // a line that ended in {n}, waiting for its value
    size_t value_size = 0;
    bool reading_value = false;
    bool broken = false;                // after a framing error, next() returns nothing more

    public:
    static constexpr size_t max_line = 8192;        // notes/protocol.md, "Decisions"
    static constexpr size_t max_value = 1 << 20;

    void feed(const char* data, size_t n){
        buf.append(data, n);
    }

    // The next complete request, or nullopt when more bytes are needed.
    std::optional<Request> next(){
        while(!broken){
            if(reading_value){
                if(buf.size() < value_size + 2) return std::nullopt;     // the value and its \r\n
                if(buf.compare(value_size, 2, "\r\n") != 0) return fail(std::move(pending), "bad-literal");
                pending.value = buf.substr(0, value_size);
                buf.erase(0, value_size + 2);
                reading_value = false;
                return std::move(pending);
            }

            size_t end = buf.find('\n');
            if(end == std::string::npos){
                if(buf.size() > max_line) return fail(Request{}, "line-too-long");
                return std::nullopt;
            }
            if(end > max_line) return fail(Request{}, "line-too-long");

            std::string_view line(buf.data(), end);
            if(!line.empty() && line.back() == '\r') line.remove_suffix(1);
            Request r;
            r.words = split(line);                  // copies the words out before buf changes
            buf.erase(0, end + 1);
            if(r.words.empty()) continue;           // a blank line is ignored

            size_t n;
            if(literal_size(r.words.back(), n)){
                r.words.pop_back();
                r.has_value = true;
                if(n > max_value) return fail(std::move(r), "value-too-large");   // nothing allocated for it
                pending = std::move(r);
                value_size = n;
                reading_value = true;
                continue;
            }
            return r;
        }
        return std::nullopt;
    }

    private:

    std::optional<Request> fail(Request r, const char* why){
        broken = true;
        r.error = why;
        return r;
    }

    // Words separated by one or more spaces.
    static std::vector<std::string> split(std::string_view line){
        std::vector<std::string> words;
        size_t i = 0;
        while(i < line.size()){
            if(line[i] == ' '){ ++i; continue; }
            size_t j = line.find(' ', i);
            if(j == std::string_view::npos) j = line.size();
            words.emplace_back(line.substr(i, j - i));
            i = j;
        }
        return words;
    }

    // "{123}" -> true, n = 123. More than 7 digits is over any allowed size, so
    // it is never converted: {4294967295} can't overflow or reserve memory.
    static bool literal_size(const std::string& w, size_t& n){
        if(w.size() < 3 || w.front() != '{' || w.back() != '}') return false;
        std::string digits = w.substr(1, w.size() - 2);
        if(digits.find_first_not_of("0123456789") != std::string::npos) return false;
        n = digits.size() > 7 ? max_value + 1 : std::strtoul(digits.c_str(), nullptr, 10);
        return true;
    }
};
