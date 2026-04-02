#pragma once

#include "gitdb/types.hpp"
#include "gitdb/storage/backend.hpp"

#include <memory>
#include <vector>

namespace gitdb {

// ------------------------------------------------------------------
// DiffEngine — computes key-level differences between two B-trees
// ------------------------------------------------------------------
// Works by walking both trees in parallel.  When a subtree's root
// hash matches in both trees it is skipped entirely — only divergent
// paths are visited.  Complexity is O(m) where m is the number of
// changed nodes, not the total data size.
// ------------------------------------------------------------------

class DiffEngine {
public:
  explicit DiffEngine(std::shared_ptr<StorageBackend> backend);

  /// Compute the set of differences between two B-tree roots.
  /// `from` is the older state, `to` is the newer state.
  /// Either may be kNullHash (empty tree).
  std::vector<DiffEntry> diff(const Hash& from, const Hash& to) const;

private:
  std::shared_ptr<StorageBackend> backend_;

  /// Recursive diff of two subtrees.
  void diff_recursive(const Hash& from,
                      const Hash& to,
                      std::vector<DiffEntry>& out) const;

  /// Collect all keys in a subtree (used when one side is kNullHash).
  void collect_all(const Hash& root,
                    DiffType type,
                    std::vector<DiffEntry>& out) const;
};

} // namespace gitdb
