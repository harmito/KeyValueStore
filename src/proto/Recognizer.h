#pragma once
// Layer 0's side of the protocol: checks a request's tag, command and arguments
// against notes/protocol.md and confirms what it recognised. Nothing is stored yet.

#include "proto/RequestReader.h"

#include <cctype>
#include <charconv>
#include <string>
#include <vector>

class Recognizer{
    bool peer = false;                  // set by HELLO; only peers may send APPLY, TREE and PULL

    public:
    struct Reply{
        std::string text;               // one or more lines, each ending in \r\n
        bool close = false;             // close the connection after sending it
        bool bad_rq = false;
    };

    Reply reply_to(const Request& r){
        if(!r.error.empty()) return framing_error(r);
        if(r.words.empty() || !is_tag(r.words[0])) return {"* BAD bad-tag\r\n",0,1};

        const std::string& tag = r.words[0];
        if(r.words.size() < 2) return {tag + " BAD unknown-command\r\n",0,1};
        std::string cmd = upper(r.words[1]);
        std::vector<std::string> args(r.words.begin() + 2, r.words.end());

        std::string detail;             // what was recognised, e.g. "key=k bytes=2"
        std::string why = check(cmd, args, r, detail);
        if(why == "not-a-peer") return {tag + " NO not-a-peer\r\n", 0, 1};
        if(!why.empty()) return {tag + " BAD " + why + "\r\n", 0, 1};

        if(cmd == "QUIT") return {tag + " OK BYE\r\n", true,0};
        if(cmd == "HELLO") peer = true;
        return {tag + " OK recognised " + cmd + (detail.empty() ? "" : " " + detail) + "\r\n"};
    }

    private:

    // "" if the arguments fit the command; otherwise the reason word for the reply.
    std::string check(const std::string& cmd, const std::vector<std::string>& a,
                      const Request& r, std::string& d){
        if(cmd == "PING" || cmd == "QUIT" || cmd == "BEGIN" || cmd == "COMMIT"
           || cmd == "ABORT" || cmd == "STATS" || cmd == "ROOT"){
            return a.empty() && !r.has_value ? "" : "wrong-arguments";
        }
        if(cmd == "GET" || cmd == "DEL" || cmd == "TTL"){
            if(a.size() != 1 || r.has_value) return "wrong-arguments";
            if(!is_key(a[0])) return "bad-key";
            d = "key=" + a[0];
            return "";
        }
        if(cmd == "PUT" || cmd == "INSERT" || cmd == "REPLACE"){
            if(a.empty()) return "wrong-arguments";
            if(!is_key(a[0])) return "bad-key";
            d = "key=" + a[0];
            return ttl_and_value(a, 1, r, d);
        }
        if(cmd == "INCRBY"){
            if(a.size() != 2 || r.has_value || !is_int64(a[1])) return "wrong-arguments";
            if(!is_key(a[0])) return "bad-key";
            d = "key=" + a[0] + " amount=" + a[1];
            return "";
        }
        if(cmd == "TOUCH"){
            if(a.size() != 2 || r.has_value) return "wrong-arguments";
            if(!is_key(a[0])) return "bad-key";
            std::string ms = upper(a[1]) == "NEVER" ? "NEVER" : a[1];
            if(ms != "NEVER" && !is_number(ms)) return "wrong-arguments";
            d = "key=" + a[0] + " ms=" + ms;
            return "";
        }
        if(cmd == "SCAN"){
            if((a.size() != 1 && a.size() != 3) || r.has_value || !is_pattern(a[0])) return "wrong-arguments";
            d = "pattern=" + a[0];
            if(a.size() == 3){
                if(upper(a[1]) != "LIMIT" || !is_number(a[2]) || a[2] == "0") return "wrong-arguments";
                d += " limit=" + a[2];
            }
            return "";
        }
        if(cmd == "WATCH" || cmd == "UNWATCH"){
            if(a.size() != 1 || r.has_value || !is_pattern(a[0])) return "wrong-arguments";
            d = "pattern=" + a[0];
            return "";
        }
        if(cmd == "HELLO"){
            if(a.size() != 1 || r.has_value || !is_tag(a[0])) return "wrong-arguments";
            d = "node=" + a[0];
            return "";
        }
        if(cmd == "TREE" || cmd == "PULL"){
            if(!peer) return "not-a-peer";
            if(a.size() != 1 || r.has_value || !is_number(a[0])) return "wrong-arguments";
            d = "position=" + a[0];
            return "";
        }
        if(cmd == "APPLY"){
            if(!peer) return "not-a-peer";
            if(a.size() < 3 || !is_version(a[1])) return "wrong-arguments";
            if(!is_key(a[0])) return "bad-key";
            std::string op = upper(a[2]);
            d = "key=" + a[0] + " version=" + a[1] + " op=" + op;
            if(op == "DEL") return a.size() == 3 && !r.has_value ? "" : "wrong-arguments";
            if(op == "PUT") return ttl_and_value(a, 3, r, d);
            return "wrong-arguments";
        }
        return "unknown-command";
    }

    // The tail of PUT, INSERT, REPLACE and APPLY ... PUT: an optional "TTL <ms>", then the literal.
    static std::string ttl_and_value(const std::vector<std::string>& a, size_t from,
                                     const Request& r, std::string& d){
        if(a.size() == from + 2 && upper(a[from]) == "TTL" && is_number(a[from + 1])){
            d += " ttl=" + a[from + 1];
        }else if(a.size() != from){
            return "wrong-arguments";
        }
        if(!r.has_value) return "wrong-arguments";
        d += " bytes=" + std::to_string(r.value.size());
        return "";
    }

    Reply framing_error(const Request& r){
        std::string tag = !r.words.empty() && is_tag(r.words[0]) ? r.words[0] : "*";
        if(r.error == "line-too-long") return {"* BAD line-too-long\r\n* BYE line-too-long\r\n", true,1};
        return {tag + " BAD " + r.error + "\r\n", true,1};       // value-too-large, bad-literal
    }

    // 1 to 32 letters or digits.
    static bool is_tag(const std::string& s){
        if(s.empty() || s.size() > 32) return false;
        for(unsigned char c : s) if(!std::isalnum(c)) return false;
        return true;
    }

    // 1 to 512 bytes from '!' to '~' (so no spaces), not starting with '{'.
    // Only patterns may contain the wildcards * and ?.
    static bool is_word(const std::string& s, bool wildcards){
        if(s.empty() || s.size() > 512 || s[0] == '{') return false;
        for(unsigned char c : s){
            if(c < '!' || c > '~') return false;
            if(!wildcards && (c == '*' || c == '?')) return false;
        }
        return true;
    }

    static bool is_key(const std::string& s){ return is_word(s, false); }
    static bool is_pattern(const std::string& s){ return is_word(s, true); }

    // A whole number that fits in 64 bits: 1 to 18 digits.
    static bool is_number(const std::string& s){
        return !s.empty() && s.size() <= 18 && s.find_first_not_of("0123456789") == std::string::npos;
    }

    // A signed 64-bit integer, such as -5.
    static bool is_int64(const std::string& s){
        long long v;
        auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
        return ec == std::errc() && end == s.data() + s.size();
    }

    // <physical ms>.<logical counter>.<node id>, such as 1733400000123.4.n2
    static bool is_version(const std::string& s){
        size_t a = s.find('.');
        size_t b = a == std::string::npos ? a : s.find('.', a + 1);
        if(b == std::string::npos) return false;
        return is_number(s.substr(0, a)) && is_number(s.substr(a + 1, b - a - 1)) && is_tag(s.substr(b + 1));
    }

    static std::string upper(std::string s){
        for(char& c : s) c = std::toupper(static_cast<unsigned char>(c));
        return s;
    }
};
