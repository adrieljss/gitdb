#include "gitdb/iterator.hpp"
#include "gitdb/node.hpp"
#include "gitdb/storage/backend.hpp"
#include <algorithm>
#include <memory>
#include <vector>

namespace gitdb {

struct Iterator::Impl {
  std::shared_ptr<StorageBackend> backend;
  std::string begin;
  std::string end;
  Hash root;
  struct PathItem { Hash hash; Node node; size_t child_idx; };
  std::vector<PathItem> path;
  Node leaf;
  size_t leaf_pos = 0;
  bool has_leaf = false;
  Bytes cur_value;
};

static Node load_node(const std::shared_ptr<StorageBackend>& backend, const Hash& h) {
  if (h == kNullHash) return Node{};
  auto b = backend->get(h);
  if (!b) return Node{};
  return Node::deserialise(*b);
}

static size_t lower_bound_keys(const std::vector<std::string>& keys, std::string_view key) {
  return std::lower_bound(keys.begin(), keys.end(), key) - keys.begin();
}

static void materialize_value(const std::shared_ptr<StorageBackend>& backend,
                              const Node& leaf, size_t i, Bytes& out) {
  if (leaf.large_value_flags[i]) {
    Hash h{};
    std::copy(leaf.values[i].begin(), leaf.values[i].begin() + kHashSize, h.begin());
    auto blob = backend->get(h);
    if (blob) out = *blob;
    else out.clear();
  } else {
    out = leaf.values[i];
  }
}

Iterator::Iterator(std::shared_ptr<StorageBackend> backend,
                   Hash root,
                   std::string begin,
                   std::string end)
  : impl_(new Impl) {
  impl_->backend = std::move(backend);
  impl_->root = root;
  impl_->begin = std::move(begin);
  impl_->end = std::move(end);
  if (impl_->root == kNullHash) {
    impl_->has_leaf = false;
  } else {
    impl_->path.clear();
    Hash h = impl_->root;
    while (true) {
      Node n = load_node(impl_->backend, h);
      if (n.is_leaf) {
        impl_->leaf = n;
        impl_->leaf_pos = lower_bound_keys(impl_->leaf.keys, impl_->begin);
        impl_->has_leaf = impl_->leaf_pos < impl_->leaf.keys.size();
        break;
      }
      size_t pos = lower_bound_keys(n.keys, impl_->begin);
      size_t child_idx = (pos < n.keys.size() && n.keys[pos] == impl_->begin) ? pos + 1 : pos;
      impl_->path.push_back({h, n, child_idx});
      h = n.children[child_idx];
    }
    while (impl_->has_leaf) {
      if (impl_->leaf_pos >= impl_->leaf.keys.size()) {
        while (!impl_->path.empty()) {
          auto pi = impl_->path.back();
          impl_->path.pop_back();
          size_t next_idx = pi.child_idx + 1;
          if (next_idx < pi.node.children.size()) {
            Hash nh = pi.node.children[next_idx];
            impl_->path.push_back({pi.hash, pi.node, next_idx});
            while (true) {
              Node nn = load_node(impl_->backend, nh);
              if (nn.is_leaf) {
                impl_->leaf = nn;
                impl_->leaf_pos = 0;
                impl_->has_leaf = !impl_->leaf.keys.empty();
                break;
              }
              impl_->path.push_back({nh, nn, 0});
              nh = nn.children[0];
            }
            break;
          }
        }
        if (impl_->path.empty() && (impl_->leaf_pos >= impl_->leaf.keys.size())) {
          impl_->has_leaf = false;
        }
        continue;
      }
      if (!impl_->end.empty() && impl_->leaf.keys[impl_->leaf_pos] >= impl_->end) {
        impl_->has_leaf = false;
        break;
      }
      break;
    }
  }
}

Iterator::~Iterator() = default;

bool Iterator::valid() const {
  return impl_->has_leaf;
}

const std::string& Iterator::key() const {
  return impl_->leaf.keys[impl_->leaf_pos];
}

const Bytes& Iterator::value() const {
  materialize_value(impl_->backend, impl_->leaf, impl_->leaf_pos, impl_->cur_value);
  return impl_->cur_value;
}

void Iterator::next() {
  if (!impl_->has_leaf) return;
  ++impl_->leaf_pos;
  while (impl_->has_leaf) {
    if (impl_->leaf_pos >= impl_->leaf.keys.size()) {
      while (!impl_->path.empty()) {
        auto pi = impl_->path.back();
        impl_->path.pop_back();
        size_t next_idx = pi.child_idx + 1;
        if (next_idx < pi.node.children.size()) {
          Hash nh = pi.node.children[next_idx];
          impl_->path.push_back({pi.hash, pi.node, next_idx});
          while (true) {
            Node nn = load_node(impl_->backend, nh);
            if (nn.is_leaf) {
              impl_->leaf = nn;
              impl_->leaf_pos = 0;
              impl_->has_leaf = !impl_->leaf.keys.empty();
              break;
            }
            impl_->path.push_back({nh, nn, 0});
            nh = nn.children[0];
          }
          break;
        }
      }
      if (impl_->path.empty() && (impl_->leaf_pos >= impl_->leaf.keys.size())) {
        impl_->has_leaf = false;
      }
      continue;
    }
    if (!impl_->end.empty() && impl_->leaf.keys[impl_->leaf_pos] >= impl_->end) {
      impl_->has_leaf = false;
      break;
    }
    break;
  }
}

} // namespace gitdb
