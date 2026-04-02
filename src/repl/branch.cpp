#include "branch.hpp"
#include "util.hpp"
#include <iostream>

namespace gitdb_repl {
using namespace gitdb;

bool handle_branch(Repository& repo,
                   std::istringstream& iss) {
  std::string sub; if (!read_string(iss, sub)) { std::cout << "usage: branch <subcommand>\n"; return true; }
  if (sub == "create") {
    std::string name, hex; if (!read_string(iss, name) || !read_string(iss, hex)) { std::cout << "usage: branch create <name> <hex>\n"; return true; }
    auto parsed = from_hex(hex); if (!parsed.has_value()) { std::cout << "invalid hex\n"; return true; }
    auto res = repo.createBranch(name, *parsed);
    if (!res.has_value()) { std::cout << "error " << error_message(res.error()) << "\n"; } else { std::cout << "ok\n"; }
    return true;
  }
  if (sub == "checkout") {
    std::string name; if (!read_string(iss, name)) { std::cout << "usage: branch checkout <name>\n"; return true; }
    auto res = repo.checkout(name);
    if (!res.has_value()) { std::cout << "error " << error_message(res.error()) << "\n"; }
    else { std::cout << "ok\n"; }
    return true;
  }
  if (sub == "list") {
    auto names = repo.branches(); std::string hd = repo.current_branch();
    for (const auto& n : names) {
      std::cout << (n == hd ? "* " : "") << n << "\n";
    }
    return true;
  }
  if (sub == "head") {
    auto h = repo.current_branch(); std::cout << h << "\n";
    auto log = repo.log(1); if (!log.empty()) std::cout << to_hex(log[0].hash()) << "\n";
    return true;
  }
  if (sub == "cc") {
    std::string name, hex; if (!read_string(iss, name) || !read_string(iss, hex)) { std::cout << "usage: branch cc <name> <hex>\n"; return true; }
    auto parsed = from_hex(hex); if (!parsed.has_value()) { std::cout << "invalid hex\n"; return true; }
    auto created = repo.createBranch(name, *parsed);
    if (!created.has_value() && created.error() != Error::AlreadyExists) { std::cout << "error " << error_message(created.error()) << "\n"; return true; }
    auto res = repo.checkout(name);
    if (!res.has_value()) { std::cout << "error " << error_message(res.error()) << "\n"; return true; }
    std::cout << "ok\n"; return true;
  }
  std::cout << "unknown branch subcommand\n"; return true;
}

} // namespace gitdb_repl
