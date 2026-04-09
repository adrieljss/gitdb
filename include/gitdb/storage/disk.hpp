#pragma once

#include "gitdb/storage/backend.hpp"

#include <filesystem>
#include <shared_mutex>
#include <unordered_map>
#include <string>

namespace gitdb {

// ------------------------------------------------------------------
// DiskBackend — stores objects as individual files on disk
// ------------------------------------------------------------------
//
// Layout:
//   <root>/objects/<2-char prefix>/<full hex hash>
//   <root>/refs/heads/<branch>
//   <root>/refs/tags/<tag>
//   <root>/HEAD
//   <root>/config
// ------------------------------------------------------------------

class DiskBackend : public StorageBackend {
public:
  /// Construct a disk backend rooted at `path`.
  /// Creates the directory structure if it doesn't exist.
  explicit DiskBackend(const std::filesystem::path& root);

  Hash                put(const Bytes& data) override;
  std::optional<Bytes> get(const Hash& hash) const override;
  bool                exists(const Hash& hash) const override;
  bool                remove(const Hash& hash) override;

  std::optional<Hash> read_ref(const std::string& name) const override;
  void                write_ref(const std::string& name, const Hash& hash) override;
  bool                delete_ref(const std::string& name) override;
  std::vector<std::string> list_refs(const std::string& prefix = "") const override;

  std::string read_head() const override;
  void        write_head(const std::string& branch_name) override;
  void        flush_allowlist(const std::vector<Hash>& allow) override;
  std::vector<Hash> list_objects() const override;

private:
  std::filesystem::path root_;
  mutable std::shared_mutex    mu_; // single-writer/multi-reader
  mutable std::unordered_map<std::string, Bytes> staging_; // in-memory staging of objects

  /// Resolve a hash to its on-disk path.
  std::filesystem::path object_path(const Hash& hash) const;

  /// Resolve a ref name to its on-disk path.
  std::filesystem::path ref_path(const std::string& name) const;

  /// Ensure parent directories exist for a path.
  static void ensure_parent(const std::filesystem::path& p);

  /// Flush staged objects to disk; caller must hold a unique lock.
  void flush_staging_unlocked();
};

} // namespace gitdb
