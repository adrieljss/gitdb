#include "commit.hpp"
#include "util.hpp"
#include "gitdb/commit.hpp"
#include <iostream>

namespace gitdb_repl {
using namespace gitdb;

bool handle_commit(Repository& repo,
                   std::istringstream& iss) {
  std::string sub; if (!read_string(iss, sub)) { std::cout << "usage: commit <subcommand>\n"; return true; }
  if (sub == "create") {
    std::string msg; if (!read_string(iss, msg)) { std::cout << "usage: commit create <message>\n"; return true; }
    auto h = repo.commit(msg);
    if (!h.has_value()) { std::cout << "error " << error_message(h.error()) << "\n"; return true; }
    std::cout << to_hex(*h) << "\n"; return true;
  }
  if (sub == "show") {
    std::string hex; if (!read_string(iss, hex)) { std::cout << "usage: commit show <hex>\n"; return true; }
    auto parsed = from_hex(hex); if (!parsed.has_value()) { std::cout << "invalid hex\n"; return true; }
    auto cexp = repo.get_commit(*parsed); if (!cexp.has_value()) { std::cout << "error " << error_message(cexp.error()) << "\n"; return true; }
    Commit c = *cexp;
    std::cout << "root " << to_hex(c.root) << "\n";
    std::cout << "parents " << c.parents.size() << "\n";
    for (const auto& p : c.parents) std::cout << "  " << to_hex(p) << "\n";
    std::cout << "timestamp " << format_timestamp(c.timestamp) << "\n";
    std::cout << "message " << quote_string(c.message) << "\n";
    return true;
  }
  if (sub == "list" || sub == "log" || sub == "ls") {
    auto commits = repo.log();
    if (commits.empty()) { std::cout << "(empty)\n"; return true; }
    for (const auto& c : commits) {
      std::cout << to_hex(c.hash()) << " " << format_timestamp(c.timestamp) << " " << quote_string(c.message) << "\n";
    }
    return true;
  }
  if (sub == "head") {
    auto commits = repo.log(1); if (commits.empty()) { std::cout << "(empty)\n"; return true; }
    const auto& c = commits[0];
    std::cout << to_hex(c.hash()) << " " << format_timestamp(c.timestamp) << " " << quote_string(c.message) << "\n"; return true;
  }
  if (sub == "checkout") {
    std::string hex; if (!read_string(iss, hex)) { std::cout << "usage: commit checkout <hex>\n"; return true; }
    auto parsed = from_hex(hex); if (!parsed.has_value()) { std::cout << "invalid hex\n"; return true; }
    std::string bn = "detached";
    (void)repo.createBranch(bn, *parsed);
    auto res = repo.checkout(bn);
    if (!res.has_value()) { std::cout << "error " << error_message(res.error()) << "\n"; return true; }
    std::cout << "ok\n"; return true;
  }
  std::cout << "unknown commit subcommand\n"; return true;
}

} // namespace gitdb_repl
