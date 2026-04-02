#include "gitdb/node.hpp"
#include "gtest/gtest.h"

using namespace gitdb;

TEST(Node, DefaultState) {
  Node n;
  EXPECT_TRUE(n.is_leaf);
  EXPECT_EQ(n.size(), 0u);
  EXPECT_TRUE(n.keys.empty());
  EXPECT_TRUE(n.values.empty());
  EXPECT_TRUE(n.large_value_flags.empty());
  EXPECT_TRUE(n.children.empty());
}

TEST(Node, SizeTracksKeys) {
  Node n;
  n.keys.push_back("a");
  n.keys.push_back("b");
  EXPECT_EQ(n.size(), 2u);
  n.keys.pop_back();
  EXPECT_EQ(n.size(), 1u);
}

TEST(Node, IsFullDependsOnOrder) {
  Node n;
  uint16_t order = 4;
  size_t max_keys = static_cast<size_t>(2 * order - 1);
  for (size_t i = 0; i < max_keys - 1; ++i) n.keys.push_back(std::to_string(i));
  EXPECT_FALSE(n.is_full(order));
  n.keys.push_back("x");
  EXPECT_TRUE(n.is_full(order));
}

TEST(Node, LeafVsInternalStructure) {
  Node n;
  EXPECT_TRUE(n.is_leaf);
  n.is_leaf = false;
  n.keys = {"a", "b"};
  n.children.resize(n.keys.size() + 1);
  EXPECT_EQ(n.children.size(), n.keys.size() + 1);
}
