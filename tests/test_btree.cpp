#include "gitdb/btree.hpp"
#include "gitdb/storage/memory.hpp"
#include "gtest/gtest.h"
#include <memory>
#include <string>
#include <vector>

using namespace gitdb;

static Bytes bytes_of(std::string_view s) {
  return Bytes(s.begin(), s.end());
}

TEST(BTree, BasicPutGetContains) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree tree(backend);

  auto r1 = tree.put("a", ByteView(bytes_of("one")));
  EXPECT_NE(r1, kNullHash);
  EXPECT_TRUE(tree.contains("a"));
  auto v1 = tree.get("a");
  ASSERT_TRUE(v1.has_value());
  EXPECT_EQ(std::string(v1->begin(), v1->end()), "one");

  tree.put("b", ByteView(bytes_of("two")));
  EXPECT_TRUE(tree.contains("b"));
  auto v2 = tree.get("b");
  ASSERT_TRUE(v2.has_value());
  EXPECT_EQ(std::string(v2->begin(), v2->end()), "two");
}

TEST(BTree, OverwriteValue) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree tree(backend);
  tree.put("k", ByteView(bytes_of("old")));
  tree.put("k", ByteView(bytes_of("new")));
  auto v = tree.get("k");
  ASSERT_TRUE(v.has_value());
  EXPECT_EQ(std::string(v->begin(), v->end()), "new");
}

TEST(BTree, DeleteKey) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree tree(backend);
  tree.put("x", ByteView(bytes_of("val")));
  EXPECT_TRUE(tree.contains("x"));
  auto r = tree.del("x");
  EXPECT_EQ(tree.contains("x"), false);
  EXPECT_EQ(r, tree.root());
}

TEST(BTree, ScanRange) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree tree(backend);
  for (auto s : {"a","b","c","d","e"}) {
    tree.put(s, ByteView(bytes_of(std::string("v-") + s)));
  }
  auto it = tree.scan("b", "d");
  std::vector<std::string> keys;
  while (it.valid()) {
    keys.push_back(it.key());
    it.next();
  }
  ASSERT_EQ(keys.size(), 2u);
  EXPECT_EQ(keys[0], "b");
  EXPECT_EQ(keys[1], "c");
}

TEST(BTree, SplitOnInsertWithSmallOrder) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree tree(backend, kNullHash, 2);
  for (auto s : {"a","b","c","d"}) tree.put(s, ByteView(bytes_of(std::string("v-") + s)));

  auto root_bytes = backend->get(tree.root());
  ASSERT_TRUE(root_bytes.has_value());
  Node root = Node::deserialise(*root_bytes);
  EXPECT_FALSE(root.is_leaf);
  EXPECT_EQ(root.keys.size(), 1u);
  EXPECT_EQ(root.children.size(), 2u);
}

TEST(BTree, LargeValueStoredAsBlob) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree tree(backend);
  Bytes big(kInlineValueThreshold + 100, Byte{0xAB});
  tree.put("blob", ByteView(big));

  auto leaf_bytes = backend->get(tree.root());
  ASSERT_TRUE(leaf_bytes.has_value());
  Node leaf = Node::deserialise(*leaf_bytes);
  ASSERT_TRUE(leaf.is_leaf);
  size_t pos = std::find(leaf.keys.begin(), leaf.keys.end(), "blob") - leaf.keys.begin();
  ASSERT_LT(pos, leaf.keys.size());
  EXPECT_TRUE(leaf.large_value_flags[pos]);
  ASSERT_EQ(leaf.values[pos].size(), kHashSize);
  Hash blob_hash{};
  std::copy(leaf.values[pos].begin(), leaf.values[pos].begin() + kHashSize, blob_hash.begin());
  auto stored = backend->get(blob_hash);
  ASSERT_TRUE(stored.has_value());
  EXPECT_EQ(*stored, big);
}

TEST(BTree, DeleteBorrowLeftSibling) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree tree(backend, kNullHash, 2);
  tree.put("a", ByteView(bytes_of("va")));
  tree.put("aa", ByteView(bytes_of("vaa")));
  tree.put("b", ByteView(bytes_of("vb")));
  tree.put("c", ByteView(bytes_of("vc")));
  tree.put("a0", ByteView(bytes_of("va0")));
  tree.del("b");
  EXPECT_FALSE(tree.contains("b"));
  tree.del("c");
  EXPECT_FALSE(tree.contains("c"));
  EXPECT_TRUE(tree.contains("a"));
  EXPECT_TRUE(tree.contains("aa"));
}

TEST(BTree, DeleteBorrowRightSibling) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree tree(backend, kNullHash, 2);
  tree.put("a", ByteView(bytes_of("va")));
  tree.put("b", ByteView(bytes_of("vb")));
  tree.put("c", ByteView(bytes_of("vc")));
  tree.put("d", ByteView(bytes_of("vd")));
  tree.del("a");
  EXPECT_FALSE(tree.contains("a"));
  EXPECT_TRUE(tree.contains("b"));
  EXPECT_TRUE(tree.contains("d"));
}

TEST(BTree, RootShrinksAfterDeletions) {
  auto backend = std::make_shared<MemoryBackend>();
  BTree tree(backend, kNullHash, 2);
  tree.put("a", ByteView(bytes_of("va")));
  tree.put("b", ByteView(bytes_of("vb")));
  tree.put("c", ByteView(bytes_of("vc")));
  tree.put("d", ByteView(bytes_of("vd")));
  tree.del("c");
  EXPECT_FALSE(tree.contains("c"));
  tree.del("a");
  auto root_bytes = backend->get(tree.root());
  ASSERT_TRUE(root_bytes.has_value());
  Node root = Node::deserialise(*root_bytes);
  ASSERT_TRUE(root.is_leaf);
  EXPECT_TRUE(tree.contains("b"));
  EXPECT_TRUE(tree.contains("d"));
}
