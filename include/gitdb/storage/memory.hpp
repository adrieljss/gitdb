#pragma once

#include "gitdb/storage/backend.hpp"

#include <map>
#include <unordered_map>

namespace gitdb {

// ------------------------------------------------------------------
// MemoryBackend — in-memory storage for unit tests & ephemeral use
// ------------------------------------------------------------------

class MemoryBackend : public StorageBackend {
public:
  MemoryBackend() = default;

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

  void        flush_allowlist(const std::vector<Hash>&) override {}
  std::vector<Hash> list_objects() const override;

  /// Return the total number of objects stored (useful in tests).
  size_t object_count() const { return objects_.size(); }

private:
  /// We need a hash-compatible key for unordered_map.
  struct HashHasher {
    size_t operator()(const Hash& h) const {
      // Use the first 8 bytes of the SHA-256 as the bucket hash.
      size_t val = 0;
      for (int i = 0; i < 8; ++i)
          val = (val << 8) | h[i];
      return val;
    }
  };

  std::unordered_map<Hash, Bytes, HashHasher> objects_;
  std::map<std::string, Hash>                 refs_;
  std::string                                 head_ = "main";
};

} // namespace gitdb
