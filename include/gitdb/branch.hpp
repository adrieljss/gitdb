#pragma once

#include "gitdb/commit.hpp"
#include "gitdb/storage/backend.hpp"

#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gitdb {

// ------------------------------------------------------------------
// BranchManager — manages named branch refs and HEAD
// ------------------------------------------------------------------

class BranchManager {
public:
  explicit BranchManager(std::shared_ptr<StorageBackend> backend);

  /// Create a new branch pointing at `commit_hash`.
  std::expected<void, Error> create(std::string_view name,
                                    const Hash& commit_hash);

  /// Delete a branch.  Fails if it is the current HEAD branch.
  std::expected<void, Error> remove(std::string_view name);

  /// Switch HEAD to the named branch.
  std::expected<void, Error> checkout(std::string_view name);

  /// Get the commit hash a branch points to.
  std::optional<Hash> resolve(std::string_view name) const;

  /// Advance a branch pointer to a new commit.
  void advance(std::string_view name, const Hash& commit_hash);

  /// List all branch names.
  std::vector<std::string> list() const;

  /// Get the name of the current HEAD branch.
  std::string head() const;

  /// Resolve HEAD to its commit hash.
  std::optional<Hash> head_commit() const;

private:
  std::shared_ptr<StorageBackend> backend_;

  /// Internal ref name for a branch: "heads/<n>".
  static std::string ref_name(std::string_view branch);
};

} // namespace gitdb
