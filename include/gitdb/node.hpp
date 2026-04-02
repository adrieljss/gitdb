#pragma once

#include "gitdb/types.hpp"

#include <vector>

namespace gitdb {

// ------------------------------------------------------------------
// B-tree node
// ------------------------------------------------------------------
// Nodes are immutable once written to the store.  Mutations produce
// new Node objects rather than modifying in place (copy-on-write).
// ------------------------------------------------------------------

/// Configurable tree order.  A node holds at most (2*B - 1) keys.
constexpr uint16_t kDefaultOrder = 128;

/// Values larger than this (bytes) are stored as separate blobs in the
/// object store; the leaf holds only the blob hash.
constexpr size_t kInlineValueThreshold = 4096;

struct Node {
  bool is_leaf = true;

  /// Sorted keys (byte-strings compared lexicographically).
  std::vector<std::string> keys;

  /// Leaf-only: values corresponding to each key.
  /// If a value exceeds kInlineValueThreshold the Bytes here contain the
  /// blob hash (kHashSize bytes) rather than the raw value, and the
  /// `large_value_flags` bit is set.
  std::vector<Bytes> values;

  /// Per-value flag: true when `values[i]` holds a blob hash, not the
  /// raw value.  Always the same length as `values`.
  std::vector<bool> large_value_flags;

  /// Internal-only: child node hashes.  kids.size() == keys.size() + 1.
  std::vector<Hash> children;

  // ---- helpers ---------------------------------------------------

  /// Number of keys stored in this node.
  size_t size() const { return keys.size(); }

  /// Is this node full (at maximum capacity for a given order)?
  bool is_full(uint16_t order = kDefaultOrder) const {
      return keys.size() >= static_cast<size_t>(2 * order - 1);
  }

  /// Serialise the node to bytes (for hashing & storage).
  Bytes serialise() const;

  /// Deserialise bytes back into a Node.
  static Node deserialise(const Bytes& data);

  /// Compute the content-addressed hash of this node.
  Hash hash() const;
};

} // namespace gitdb
