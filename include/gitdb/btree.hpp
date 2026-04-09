#pragma once

#include "gitdb/node.hpp"
#include "gitdb/iterator.hpp"
#include "gitdb/storage/backend.hpp"

#include <memory>
#include <optional>
#include <string_view>
#include <vector>
#include <regex>

namespace gitdb {

// ------------------------------------------------------------------
// BTree — persistent, copy-on-write B-tree
// ------------------------------------------------------------------
// Every mutation (put / delete) produces a new root hash without
// altering any existing nodes.  Unchanged subtrees are shared across
// versions via content-addressable hashing.
// ------------------------------------------------------------------

class BTree {
public:
  /// Construct a B-tree that reads/writes nodes through `backend`.
  /// If `root` is kNullHash the tree is empty.
  explicit BTree(std::shared_ptr<StorageBackend> backend,
                  Hash root = kNullHash,
                  uint16_t order = kDefaultOrder);

  // ---- reads (do not modify the tree) ----------------------------

  /// Look up a key.  Returns the value or std::nullopt if not found.
  std::optional<Bytes> get(std::string_view key) const;

  /// Return true if the key exists.
  bool contains(std::string_view key) const;

  /// Create a forward iterator starting at `begin` (inclusive) and
  /// ending before `end` (exclusive).  An empty `end` means "to the
  /// last key".
  Iterator scan(std::string_view begin,
                std::string_view end = "") const;

  /// Regex match over all keys; returns matching keys with values in
  /// lexicographic order. This traverses the tree and should be used
  /// sparingly compared to prefix scans.
  std::vector<std::pair<std::string, Bytes>> match(const std::regex& re) const;

  // ---- writes (return a new root hash) ---------------------------

  /// Insert or update a key.  Returns the new root hash.
  Hash put(std::string_view key, ByteView value);

  /// Delete a key.  Returns the new root hash.
  /// If the key doesn't exist the tree is unchanged and the current
  /// root is returned.
  Hash del(std::string_view key);

  // ---- accessors -------------------------------------------------

  /// Current root hash (kNullHash if the tree is empty).
  const Hash& root() const { return root_; }

  /// Tree order.
  uint16_t order() const { return order_; }

private:
  std::shared_ptr<StorageBackend> backend_;
  Hash     root_;
  uint16_t order_;

  /// Load a node from the store.
  Node load(const Hash& hash) const;

  /// Write a node to the store and return its hash.
  Hash store(const Node& node);

  /// Recursive insert into the subtree rooted at `hash`.
  /// Returns the hash of the new subtree root.
  Hash insert_recursive(const Hash& hash,
                        std::string_view key,
                        ByteView value);

  /// Recursive delete from the subtree rooted at `hash`.
  Hash delete_recursive(const Hash& hash,
                        std::string_view key);

  /// Split a full child of `parent` at index `child_idx`.
  /// Returns the new parent node (not yet stored).
  Node split_child(Node parent, size_t child_idx);

  /// Merge or redistribute to fix an underflowing child.
  Node fix_child(Node parent, size_t child_idx);
};

} // namespace gitdb
