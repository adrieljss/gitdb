#pragma once
#include "gitdb/gitdb.hpp"
#include <memory>
#include <sstream>
namespace gitdb_repl {
using namespace gitdb;
bool handle_commit(Repository& repo, std::istringstream& iss);
}
