#pragma once
#include "gitdb/gitdb.hpp"
#include <sstream>
#include <string>
namespace gitdb_repl {
using namespace gitdb;
bool handle_kv(Repository& repo, const std::string& cmd, std::istringstream& iss);
}
