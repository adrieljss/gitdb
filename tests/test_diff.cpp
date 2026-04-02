#include "gitdb/diff.hpp"
#include "gitdb/btree.hpp"
#include "gitdb/storage/memory.hpp"
#include "gitdb/node.hpp"
#include "gtest/gtest.h"

using namespace gitdb;

static Bytes bytes_of(std::string_view s) { return Bytes(s.begin(), s.end()); }
static std::string to_string(const Bytes& b) { return std::string(b.begin(), b.end()); }

TEST(Diff, EmptyRootsEqual) {
  auto backend = std::make_shared<MemoryBackend>();
  DiffEngine diff(backend);
  auto res = diff.diff(kNullHash, kNullHash);
  EXPECT_TRUE(res.empty());
}

TEST(Diff, PutOnlyFromEmpty) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree to(backend);
  to.put("a", ByteView(bytes_of("1")));
  to.put("b", ByteView(bytes_of("2")));
  DiffEngine d(backend);
  auto res = d.diff(kNullHash, to.root());
  ASSERT_EQ(res.size(), 2u);
  EXPECT_EQ(res[0].key, "a");
  EXPECT_EQ(res[0].type, DiffType::Put);
  EXPECT_TRUE(res[0].old_value.empty());
  EXPECT_EQ(to_string(res[0].new_value), "1");
  EXPECT_EQ(res[1].key, "b");
  EXPECT_EQ(res[1].type, DiffType::Put);
  EXPECT_TRUE(res[1].old_value.empty());
  EXPECT_EQ(to_string(res[1].new_value), "2");
}

TEST(Diff, DeleteOnlyToEmpty) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree from(backend);
  from.put("a", ByteView(bytes_of("1")));
  from.put("b", ByteView(bytes_of("2")));
  DiffEngine d(backend);
  auto res = d.diff(from.root(), kNullHash);
  ASSERT_EQ(res.size(), 2u);
  EXPECT_EQ(res[0].key, "a");
  EXPECT_EQ(res[0].type, DiffType::Delete);
  EXPECT_EQ(to_string(res[0].old_value), "1");
  EXPECT_TRUE(res[0].new_value.empty());
  EXPECT_EQ(res[1].key, "b");
  EXPECT_EQ(res[1].type, DiffType::Delete);
  EXPECT_EQ(to_string(res[1].old_value), "2");
  EXPECT_TRUE(res[1].new_value.empty());
}

TEST(Diff, UpdateValue) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree a(backend), b(backend);
  a.put("k", ByteView(bytes_of("v1")));
  b.put("k", ByteView(bytes_of("v2")));
  DiffEngine d(backend);
  auto res = d.diff(a.root(), b.root());
  ASSERT_EQ(res.size(), 1u);
  EXPECT_EQ(res[0].key, "k");
  EXPECT_EQ(res[0].type, DiffType::Put);
  EXPECT_EQ(to_string(res[0].old_value), "v1");
  EXPECT_EQ(to_string(res[0].new_value), "v2");
}

TEST(Diff, MixedAddDeleteModify) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree from(backend), to(backend);
  from.put("a", ByteView(bytes_of("1")));
  from.put("b", ByteView(bytes_of("2")));
  from.put("c", ByteView(bytes_of("3")));
  to.put("b", ByteView(bytes_of("2"))); // unchanged
  to.put("c", ByteView(bytes_of("4"))); // modified
  to.put("d", ByteView(bytes_of("5"))); // added
  DiffEngine d(backend);
  auto res = d.diff(from.root(), to.root());
  ASSERT_EQ(res.size(), 3u);
  EXPECT_EQ(res[0].key, "a");
  EXPECT_EQ(res[0].type, DiffType::Delete);
  EXPECT_EQ(to_string(res[0].old_value), "1");
  EXPECT_TRUE(res[0].new_value.empty());
  EXPECT_EQ(res[1].key, "c");
  EXPECT_EQ(res[1].type, DiffType::Put);
  EXPECT_EQ(to_string(res[1].old_value), "3");
  EXPECT_EQ(to_string(res[1].new_value), "4");
  EXPECT_EQ(res[2].key, "d");
  EXPECT_EQ(res[2].type, DiffType::Put);
  EXPECT_TRUE(res[2].old_value.empty());
  EXPECT_EQ(to_string(res[2].new_value), "5");
}

TEST(Diff, LargeValueBlobEqualityAndChange) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree a(backend), b(backend);
  Bytes bigA(kInlineValueThreshold + 50, Byte{0xAA});
  Bytes bigB = bigA;
  b.put("blob", ByteView(bigA));
  DiffEngine d(backend);
  // identical big value vs empty: should be Put
  auto res1 = d.diff(a.root(), b.root());
  ASSERT_EQ(res1.size(), 1u);
  EXPECT_EQ(res1[0].key, "blob");
  EXPECT_EQ(res1[0].type, DiffType::Put);
  EXPECT_TRUE(res1[0].old_value.empty());
  EXPECT_EQ(res1[0].new_value, bigA);
  // change big value: should be Put with both sides present
  for (size_t i = 0; i < bigB.size(); i += 10) bigB[i] ^= 0xFF;
  BTree c(backend);
  c.put("blob", ByteView(bigB));
  auto res2 = d.diff(b.root(), c.root());
  ASSERT_EQ(res2.size(), 1u);
  EXPECT_EQ(res2[0].key, "blob");
  EXPECT_EQ(res2[0].type, DiffType::Put);
  EXPECT_EQ(res2[0].old_value, bigA);
  EXPECT_EQ(res2[0].new_value, bigB);
}
