#include "gitdb/merge.hpp"
#include "gitdb/btree.hpp"
#include "gitdb/commit.hpp"
#include "gitdb/storage/memory.hpp"
#include "gitdb/types.hpp"
#include "gtest/gtest.h"

using namespace gitdb;

static Bytes bytes_of(std::string_view s) { return Bytes(s.begin(), s.end()); }
static std::string to_string(const Bytes& b) { return std::string(b.begin(), b.end()); }

static Hash store_commit(std::shared_ptr<StorageBackend> backend,
                         const Hash& root,
                         const std::vector<Hash>& parents,
                         std::string_view message,
                         std::string_view ts_iso) {
  Commit c;
  c.root = root;
  c.parents = parents;
  c.timestamp = *parse_timestamp(ts_iso);
  c.message = std::string(message);
  Bytes ser = c.serialise();
  return backend->put(ser);
}

TEST(MergeEngine, NonConflictingMerge) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree base(backend);
  Hash h_base = store_commit(backend, base.root(), {}, "base", "2025-01-01T00:00:00Z");

  BTree ours_tree(backend, base.root());
  ours_tree.put("a", ByteView(bytes_of("1")));
  Hash h_ours = store_commit(backend, ours_tree.root(), {h_base}, "ours", "2025-01-01T00:01:00Z");

  BTree theirs_tree(backend, base.root());
  theirs_tree.put("b", ByteView(bytes_of("2")));
  Hash h_theirs = store_commit(backend, theirs_tree.root(), {h_base}, "theirs", "2025-01-01T00:02:00Z");

  MergeEngine me(backend);
  auto mr = me.merge(h_ours, h_theirs, "merge");
  ASSERT_TRUE(mr.success);
  auto bytes = backend->get(mr.commit_hash);
  ASSERT_TRUE(bytes.has_value());
  Commit m = Commit::deserialise(*bytes);
  BTree merged(backend, m.root);
  auto va = merged.get("a"); ASSERT_TRUE(va); EXPECT_EQ(to_string(*va), "1");
  auto vb = merged.get("b"); ASSERT_TRUE(vb); EXPECT_EQ(to_string(*vb), "2");
}

TEST(MergeEngine, ConflictingNoResolver) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree base(backend);
  base.put("k", ByteView(bytes_of("base")));
  Hash h_base = store_commit(backend, base.root(), {}, "base", "2025-01-01T00:00:00Z");

  BTree ours_tree(backend, base.root());
  ours_tree.put("k", ByteView(bytes_of("O")));
  Hash h_ours = store_commit(backend, ours_tree.root(), {h_base}, "ours", "2025-01-01T00:01:00Z");

  BTree theirs_tree(backend, base.root());
  theirs_tree.put("k", ByteView(bytes_of("T")));
  Hash h_theirs = store_commit(backend, theirs_tree.root(), {h_base}, "theirs", "2025-01-01T00:02:00Z");

  MergeEngine me(backend);
  auto mr = me.merge(h_ours, h_theirs, "merge");
  ASSERT_FALSE(mr.success);
  ASSERT_EQ(mr.conflicts.size(), 1u);
  EXPECT_EQ(mr.conflicts[0].key, "k");
  EXPECT_EQ(to_string(mr.conflicts[0].base), "base");
  EXPECT_EQ(to_string(mr.conflicts[0].ours), "O");
  EXPECT_EQ(to_string(mr.conflicts[0].theirs), "T");
}

TEST(MergeEngine, ResolverChoosesOurs) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree base(backend);
  base.put("k", ByteView(bytes_of("base")));
  Hash h_base = store_commit(backend, base.root(), {}, "base", "2025-01-01T00:00:00Z");

  BTree ours_tree(backend, base.root());
  ours_tree.put("k", ByteView(bytes_of("O")));
  Hash h_ours = store_commit(backend, ours_tree.root(), {h_base}, "ours", "2025-01-01T00:01:00Z");

  BTree theirs_tree(backend, base.root());
  theirs_tree.put("k", ByteView(bytes_of("T")));
  Hash h_theirs = store_commit(backend, theirs_tree.root(), {h_base}, "theirs", "2025-01-01T00:02:00Z");

  MergeEngine me(backend);
  me.set_conflict_resolver([](const Conflict& c){ return std::optional<Bytes>(c.ours); });
  auto mr = me.merge(h_ours, h_theirs, "merge");
  ASSERT_TRUE(mr.success);
  auto bytes = backend->get(mr.commit_hash);
  ASSERT_TRUE(bytes.has_value());
  Commit m = Commit::deserialise(*bytes);
  BTree merged(backend, m.root);
  auto v = merged.get("k"); ASSERT_TRUE(v); EXPECT_EQ(to_string(*v), "O");
}

TEST(MergeEngine, ResolverDeletesKey) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree base(backend);
  base.put("k", ByteView(bytes_of("base")));
  Hash h_base = store_commit(backend, base.root(), {}, "base", "2025-01-01T00:00:00Z");

  BTree ours_tree(backend, base.root());
  ours_tree.put("k", ByteView(bytes_of("O")));
  Hash h_ours = store_commit(backend, ours_tree.root(), {h_base}, "ours", "2025-01-01T00:01:00Z");

  BTree theirs_tree(backend, base.root());
  theirs_tree.put("k", ByteView(bytes_of("T")));
  Hash h_theirs = store_commit(backend, theirs_tree.root(), {h_base}, "theirs", "2025-01-01T00:02:00Z");

  MergeEngine me(backend);
  me.set_conflict_resolver([](const Conflict&){ return std::optional<Bytes>(Bytes{}); });
  auto mr = me.merge(h_ours, h_theirs, "merge");
  ASSERT_TRUE(mr.success);
  auto bytes = backend->get(mr.commit_hash);
  ASSERT_TRUE(bytes.has_value());
  Commit m = Commit::deserialise(*bytes);
  BTree merged(backend, m.root);
  EXPECT_FALSE(merged.contains("k"));
}

TEST(MergeEngine, FindMergeBase) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree base(backend);
  Hash h_base = store_commit(backend, base.root(), {}, "root", "2025-01-01T00:00:00Z");
  BTree a(backend, base.root()); a.put("x", ByteView(bytes_of("1")));
  Hash h_a = store_commit(backend, a.root(), {h_base}, "a", "2025-01-01T00:01:00Z");
  BTree b(backend, base.root()); b.put("y", ByteView(bytes_of("2")));
  Hash h_b = store_commit(backend, b.root(), {h_base}, "b", "2025-01-01T00:02:00Z");
  MergeEngine me(backend);
  Hash mb = me.find_merge_base(h_a, h_b);
  EXPECT_EQ(mb, h_base);
}
