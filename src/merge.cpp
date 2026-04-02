#include "gitdb/merge.hpp"
#include "gitdb/diff.hpp"
#include "gitdb/btree.hpp"
#include "gitdb/commit.hpp"
#include "gitdb/types.hpp"
#include "gitdb/storage/backend.hpp"

namespace gitdb {

MergeEngine::MergeEngine(std::shared_ptr<StorageBackend> backend, uint16_t btree_order)
  : backend_(std::move(backend)), btree_order_(btree_order) {}

void MergeEngine::set_conflict_resolver(ConflictResolver resolver) {
  resolver_ = std::move(resolver);
}

Commit MergeEngine::load_commit(const Hash& hash) const {
  Commit c{};
  auto bytes = backend_->get(hash);
  if (bytes.has_value()) c = Commit::deserialise(*bytes);
  return c;
}

Hash MergeEngine::find_merge_base(const Hash& a, const Hash& b) const {
  std::vector<Hash> ancestors_a;
  Hash cur = a;
  while (true) {
    ancestors_a.push_back(cur);
    auto bytes = backend_->get(cur);
    if (!bytes.has_value()) break;
    Commit c = Commit::deserialise(*bytes);
    if (c.parents.empty()) break;
    cur = c.parents[0];
  }
  cur = b;
  while (true) {
    for (const auto& h : ancestors_a) {
      if (h == cur) return h;
    }
    auto bytes = backend_->get(cur);
    if (!bytes.has_value()) break;
    Commit c = Commit::deserialise(*bytes);
    if (c.parents.empty()) break;
    cur = c.parents[0];
  }
  return kNullHash;
}

MergeResult MergeEngine::merge(const Hash& ours,
                               const Hash& theirs,
                               const std::string& message) {
  Hash base = find_merge_base(ours, theirs);
  auto load_root = [&](const Hash& commit_hash)->Hash {
    if (commit_hash == kNullHash) return kNullHash;
    auto bytes = backend_->get(commit_hash);
    if (!bytes.has_value()) return kNullHash;
    Commit c = Commit::deserialise(*bytes);
    return c.root;
  };
  Hash base_root   = load_root(base);
  Hash ours_root   = load_root(ours);
  Hash theirs_root = load_root(theirs);
  DiffEngine de(backend_);
  auto d_ours   = de.diff(base_root, ours_root);
  auto d_theirs = de.diff(base_root, theirs_root);
  std::vector<Conflict> conflicts;
  BTree merged(backend_, ours_root, btree_order_);
  auto apply_put = [&](const std::string& key, const Bytes& val){ merged.put(key, ByteView(val)); };
  auto apply_del = [&](const std::string& key){ merged.del(key); };
  auto find_old = [&](const std::string& key)->Bytes {
    for (const auto& e : d_ours) if (e.key == key) return e.old_value;
    for (const auto& e : d_theirs) if (e.key == key) return e.old_value;
    return {};
  };
  for (const auto& e : d_theirs) {
    bool ours_changed = false;
    for (const auto& o : d_ours) if (o.key == e.key) { ours_changed = true; break; }
    if (!ours_changed) {
      if (e.type == DiffType::Put) apply_put(e.key, e.new_value);
      else apply_del(e.key);
    } else {
      Conflict cfl;
      cfl.key = e.key;
      cfl.base = find_old(e.key);
      cfl.ours = {};
      cfl.theirs = {};
      for (const auto& o : d_ours) if (o.key == e.key) { if (o.type == DiffType::Put) cfl.ours = o.new_value; else cfl.ours = {}; cfl.base = o.old_value; break; }
      if (e.type == DiffType::Put) cfl.theirs = e.new_value; else cfl.theirs = {};
      if (resolver_) {
        auto r = resolver_(cfl);
        if (r.has_value()) {
          if (r->empty()) apply_del(e.key);
          else apply_put(e.key, *r);
        } else {
          MergeResult mr; mr.success = false; mr.commit_hash = kNullHash; mr.conflicts = { cfl };
          return mr;
        }
      } else {
        conflicts.push_back(std::move(cfl));
      }
    }
  }
  if (!conflicts.empty()) {
    MergeResult mr; mr.success = false; mr.commit_hash = kNullHash; mr.conflicts = std::move(conflicts);
    return mr;
  }
  Commit c;
  c.root = merged.root();
  c.parents = { ours, theirs };
  c.timestamp = now();
  c.message = message;
  Bytes bytes = c.serialise();
  Hash h = backend_->put(bytes);
  MergeResult mr; mr.success = true; mr.commit_hash = h; mr.conflicts = {};
  return mr;
}

} // namespace gitdb
