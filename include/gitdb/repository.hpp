#pragma once

#include "gitdb/branch.hpp"
#include "gitdb/btree.hpp"
#include "gitdb/commit.hpp"
#include "gitdb/diff.hpp"
#include "gitdb/iterator.hpp"
#include "gitdb/merge.hpp"
#include "gitdb/types.hpp"
#include "gitdb/storage/backend.hpp"

#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <regex>

namespace gitdb {

// ------------------------------------------------------------------
// Repository — the primary user-facing interface to GitDB
// ------------------------------------------------------------------
// A repository owns a storage backend and exposes:
//   - KV operations:  get, put, del, scan
//   - Versioning:     commit, log, at, diff
//   - Branching:      createBranch, checkout, merge
//
// Writes are staged in a working B-tree.  Calling commit() persists
// the current root as an immutable snapshot.
// ------------------------------------------------------------------

class Repository {
public:
  // ---- construction ----------------------------------------------

  /// Open or create a disk-backed repository at `path`.
  explicit Repository(std::string_view path,
                      uint16_t btree_order = kDefaultOrder);

  /// Create a repository with a custom storage backend (e.g. memory).
  explicit Repository(std::shared_ptr<StorageBackend> backend,
                      uint16_t btree_order = kDefaultOrder);

  ~Repository();

  // non-copyable, movable
  Repository(const Repository&) = delete;
  Repository& operator=(const Repository&) = delete;
  Repository(Repository&&) noexcept;
  Repository& operator=(Repository&&) noexcept;

  // ---- KV reads --------------------------------------------------

  /// Get the value for `key` on the current branch HEAD.
  /// Returns std::nullopt if the key doesn't exist.
  std::optional<Bytes> get(std::string_view key) const;

  /// Get the value for `key` at a specific point in time.
  /// Finds the latest commit at or before `ts` on the current branch.
  std::optional<Bytes> get(std::string_view key,
                            const Timestamp& ts) const;

  /// Get the value for `key` at a specific commit.
  std::optional<Bytes> get_at(std::string_view key,
                              const Hash& commit_hash) const;

  /// Check if a key exists on the current branch HEAD.
  bool contains(std::string_view key) const;

  /// Range scan [begin, end) on the current working tree.
  Iterator scan(std::string_view begin,
                std::string_view end = "") const;

  /// Regex match over all keys; expensive vs. prefix scan. Returns matching
  /// key/value pairs in lexicographic order.
  std::vector<std::pair<std::string, Bytes>> match(const std::regex& re) const;

  // ---- KV writes (staged until commit) ---------------------------

  /// Insert or update a key-value pair in the working tree.
  void put(std::string_view key, ByteView value);

  /// Convenience overload accepting a string value.
  void put(std::string_view key, std::string_view value);

  /// Delete a key from the working tree.
  void del(std::string_view key);

  /// Are there uncommitted changes in the working tree?
  bool is_dirty() const;

  // ---- commits ---------------------------------------------------

  /// Commit the current working tree, producing an immutable snapshot.
  /// Returns the new commit hash.
  std::expected<Hash, Error> commit(std::string_view message);

  /// Return the commit history of the current branch (newest first).
  std::vector<Commit> log(size_t max_count = 0) const;

  /// Load a single commit by hash.
  std::expected<Commit, Error> get_commit(const Hash& hash) const;

  // ---- time travel -----------------------------------------------

  /// Return a read-only snapshot at a given commit.  The returned
  /// Repository shares the storage backend but is fixed to that
  /// commit's B-tree root.
  std::expected<Repository, Error> at(const Hash& commit_hash) const;

  // ---- branches --------------------------------------------------

  /// Create a new branch at the current HEAD commit.
  std::expected<void, Error> createBranch(std::string_view name);

  /// Create a new branch at a specific commit.
  std::expected<void, Error> createBranch(std::string_view name,
                                          const Hash& commit_hash);

  /// Switch the working tree to a different branch.
  /// Fails if there are uncommitted changes.
  std::expected<void, Error> checkout(std::string_view name);

  /// List all branch names.
  std::vector<std::string> branches() const;

  /// Get the name of the current branch.
  std::string current_branch() const;

  // ---- merging ---------------------------------------------------

  /// Merge another branch into the current branch.
  std::expected<MergeResult, Error> merge(std::string_view branch_name,
                                          std::string_view message = "");

  /// Set a conflict resolver for merges.
  void setConflictResolver(ConflictResolver resolver);

  // ---- diffing ---------------------------------------------------

  /// Diff between two commits (by hash).
  std::vector<DiffEntry> diff(const Hash& from, const Hash& to) const;

  /// Diff between two refs (branch names, tags, or "branch~N" syntax).
  std::expected<std::vector<DiffEntry>, Error>
  diff(std::string_view from_ref, std::string_view to_ref) const;

  // ---- tags ------------------------------------------------------

  /// Create an immutable tag pointing at a commit.
  std::expected<void, Error> tag(std::string_view name,
                                  const Hash& commit_hash);

  /// Create a tag pointing at the current HEAD commit.
  std::expected<void, Error> tag(std::string_view name);

  /// Resolve a tag to its commit hash.
  std::optional<Hash> resolve_tag(std::string_view name) const;

  // ---- maintenance ----------------------------------------------

  std::pair<size_t, size_t> gc();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace gitdb
