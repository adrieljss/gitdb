#include "merge.hpp"
#include "util.hpp"
#include "gitdb/commit.hpp"
#include "gitdb/merge.hpp"
#include <iostream>
namespace gitdb_repl {
using namespace gitdb;

static void print_conflict(const Conflict& c) {
  std::string sb(c.base.begin(), c.base.end());
  std::string so(c.ours.begin(), c.ours.end());
  std::string st(c.theirs.begin(), c.theirs.end());
  std::cout << "CONFLICT " << quote_string(c.key) << " base=" << quote_string(sb)
            << " ours=" << quote_string(so) << " theirs=" << quote_string(st) << "\n";
}

bool handle_merge(Repository& repo,
                  std::istringstream& iss) {
  std::string tok;
  if (!read_string(iss, tok)) {
    std::cout << "usage: merge <branch-name> <message>\n";
    std::cout << "       merge ours <branch-name> <message>\n";
    std::cout << "       merge theirs <branch-name> <message>\n";
    return true;
  }

  bool choose_ours = false, choose_theirs = false;
  std::string branch, message;
  if (tok == "ours") {
    choose_ours = true;
    if (!read_string(iss, branch) || !read_string(iss, message)) {
      std::cout << "usage: merge ours <branch-name> <message>\n";
      return true;
    }
  } else if (tok == "theirs") {
    choose_theirs = true;
    if (!read_string(iss, branch) || !read_string(iss, message)) {
      std::cout << "usage: merge theirs <branch-name> <message>\n";
      return true;
    }
  } else {
    branch = tok;
    if (!read_string(iss, message)) {
      std::cout << "usage: merge <branch-name> <message>\n";
      return true;
    }
  }

  if (choose_ours) {
    repo.setConflictResolver([](const Conflict& c) { return std::optional<Bytes>(c.ours); });
  } else if (choose_theirs) {
    repo.setConflictResolver([](const Conflict& c) { return std::optional<Bytes>(c.theirs); });
  }
  auto resExp = repo.merge(branch, message);
  if (!resExp.has_value()) { std::cout << "error " << error_message(resExp.error()) << "\n"; return true; }
  const auto& res = *resExp;
  if (!res.success) {
    std::cout << "merge failed with " << res.conflicts.size() << " conflict(s)\n";
    for (const auto& c : res.conflicts) print_conflict(c);
    return true;
  }
  std::cout << to_hex(res.commit_hash) << "\n";
  return true;
}

} // namespace gitdb_repl
