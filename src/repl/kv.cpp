#include "kv.hpp"
#include "util.hpp"
#include <iostream>
#include <regex>

namespace gitdb_repl {
using namespace gitdb;

bool handle_kv(Repository& repo, const std::string& cmd, std::istringstream& iss) {
  if (cmd == "put") {
    std::string key, value; if (!read_string(iss, key) || !read_string(iss, value)) { std::cout << "usage: put <key> <value>\n"; return true; }
    repo.put(key, ByteView(to_bytes(value))); std::cout << "ok\n"; return true;
  }
  if (cmd == "get") {
    std::string key; if (!read_string(iss, key)) { std::cout << "usage: get <key> [iso8601]\n"; return true; }
    std::string tsstr; bool has_ts = read_string(iss, tsstr);
    std::optional<Bytes> v;
    if (!has_ts) {
      v = repo.get(key);
    } else {
      auto ts = parse_timestamp(tsstr);
      if (!ts.has_value()) { std::cout << "invalid timestamp\n"; return true; }
      v = repo.get(key, *ts);
    }
    if (!v) { std::cout << "(not found)\n"; } else { std::string s(v->begin(), v->end()); std::cout << quote_string(s) << "\n"; }
    return true;
  }
  if (cmd == "del") {
    std::string key; if (!read_string(iss, key)) { std::cout << "usage: del <key>\n"; return true; }
    repo.del(key); std::cout << "ok\n"; return true;
  }
  if (cmd == "match") {
    std::string pattern; if (!read_string(iss, pattern)) { std::cout << "usage: match <regex>\n"; return true; }
    try {
      std::regex re(pattern);
      auto it = repo.scan("", "");
      while (it.valid()) {
        std::string k = it.key();
        if (std::regex_match(k, re)) {
          std::string s(it.value().begin(), it.value().end());
          std::cout << quote_string(k) << " " << quote_string(s) << "\n";
        }
        it.next();
      }
    } catch (...) {
      std::cout << "invalid regex\n";
    }
    return true;
  }
  if (cmd == "scan") {
    std::string begin, end; if (!read_string(iss, begin)) { std::cout << "usage: scan <begin> [end]\n"; return true; }
    bool has_end = read_string(iss, end);
    if (!has_end) {
      end = begin;
    }
    
    end.push_back(static_cast<char>(0xFF));
    auto it = repo.scan(begin, end);
    while (it.valid()) {
      std::string k = it.key(); std::string s(it.value().begin(), it.value().end());
      std::cout << quote_string(k) << " " << quote_string(s) << "\n"; it.next();
    }
    return true;
  }
  if (cmd == "root") {
    auto log = repo.log(1);
    if (log.empty()) { std::cout << "(empty)\n"; return true; }
    std::cout << to_hex(log[0].hash()) << "\n"; return true;
  }
  return false;
}

} // namespace gitdb_repl
