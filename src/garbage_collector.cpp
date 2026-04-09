#include "gitdb/garbage_collector.hpp"
#include "gitdb/commit.hpp"
#include "gitdb/node.hpp"
#include <unordered_set>
#include <string>
#include <vector>
#include <algorithm>

namespace gitdb {

static void collect_btree(StorageBackend& backend, const Hash& root, std::unordered_set<std::string>& live) {
  if (root == kNullHash) return;
  std::vector<Hash> st;
  st.push_back(root);
  std::unordered_set<std::string> seen;
  while (!st.empty()) {
    Hash h = st.back();
    st.pop_back();
    std::string hex = to_hex(h);
    if (seen.find(hex) != seen.end()) continue;
    seen.insert(hex);
    live.insert(hex);
    auto b = backend.get(h);
    if (!b.has_value()) continue;
    Node n = Node::deserialise(*b);
    if (n.is_leaf) {
      for (size_t i = 0; i < n.values.size(); ++i) {
        if (i < n.large_value_flags.size() && n.large_value_flags[i]) {
          Hash bh{};
          if (n.values[i].size() >= kHashSize) {
            std::copy(n.values[i].begin(), n.values[i].begin() + kHashSize, bh.begin());
            live.insert(to_hex(bh));
          }
        }
      }
    } else {
      for (const auto& ch : n.children) st.push_back(ch);
    }
  }
}

std::pair<size_t, size_t> garbage_collect(StorageBackend& backend) {
  std::vector<Hash> roots;
  auto heads = backend.list_refs("heads/");
  for (const auto& r : heads) {
    auto h = backend.read_ref(r);
    if (h.has_value()) roots.push_back(*h);
  }
  auto tags = backend.list_refs("tags/");
  for (const auto& r : tags) {
    auto h = backend.read_ref(r);
    if (h.has_value()) roots.push_back(*h);
  }
  std::unordered_set<std::string> live;
  std::vector<Hash> stack;
  for (const auto& h : roots) stack.push_back(h);
  while (!stack.empty()) {
    Hash ch = stack.back();
    stack.pop_back();
    std::string hex = to_hex(ch);
    if (live.find(hex) != live.end()) continue;
    auto bytes = backend.get(ch);
    if (!bytes.has_value()) continue;
    live.insert(hex);
    Commit c = Commit::deserialise(*bytes);
    live.insert(to_hex(ch));
    if (c.root != kNullHash) collect_btree(backend, c.root, live);
    for (const auto& p : c.parents) stack.push_back(p);
  }
  auto all = backend.list_objects();
  size_t removed = 0;
  size_t total_bytes = 0;
  for (const auto& h : all) {
    std::string hex = to_hex(h);
    if (live.find(hex) != live.end()) continue;
    auto b = backend.get(h);
    if (b.has_value()) total_bytes += b->size();
    if (backend.remove(h)) ++removed;
  }
  return {removed, total_bytes};
}

}
