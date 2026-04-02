#pragma once
#include "gitdb/gitdb.hpp"
#include <memory>
#include <sstream>
#include <string>
namespace gitdb_repl {
using namespace gitdb;
Bytes to_bytes(const std::string& s);
bool read_string(std::istringstream& iss, std::string& out);
std::string quote_string(const std::string& s);
void print_commit_chain(std::shared_ptr<StorageBackend> backend, Hash start);
void print_help();
}
