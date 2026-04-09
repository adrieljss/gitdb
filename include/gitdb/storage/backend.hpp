#pragma once

#include "gitdb/types.hpp"

#include <optional>

namespace gitdb {

// ------------------------------------------------------------------
// StorageBackend — abstract interface for persisting objects
// ------------------------------------------------------------------
// Every object (node, blob, commit) is stored as
//     hash → raw bytes
// in a content-addressable fashion.
// ------------------------------------------------------------------

class StorageBackend {
public:
  virtual ~StorageBackend() = default;

  /// Store an object.  Returns the hash (which is also the key).
  /// If the object already exists this is a no-op.
  virtual Hash put(const Bytes& data) = 0;

  /// Retrieve an object by hash.  Returns std::nullopt if not found.
  virtual std::optional<Bytes> get(const Hash& hash) const = 0;

  /// Check whether an object exists.
  virtual bool exists(const Hash& hash) const = 0;

  /// Delete an object (used by garbage collection).
  /// Returns true if the object existed and was deleted.
  virtual bool remove(const Hash& hash) = 0;

  // ---- ref helpers ------------------------------------------------

  /// Read a named ref (branch or tag) → commit hash.
  virtual std::optional<Hash> read_ref(const std::string& name) const = 0;

  /// Write a named ref.
  virtual void write_ref(const std::string& name, const Hash& hash) = 0;

  /// Delete a named ref.  Returns true if it existed.
  virtual bool delete_ref(const std::string& name) = 0;

  /// List all refs matching an optional prefix (e.g. "heads/").
  virtual std::vector<std::string> list_refs(
      const std::string& prefix = "") const = 0;

  // ---- HEAD -------------------------------------------------------

  /// Read the current HEAD (branch name).
  virtual std::string read_head() const = 0;

  /// Write the current HEAD.
  virtual void write_head(const std::string& branch_name) = 0;

  /// Persist a specific set of objects (by hash) from any staging layer to
  /// durable storage. Backends without staging can ignore this.
  virtual void flush_allowlist(const std::vector<Hash>& allow) = 0;

  /// List all object hashes stored.
  virtual std::vector<Hash> list_objects() const = 0;
};

} // namespace gitdb
