#include "diff.hpp"
#include "util.hpp"
#include "gitdb/commit.hpp"
#include "gitdb/diff.hpp"
#include <iostream>

namespace gitdb_repl {
using namespace gitdb;

static void print_change(const DiffEntry& e) {
  if (e.type == DiffType::Put) {
    std::string oldv(e.old_value.begin(), e.old_value.end());
    std::string newv(e.new_value.begin(), e.new_value.end());
    std::cout << "PUT " << quote_string(e.key) << " " << quote_string(oldv) << " -> " << quote_string(newv) << "\n";
  } else {
    std::string oldv(e.old_value.begin(), e.old_value.end());
    std::cout << "DEL " << quote_string(e.key) << " " << quote_string(oldv) << "\n";
  }
}

bool handle_diff(Repository& repo,
                 std::istringstream& iss) {
  std::string sub;
  if (!read_string(iss, sub)) {
    std::cout << "usage: diff <from-commit-hex> <to-commit-hex>\n";
    std::cout << "       diff refs <from-ref> <to-ref>\n";
    return true;
  }
  if (sub == "refs") {
    std::string a, b;
    if (!read_string(iss, a) || !read_string(iss, b)) {
      std::cout << "usage: diff refs <from-ref> <to-ref>\n";
      return true;
    }
    auto changes = repo.diff(a, b);
    if (!changes.has_value()) { std::cout << "error " << error_message(changes.error()) << "\n"; return true; }
    for (const auto& e : *changes) print_change(e);
    return true;
  }
  std::string from_hex_str = sub;
  std::string to_hex_str;
  if (!read_string(iss, to_hex_str)) {
    std::cout << "usage: diff <from-commit-hex> <to-commit-hex>\n";
    return true;
  }
  auto fa = from_hex(from_hex_str);
  auto fb = from_hex(to_hex_str);
  if (!fa || !fb) { std::cout << "invalid hex\n"; return true; }
  auto changes = repo.diff(*fa, *fb);
  for (const auto& e : changes) print_change(e);
  return true;
}

} // namespace gitdb_repl
