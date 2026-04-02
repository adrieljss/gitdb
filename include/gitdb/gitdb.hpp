#pragma once

// gitdb.hpp — single-include header for GitDB
//
// Usage:
//   #include <gitdb/gitdb.hpp>

#include "gitdb/types.hpp"
#include "gitdb/node.hpp"
#include "gitdb/iterator.hpp"
#include "gitdb/btree.hpp"
#include "gitdb/commit.hpp"
#include "gitdb/branch.hpp"
#include "gitdb/diff.hpp"
#include "gitdb/merge.hpp"
#include "gitdb/repository.hpp"
#include "gitdb/storage/backend.hpp"
#include "gitdb/storage/disk.hpp"
#include "gitdb/storage/memory.hpp"

// cryptography
#include "gitdb/detail/sha256.hpp"