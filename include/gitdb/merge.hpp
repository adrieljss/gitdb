#pragma once

#include "gitdb/node.hpp"
#include "gitdb/commit.hpp"
#include "gitdb/types.hpp"
#include "gitdb/storage/backend.hpp"

#include <memory>
#include <string>
#include <vector>

namespace gitdb {

// ------------------------------------------------------------------
// MergeResult
// ------------------------------------------------------------------

struct MergeResult {
  bool success;             // true if merge completed without unresolved conflicts
  Hash commit_hash;         // hash of the merge commit (only valid if success == true)
  std::vector<Conflict> conflicts; // unresolved conflicts (empty on success)
};

// ------------------------------------------------------------------
// MergeEngine — three-way merge of two B-tree snapshots
// ------------------------------------------------------------------
// Steps:
//   1. Find the common ancestor (merge base) of the two commits.
//   2. Diff base→ours and base→theirs.
//   3. Apply non-conflicting changes; invoke the conflict resolver
//      for overlapping keys.
//   4. Produce a new B-tree root and merge commit.
// ------------------------------------------------------------------

class MergeEngine {
public:
  MergeEngine(std::shared_ptr<StorageBackend> backend,
              uint16_t btree_order = kDefaultOrder);

  /// Set a conflict resolver.  If none is set, conflicts cause the
  /// merge to fail and return success == false.
  void set_conflict_resolver(ConflictResolver resolver);

  /// Perform a three-way merge.
  ///   `ours`   — commit hash of the current branch
  ///   `theirs` — commit hash of the branch being merged in
  ///   `message` — commit message for the resulting merge commit
  MergeResult merge(const Hash& ours,
                    const Hash& theirs,
                    const std::string& message);

  /// Find the common ancestor of two commits (the merge base).
  /// Returns kNullHash if no common ancestor exists.
  Hash find_merge_base(const Hash& a, const Hash& b) const;

private:
  std::shared_ptr<StorageBackend> backend_;
  uint16_t                        btree_order_;
  ConflictResolver                resolver_;

  /// Load a commit from the store.
  Commit load_commit(const Hash& hash) const;
};

} // namespace gitdb
