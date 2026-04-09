#include "gitdb/btree.hpp"
#include "gitdb/storage/backend.hpp"
#include "gitdb/types.hpp"
#include "gitdb/node.hpp"
#include <algorithm>
#include <regex>

namespace gitdb {

static size_t lower_bound_keys(const std::vector<std::string>& keys, std::string_view key) {
  return std::lower_bound(keys.begin(), keys.end(), key) - keys.begin();
}

BTree::BTree(std::shared_ptr<StorageBackend> backend, Hash root, uint16_t order)
  : backend_(std::move(backend)), root_(root), order_(order) {}

std::optional<Bytes> BTree::get(std::string_view key) const {
  if (root_ == kNullHash) return std::nullopt;
  Hash cur = root_;
  while (true) {
    Node n = load(cur);
    size_t pos = lower_bound_keys(n.keys, key);
    if (n.is_leaf) {
      if (pos < n.keys.size() && n.keys[pos] == key) {
        const Bytes& v = n.values[pos];
        if (n.large_value_flags[pos]) {
          Hash h{};
          std::copy(v.begin(), v.begin() + kHashSize, h.begin());
          auto blob = backend_->get(h);
          if (blob) return blob;
          return std::nullopt;
        }
        return v;
      }
      return std::nullopt;
    } else {
      size_t child_idx = (pos < n.keys.size() && n.keys[pos] == key) ? pos + 1 : pos;
      cur = n.children[child_idx];
    }
  }
}

bool BTree::contains(std::string_view key) const {
  if (root_ == kNullHash) return false;
  Hash cur = root_;
  while (true) {
    Node n = load(cur);
    size_t pos = lower_bound_keys(n.keys, key);
    if (n.is_leaf) {
      return (pos < n.keys.size() && n.keys[pos] == key);
    } else {
      size_t child_idx = (pos < n.keys.size() && n.keys[pos] == key) ? pos + 1 : pos;
      cur = n.children[child_idx];
    }
  }
}

Iterator BTree::scan(std::string_view begin, std::string_view end) const {
  return Iterator(backend_, root_, std::string(begin), std::string(end));
}

std::vector<std::pair<std::string, Bytes>> BTree::match(const std::regex& re) const {
  std::vector<std::pair<std::string, Bytes>> out;
  auto it = scan("", "");
  while (it.valid()) {
    const std::string& k = it.key();
    if (std::regex_match(k, re)) {
      out.emplace_back(k, it.value());
    }
    it.next();
  }
  return out;
}

Hash BTree::put(std::string_view key, ByteView value) {
  Bytes v(value.begin(), value.end());
  if (root_ == kNullHash) {
    Node leaf;
    leaf.is_leaf = true;
    leaf.keys = {std::string(key)};
    leaf.values = {v};
    leaf.large_value_flags = {false};
    root_ = store(leaf);
    return root_;
  }
  Node r = load(root_);
  if (r.is_full(order_)) {
    Node new_root;
    new_root.is_leaf = false;
    new_root.children = {root_};
    r = split_child(new_root, 0);
    root_ = store(r);
  }
  root_ = insert_recursive(root_, key, v);
  return root_;
}

Hash BTree::del(std::string_view key) {
  if (root_ == kNullHash) return root_;
  root_ = delete_recursive(root_, key);
  // Shrink height if root became empty internal node
  Node n = load(root_);
  if (!n.is_leaf && n.keys.empty() && !n.children.empty()) {
    root_ = n.children.front();
  }
  return root_;
}

Node BTree::load(const Hash& hash) const {
  if (hash == kNullHash) return Node{};
  auto bytes = backend_->get(hash);
  if (!bytes) return Node{};
  return Node::deserialise(*bytes);
}

Hash BTree::store(const Node& node) {
  Node n = node;
  if (n.is_leaf) {
    for (size_t i = 0; i < n.values.size(); ++i) {
      if (n.values[i].size() > kInlineValueThreshold && !n.large_value_flags[i]) {
        Hash blob_hash = backend_->put(n.values[i]);
        Bytes ref(blob_hash.begin(), blob_hash.end());
        n.values[i] = std::move(ref);
        n.large_value_flags[i] = true;
      }
    }
  }
  Bytes bytes = n.serialise();
  return backend_->put(bytes);
}

Hash BTree::insert_recursive(const Hash& hash, std::string_view key, ByteView value) {
  Node n = load(hash);
  if (n.is_leaf) {
    size_t pos = lower_bound_keys(n.keys, key);
    if (pos < n.keys.size() && n.keys[pos] == key) {
      n.values[pos] = Bytes(value.begin(), value.end());
      n.large_value_flags[pos] = false;
    } else {
      n.keys.insert(n.keys.begin() + pos, std::string(key));
      n.values.insert(n.values.begin() + pos, Bytes(value.begin(), value.end()));
      n.large_value_flags.insert(n.large_value_flags.begin() + pos, false);
    }
    return store(n);
  } else {
    size_t pos = lower_bound_keys(n.keys, key);
    if (pos < n.keys.size() && n.keys[pos] == key) ++pos;
    Node child = load(n.children[pos]);
    if (child.is_full(order_)) {
      n = split_child(n, pos);
      // After split, decide which of the two children to descend into
      if (key > n.keys[pos]) ++pos;
    }
    Hash new_child = insert_recursive(n.children[pos], key, value);
    n.children[pos] = new_child;
    return store(n);
  }
}

Hash BTree::delete_recursive(const Hash& hash, std::string_view key) {
  Node n = load(hash);
  size_t t = order_;
  size_t pos = lower_bound_keys(n.keys, key);

  if (n.is_leaf) {
    if (pos < n.keys.size() && n.keys[pos] == key) {
      n.keys.erase(n.keys.begin() + pos);
      n.values.erase(n.values.begin() + pos);
      n.large_value_flags.erase(n.large_value_flags.begin() + pos);
      if (n.keys.empty()) return kNullHash;
      return store(n);
    }
    return hash;
  }

  if (pos < n.keys.size() && n.keys[pos] == key) {
    // Key is in internal node n at index pos
    Node left  = load(n.children[pos]);
    Node right = load(n.children[pos + 1]);
    if (left.size() >= t) {
      // Replace with predecessor (max in left subtree)
      Hash cur = n.children[pos];
      Node m = load(cur);
      while (!m.is_leaf) {
        cur = m.children.back();
        m = load(cur);
      }
      std::string pred = m.keys.back();
      n.keys[pos] = pred;
      Hash new_left = delete_recursive(n.children[pos], pred);
      n.children[pos] = new_left;
      return store(n);
    } else if (right.size() >= t) {
      // Replace with successor (min in right subtree)
      Hash cur = n.children[pos + 1];
      Node m = load(cur);
      while (!m.is_leaf) {
        cur = m.children.front();
        m = load(cur);
      }
      std::string succ = m.keys.front();
      n.keys[pos] = succ;
      Hash new_right = delete_recursive(n.children[pos + 1], succ);
      n.children[pos + 1] = new_right;
      return store(n);
    } else {
      // Merge left + key + right into one node and delete within it
      Node merged;
      merged.is_leaf = left.is_leaf; // both children have same leaf flag
      // keys
      merged.keys = left.keys;
      merged.keys.push_back(n.keys[pos]);
      merged.keys.insert(merged.keys.end(), right.keys.begin(), right.keys.end());
      if (merged.is_leaf) {
        merged.values = left.values;
        merged.values.insert(merged.values.end(), right.values.begin(), right.values.end());
        merged.large_value_flags = left.large_value_flags;
        merged.large_value_flags.insert(merged.large_value_flags.end(),
                                        right.large_value_flags.begin(), right.large_value_flags.end());
      } else {
        merged.children = left.children;
        merged.children.insert(merged.children.end(), right.children.begin(), right.children.end());
      }
      Hash merged_h = store(merged);
      n.keys.erase(n.keys.begin() + pos);
      n.children[pos] = merged_h;
      n.children.erase(n.children.begin() + pos + 1);
      Hash new_child = delete_recursive(n.children[pos], key);
      n.children[pos] = new_child;
      // If n becomes empty (and is not root context here), return single child
      if (n.keys.empty()) return n.children.front();
      return store(n);
    }
  } else {
    // Key lies in subtree; ensure child has at least t keys before descending
    size_t child_idx = pos;
    Node child = load(n.children[child_idx]);
    if (child.size() < t) {
      n = fix_child(n, child_idx);
    }
    // After fix, recompute child reference and possibly child_idx bounds
    if (child_idx > n.children.size() - 1) child_idx = n.children.size() - 1;
    Hash new_child = delete_recursive(n.children[child_idx], key);
    n.children[child_idx] = new_child;
    if (n.keys.empty()) {
      if (!n.children.empty()) return n.children.front();
      return kNullHash;
    }
    return store(n);
  }
}

Node BTree::split_child(Node parent, size_t child_idx) {
  Node child = load(parent.children[child_idx]);
  size_t t = order_;
  size_t median = t - 1;
  Node left, right;
  left.is_leaf = child.is_leaf;
  right.is_leaf = child.is_leaf;
  // keys
  left.keys.assign(child.keys.begin(), child.keys.begin() + median);
  right.keys.assign(child.keys.begin() + median + 1, child.keys.end());
  if (child.is_leaf) {
    left.values.assign(child.values.begin(), child.values.begin() + median);
    right.values.assign(child.values.begin() + median + 1, child.values.end());
    left.large_value_flags.assign(child.large_value_flags.begin(), child.large_value_flags.begin() + median);
    right.large_value_flags.assign(child.large_value_flags.begin() + median + 1, child.large_value_flags.end());
  } else {
    left.children.assign(child.children.begin(), child.children.begin() + median + 1);
    right.children.assign(child.children.begin() + median + 1, child.children.end());
  }
  Hash left_h = store(left);
  Hash right_h = store(right);
  // promote median key to parent
  parent.keys.insert(parent.keys.begin() + child_idx, child.keys[median]);
  parent.children[child_idx] = left_h;
  parent.children.insert(parent.children.begin() + child_idx + 1, right_h);
  return parent;
}

Node BTree::fix_child(Node parent, size_t child_idx) {
  size_t t = order_;
  Node child = load(parent.children[child_idx]);
  // Try borrow from left sibling
  if (child_idx > 0) {
    Node left = load(parent.children[child_idx - 1]);
    if (left.size() >= t) {
      if (child.is_leaf) {
        // move parent key down to child front; move left's last key up to parent
        child.keys.insert(child.keys.begin(), parent.keys[child_idx - 1]);
        child.values.insert(child.values.begin(), left.values.back());
        child.large_value_flags.insert(child.large_value_flags.begin(), left.large_value_flags.back());
        parent.keys[child_idx - 1] = left.keys.back();
        left.keys.pop_back();
        left.values.pop_back();
        left.large_value_flags.pop_back();
      } else {
        // internal rotation: bring parent key down to child, move left's last child to child front
        child.keys.insert(child.keys.begin(), parent.keys[child_idx - 1]);
        child.children.insert(child.children.begin(), left.children.back());
        parent.keys[child_idx - 1] = left.keys.back();
        left.keys.pop_back();
        left.children.pop_back();
      }
      parent.children[child_idx - 1] = store(left);
      parent.children[child_idx]     = store(child);
      return parent;
    }
  }
  // Try borrow from right sibling
  if (child_idx + 1 < parent.children.size()) {
    Node right = load(parent.children[child_idx + 1]);
    if (right.size() >= t) {
      if (child.is_leaf) {
        child.keys.push_back(parent.keys[child_idx]);
        child.values.push_back(right.values.front());
        child.large_value_flags.push_back(right.large_value_flags.front());
        parent.keys[child_idx] = right.keys.front();
        right.keys.erase(right.keys.begin());
        right.values.erase(right.values.begin());
        right.large_value_flags.erase(right.large_value_flags.begin());
      } else {
        child.keys.push_back(parent.keys[child_idx]);
        child.children.push_back(right.children.front());
        parent.keys[child_idx] = right.keys.front();
        right.keys.erase(right.keys.begin());
        right.children.erase(right.children.begin());
      }
      parent.children[child_idx + 1] = store(right);
      parent.children[child_idx]     = store(child);
      return parent;
    }
  }
  // Merge with a sibling
  if (child_idx > 0) {
    size_t left_idx = child_idx - 1;
    Node left = load(parent.children[left_idx]);
    Node merged;
    merged.is_leaf = left.is_leaf;
    merged.keys = left.keys;
    merged.keys.push_back(parent.keys[left_idx]);
    merged.keys.insert(merged.keys.end(), child.keys.begin(), child.keys.end());
    if (merged.is_leaf) {
      merged.values = left.values;
      merged.values.insert(merged.values.end(), child.values.begin(), child.values.end());
      merged.large_value_flags = left.large_value_flags;
      merged.large_value_flags.insert(merged.large_value_flags.end(),
                                      child.large_value_flags.begin(), child.large_value_flags.end());
    } else {
      merged.children = left.children;
      merged.children.insert(merged.children.end(), child.children.begin(), child.children.end());
    }
    Hash merged_h = store(merged);
    parent.keys.erase(parent.keys.begin() + left_idx);
    parent.children[left_idx] = merged_h;
    parent.children.erase(parent.children.begin() + child_idx);
    return parent;
  } else {
    // merge with right sibling
    size_t right_idx = child_idx + 1;
    Node right = load(parent.children[right_idx]);
    Node merged;
    merged.is_leaf = child.is_leaf;
    merged.keys = child.keys;
    merged.keys.push_back(parent.keys[child_idx]);
    merged.keys.insert(merged.keys.end(), right.keys.begin(), right.keys.end());
    if (merged.is_leaf) {
      merged.values = child.values;
      merged.values.insert(merged.values.end(), right.values.begin(), right.values.end());
      merged.large_value_flags = child.large_value_flags;
      merged.large_value_flags.insert(merged.large_value_flags.end(),
                                      right.large_value_flags.begin(), right.large_value_flags.end());
    } else {
      merged.children = child.children;
      merged.children.insert(merged.children.end(), right.children.begin(), right.children.end());
    }
    Hash merged_h = store(merged);
    parent.keys.erase(parent.keys.begin() + child_idx);
    parent.children[child_idx] = merged_h;
    parent.children.erase(parent.children.begin() + right_idx);
    return parent;
  }
}

} // namespace gitdb
