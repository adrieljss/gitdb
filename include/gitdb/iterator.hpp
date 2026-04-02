#pragma once

#include "gitdb/types.hpp"

#include <memory>
#include <string>

namespace gitdb {

class StorageBackend;

// ------------------------------------------------------------------
// Iterator — range scan over a B-tree snapshot
// ------------------------------------------------------------------
// Walks leaf nodes in key order.  The iterator holds a snapshot of the
// path from root to the current leaf, so it is not invalidated by
// concurrent writes (they produce a new root; this iterator still
// reads the old one).
// ------------------------------------------------------------------

class Iterator {
public:
  /// Construct an iterator over the tree rooted at `root`, bounded
  /// by [begin, end).  An empty `end` means "no upper bound".
  Iterator(std::shared_ptr<StorageBackend> backend,
            Hash root,
            std::string begin,
            std::string end);
  ~Iterator();

  /// Is the iterator positioned on a valid key?
  bool valid() const;

  /// Current key.  Undefined behaviour if !valid().
  const std::string& key() const;

  /// Current value.  Undefined behaviour if !valid().
  const Bytes& value() const;

  /// Advance to the next key.  No-op if already at end.
  void next();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace gitdb
