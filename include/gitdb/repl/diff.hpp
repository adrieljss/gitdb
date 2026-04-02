#pragma once
#include "gitdb/gitdb.hpp"
#include <memory>
#include <sstream>
namespace gitdb_repl {
using namespace gitdb;
bool handle_diff(Repository& repo, std::istringstream& iss);
}
