#include "gitdb/repository.hpp"
#include "gitdb/storage/disk.hpp"
#include "gitdb/diff.hpp"
#include "gitdb/merge.hpp"
#include <filesystem>
#include <utility>
#include <stdexcept>
#include <cctype>
#include <shared_mutex>
#include <mutex>
#include <unordered_set>
#include "gitdb/garbage_collector.hpp"

namespace gitdb {

struct Repository::Impl {
  std::shared_ptr<StorageBackend> backend;
  BranchManager                   branches;
  BTree                           tree;
  uint16_t                        order;
  ConflictResolver                resolver;
  std::shared_mutex               mtx;

  Impl(std::shared_ptr<StorageBackend> b, uint16_t ord)
    : backend(std::move(b)), branches(backend), tree(backend, kNullHash, ord), order(ord) {
    if (auto hc = branches.head_commit()) {
      auto bytes = backend->get(*hc);
      if (bytes.has_value()) {
        Commit c = Commit::deserialise(*bytes);
        tree = BTree(backend, c.root, order);
      }
    }
  }
};

Repository::Repository(std::string_view path, uint16_t btree_order)
  : impl_([&](){
      std::string s(path);
      std::filesystem::path p(s);
      auto name = p.filename().string();
      std::string lower; lower.reserve(name.size());
      for (char c : name) lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
      if (lower == "objects" || lower == "refs" || lower == "head") {
        throw std::invalid_argument("invalid repository name");
      }
      auto backend = std::make_shared<DiskBackend>(p);
      return std::make_unique<Impl>(std::move(backend), btree_order);
    }()) {}

Repository::Repository(std::shared_ptr<StorageBackend> backend, uint16_t btree_order)
  : impl_(std::make_unique<Impl>(std::move(backend), btree_order)) {}

Repository::~Repository() = default;

Repository::Repository(Repository&&) noexcept = default;
Repository& Repository::operator=(Repository&&) noexcept = default;

std::optional<Bytes> Repository::get(std::string_view key) const {
  std::shared_lock<std::shared_mutex> lk(impl_->mtx);
  return impl_->tree.get(key);
}

std::optional<Bytes> Repository::get(std::string_view key, const Timestamp& ts) const {
  auto hc = impl_->branches.head_commit();
  if (!hc.has_value()) return std::nullopt;
  Hash cur = *hc;
  while (true) {
    auto bytes = impl_->backend->get(cur);
    if (!bytes.has_value()) break;
    Commit c = Commit::deserialise(*bytes);
    if (c.timestamp <= ts) {
      BTree t(impl_->backend, c.root, impl_->order);
      return t.get(key);
    }
    if (c.parents.empty()) break;
    cur = c.parents[0];
  }
  return std::nullopt;
}

std::optional<Bytes> Repository::get_at(std::string_view key, const Hash& commit_hash) const {
  auto bytes = impl_->backend->get(commit_hash);
  if (!bytes.has_value()) return std::nullopt;
  Commit c = Commit::deserialise(*bytes);
  BTree t(impl_->backend, c.root, impl_->order);
  return t.get(key);
}

bool Repository::contains(std::string_view key) const {
  std::shared_lock<std::shared_mutex> lk(impl_->mtx);
  return impl_->tree.contains(key);
}

Iterator Repository::scan(std::string_view begin, std::string_view end) const {
  std::shared_lock<std::shared_mutex> lk(impl_->mtx);
  return impl_->tree.scan(begin, end);
}

std::vector<std::pair<std::string, Bytes>> Repository::match(const std::regex& re) const {
  std::shared_lock<std::shared_mutex> lk(impl_->mtx);
  return impl_->tree.match(re);
}

void Repository::put(std::string_view key, ByteView value) {
  std::unique_lock<std::shared_mutex> lk(impl_->mtx);
  impl_->tree.put(key, value);
}

void Repository::put(std::string_view key, std::string_view value) {
  Bytes b; b.assign(value.begin(), value.end());
  std::unique_lock<std::shared_mutex> lk(impl_->mtx);
  impl_->tree.put(key, ByteView(b));
}

void Repository::del(std::string_view key) {
  std::unique_lock<std::shared_mutex> lk(impl_->mtx);
  impl_->tree.del(key);
}

bool Repository::is_dirty() const {
  auto hc = impl_->branches.head_commit();
  if (!hc.has_value()) return impl_->tree.root() != kNullHash;
  auto bytes = impl_->backend->get(*hc);
  if (!bytes.has_value()) return true;
  Commit c = Commit::deserialise(*bytes);
  return impl_->tree.root() != c.root;
}

std::expected<Hash, Error> Repository::commit(std::string_view message) {
  std::unique_lock<std::shared_mutex> lk(impl_->mtx);
  Commit c;
  c.root = impl_->tree.root();
  if (auto hc = impl_->branches.head_commit()) c.parents = { *hc };
  c.timestamp = now();
  c.message = std::string(message);
  Bytes bytes = c.serialise();
  Hash h = impl_->backend->put(bytes);
  auto collect_reachable = [&](const Hash& root)->std::vector<Hash> {
    std::vector<Hash> out;
    if (root == kNullHash) return out;
    std::vector<Hash> stack;
    stack.push_back(root);
    std::unordered_set<std::string> seen;
    while (!stack.empty()) {
      Hash cur = stack.back();
      stack.pop_back();
      std::string hex = to_hex(cur);
      if (seen.find(hex) != seen.end()) continue;
      seen.insert(hex);
      out.push_back(cur);
      auto nb = impl_->backend->get(cur);
      if (!nb.has_value()) continue;
      Node n = Node::deserialise(*nb);
      if (n.is_leaf) {
        for (size_t i = 0; i < n.values.size(); ++i) {
          if (i < n.large_value_flags.size() && n.large_value_flags[i]) {
            Hash bh{};
            if (n.values[i].size() >= kHashSize) {
              std::copy(n.values[i].begin(), n.values[i].begin() + kHashSize, bh.begin());
              out.push_back(bh);
            }
          }
        }
      } else {
        for (const auto& ch : n.children) stack.push_back(ch);
      }
    }
    return out;
  };
  auto allow = collect_reachable(c.root);
  allow.push_back(h); // include commit object
  impl_->backend->flush_allowlist(allow);
  impl_->branches.advance(impl_->branches.head(), h);
  return h;
}

std::vector<Commit> Repository::log(size_t max_count) const {
  std::vector<Commit> out;
  auto hc = impl_->branches.head_commit();
  if (!hc.has_value()) return out;
  Hash cur = *hc;
  while (true) {
    auto bytes = impl_->backend->get(cur);
    if (!bytes.has_value()) break;
    Commit c = Commit::deserialise(*bytes);
    out.push_back(c);
    if (max_count > 0 && out.size() >= max_count) break;
    if (c.parents.empty()) break;
    cur = c.parents[0];
  }
  return out;
}

std::expected<Commit, Error> Repository::get_commit(const Hash& hash) const {
  auto bytes = impl_->backend->get(hash);
  if (!bytes.has_value()) return std::unexpected(Error::NotFound);
  Commit c = Commit::deserialise(*bytes);
  return c;
}

std::expected<Repository, Error> Repository::at(const Hash& commit_hash) const {
  auto bytes = impl_->backend->get(commit_hash);
  if (!bytes.has_value()) return std::unexpected(Error::NotFound);
  Commit c = Commit::deserialise(*bytes);
  Repository snap(impl_->backend, impl_->order);
  snap.impl_->tree = BTree(impl_->backend, c.root, impl_->order);
  return snap;
}

std::expected<void, Error> Repository::createBranch(std::string_view name) {
  auto hc = impl_->branches.head_commit();
  if (!hc.has_value()) return std::unexpected(Error::NotFound);
  auto res = impl_->branches.create(name, *hc);
  return res;
}

std::expected<void, Error> Repository::createBranch(std::string_view name, const Hash& commit_hash) {
  return impl_->branches.create(name, commit_hash);
}

std::expected<void, Error> Repository::checkout(std::string_view name) {
  if (is_dirty()) return std::unexpected(Error::DirtyWorkingTree);
  auto res = impl_->branches.checkout(name);
  if (!res.has_value()) return res;
  auto hc = impl_->branches.resolve(name);
  if (!hc.has_value()) return std::unexpected(Error::BranchNotFound);
  auto bytes = impl_->backend->get(*hc);
  if (!bytes.has_value()) return std::unexpected(Error::NotFound);
  Commit c = Commit::deserialise(*bytes);
  impl_->tree = BTree(impl_->backend, c.root, impl_->order);
  return {};
}

std::vector<std::string> Repository::branches() const {
  return impl_->branches.list();
}

std::string Repository::current_branch() const {
  return impl_->branches.head();
}

std::vector<DiffEntry> Repository::diff(const Hash& from, const Hash& to) const {
  auto load_root = [&](const Hash& commit_hash)->Hash {
    if (commit_hash == kNullHash) return kNullHash;
    auto bytes = impl_->backend->get(commit_hash);
    if (!bytes.has_value()) return kNullHash;
    Commit c = Commit::deserialise(*bytes);
    return c.root;
  };
  Hash from_root = load_root(from);
  Hash to_root   = load_root(to);
  DiffEngine engine(impl_->backend);
  return engine.diff(from_root, to_root);
}

static std::expected<Hash, Error> parse_ref(std::shared_ptr<StorageBackend> backend, BranchManager& branches, std::string_view ref) {
  std::string s(ref);
  auto tilde = s.find('~');
  std::string name = s;
  size_t back = 0;
  if (tilde != std::string::npos) {
    name = s.substr(0, tilde);
    auto num = s.substr(tilde + 1);
    try {
      back = static_cast<size_t>(std::stoul(num));
    } catch (...) {
      return std::unexpected(Error::InvalidRef);
    }
  }
  if (!name.empty()) {
    auto tag = backend->read_ref(std::string("tags/") + name);
    if (tag.has_value()) {
      Hash h = *tag;
      for (size_t i = 0; i < back; ++i) {
        auto bytes = backend->get(h);
        if (!bytes.has_value()) return std::unexpected(Error::NotFound);
        Commit c = Commit::deserialise(*bytes);
        if (c.parents.empty()) return std::unexpected(Error::NotFound);
        h = c.parents[0];
      }
      return h;
    }
  }
  auto br = branches.resolve(name);
  if (!br.has_value()) return std::unexpected(Error::InvalidRef);
  Hash h = *br;
  for (size_t i = 0; i < back; ++i) {
    auto bytes = backend->get(h);
    if (!bytes.has_value()) return std::unexpected(Error::NotFound);
    Commit c = Commit::deserialise(*bytes);
    if (c.parents.empty()) return std::unexpected(Error::NotFound);
    h = c.parents[0];
  }
  return h;
}

std::expected<std::vector<DiffEntry>, Error>
Repository::diff(std::string_view from_ref, std::string_view to_ref) const {
  auto from = parse_ref(impl_->backend, impl_->branches, from_ref);
  if (!from.has_value()) return std::unexpected(from.error());
  auto to = parse_ref(impl_->backend, impl_->branches, to_ref);
  if (!to.has_value()) return std::unexpected(to.error());
  return diff(*from, *to);
}

std::expected<MergeResult, Error>
Repository::merge(std::string_view branch_name, std::string_view message) {
  auto ours = impl_->branches.head_commit();
  if (!ours.has_value()) return std::unexpected(Error::NotFound);
  auto theirs = impl_->branches.resolve(branch_name);
  if (!theirs.has_value()) return std::unexpected(Error::BranchNotFound);
  MergeEngine engine(impl_->backend, impl_->order);
  if (impl_->resolver) engine.set_conflict_resolver(impl_->resolver);
  auto result = engine.merge(*ours, *theirs, std::string(message));
  if (!result.success) return result;
  auto bytes = impl_->backend->get(result.commit_hash);
  if (!bytes.has_value()) return std::unexpected(Error::NotFound);
  Commit c = Commit::deserialise(*bytes);
  impl_->tree = BTree(impl_->backend, c.root, impl_->order);
  impl_->branches.advance(impl_->branches.head(), result.commit_hash);
  return result;
}

void Repository::setConflictResolver(ConflictResolver resolver) {
  impl_->resolver = std::move(resolver);
}


std::expected<void, Error> Repository::tag(std::string_view name, const Hash& commit_hash) {
  std::string ref = std::string("tags/") + std::string(name);
  if (impl_->backend->read_ref(ref).has_value()) return std::unexpected(Error::AlreadyExists);
  impl_->backend->write_ref(ref, commit_hash);
  return {};
}

std::expected<void, Error> Repository::tag(std::string_view name) {
  auto hc = impl_->branches.head_commit();
  if (!hc.has_value()) return std::unexpected(Error::NotFound);
  return tag(name, *hc);
}

std::optional<Hash> Repository::resolve_tag(std::string_view name) const {
  return impl_->backend->read_ref(std::string("tags/") + std::string(name));
}

std::pair<size_t, size_t> Repository::gc() {
  std::unique_lock<std::shared_mutex> lk(impl_->mtx);
  return garbage_collect(*impl_->backend);
}

} // namespace gitdb
