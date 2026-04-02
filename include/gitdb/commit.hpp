#pragma once

#include "gitdb/types.hpp"

#include <string>
#include <vector>

namespace gitdb {

// ------------------------------------------------------------------
// Commit — an immutable snapshot of the database
// ------------------------------------------------------------------
// A commit records:
//   - the B-tree root hash (the full state of the KV store)
//   - zero or more parent commit hashes (0 for initial, 2 for merge)
//   - a timestamp
//   - a human-readable message
// ------------------------------------------------------------------

struct Commit {
  Hash                root;       // B-tree root hash for this snapshot
  std::vector<Hash>   parents;    // parent commit(s) — empty for initial commit
  Timestamp           timestamp;  // when the commit was created
  std::string         message;    // user-provided description

  /// Serialise the commit to bytes for hashing & storage.
  Bytes serialise() const;

  /// Deserialise bytes into a Commit.
  static Commit deserialise(const Bytes& data);

  /// Compute the content-addressed hash of this commit.
  Hash hash() const;

  /// Is this a merge commit (more than one parent)?
  bool is_merge() const { return parents.size() > 1; }

  /// Is this the initial commit (no parents)?
  bool is_root() const { return parents.empty(); }
};

} // namespace gitdb
