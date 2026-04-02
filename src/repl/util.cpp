#include "util.hpp"
#include "gitdb/commit.hpp"
#include "gitdb/branch.hpp"
#include "gitdb/diff.hpp"
#include <iostream>
#include <vector>

namespace gitdb_repl {
using namespace gitdb;

Bytes to_bytes(const std::string& s) { return Bytes(s.begin(), s.end()); }

std::string quote_string(const std::string& s) {
  std::string out; out.reserve(s.size() + 2); out.push_back('"');
  for (char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\t': out += "\\t"; break;
      default: out.push_back(c); break;
    }
  }
  out.push_back('"'); return out;
}

bool read_string(std::istringstream& iss, std::string& out) {
  iss >> std::ws;
  if (iss.peek() == '"' || iss.peek() == '\'') {
    char quote = static_cast<char>(iss.get()); out.clear();
    while (true) {
      int c = iss.get(); if (c == EOF) break; char ch = static_cast<char>(c);
      if (ch == '\\') {
        int n = iss.get(); if (n == EOF) break; char nc = static_cast<char>(n);
        switch (nc) {
          case '"': out.push_back('"'); break;
          case '\'': out.push_back('\''); break;
          case '\\': out.push_back('\\'); break;
          case 'n': out.push_back('\n'); break;
          case 't': out.push_back('\t'); break;
          default: out.push_back(nc); break;
        }
      } else if (ch == quote) {
        break;
      } else {
        out.push_back(ch);
      }
    }
    return true;
  } else {
    out.clear();
    while (true) {
      int c = iss.peek(); if (c == EOF) break; if (std::isspace(c)) break;
      out.push_back(static_cast<char>(iss.get()));
    }
    return !out.empty();
  }
}

void print_commit_chain(std::shared_ptr<StorageBackend> backend, Hash start) {
  Hash cur = start;
  while (true) {
    auto bytes = backend->get(cur); if (!bytes.has_value()) break;
    Commit c = Commit::deserialise(*bytes);
    std::cout << to_hex(cur) << " " << format_timestamp(c.timestamp) << " " << quote_string(c.message) << "\n";
    if (c.parents.empty()) break; cur = c.parents[0];
  }
}

void print_help() {
  std::cout << "put <key> <value>\n";
  std::cout << "get <key> [iso8601]\n";
  std::cout << "del <key>\n";
  std::cout << "match <regex>\n";
  std::cout << "scan <begin> [end]\n";
  std::cout << "root\n";
  std::cout << "commit create <message>\n";
  std::cout << "commit show <hex>\n";
  std::cout << "commit checkout <hex>\n";
  std::cout << "commit list\n";
  std::cout << "commit log\n";
  std::cout << "commit head\n";
  std::cout << "branch create <name> <hex>\n";
  std::cout << "branch checkout <name>\n";
  std::cout << "branch list\n";
  std::cout << "branch head\n";
  std::cout << "branch cc <name> <hex>\n";
  std::cout << "repo init <path>\n";
  std::cout << "repo open <path>\n";
  std::cout << "diff <from-commit-hex> <to-commit-hex>\n";
  std::cout << "diff refs <from-ref> <to-ref>\n";
  std::cout << "merge <branch-name> <message>\n";
  std::cout << "merge ours <branch-name> <message>\n";
  std::cout << "merge theirs <branch-name> <message>\n";
}

} // namespace gitdb_repl
