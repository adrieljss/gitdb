#include <gtest/gtest.h>
#include "gitdb/commit.hpp"
#include "gitdb/types.hpp"

using namespace gitdb;

static Bytes bytes_of(std::string_view s) {
  return Bytes(s.begin(), s.end());
}

TEST(Commit, RoundtripNoParents) {
  Commit c;
  c.root = sha256(bytes_of("root"));
  c.timestamp = *parse_timestamp("2024-01-01T00:00:00Z");
  c.message = "initial commit";
  Bytes ser = c.serialise();
  Commit d = Commit::deserialise(ser);
  EXPECT_EQ(d.root, c.root);
  EXPECT_EQ(d.parents.size(), 0u);
  EXPECT_EQ(format_timestamp(d.timestamp), "2024-01-01T00:00:00Z");
  EXPECT_EQ(d.message, "initial commit");
  EXPECT_EQ(c.hash(), d.hash());
  size_t expected_size = kHashSize + 4 + 0 * kHashSize + 20 + 4 + c.message.size();
  EXPECT_EQ(ser.size(), expected_size);
}

TEST(Commit, RoundtripWithParents) {
  Commit c;
  c.root = sha256(bytes_of("root2"));
  c.parents = { sha256(bytes_of("p1")), sha256(bytes_of("p2")) };
  c.timestamp = *parse_timestamp("2025-12-31T23:59:59Z");
  c.message = "merge";
  Bytes ser = c.serialise();
  Commit d = Commit::deserialise(ser);
  EXPECT_EQ(d.root, c.root);
  ASSERT_EQ(d.parents.size(), 2u);
  EXPECT_EQ(d.parents[0], c.parents[0]);
  EXPECT_EQ(d.parents[1], c.parents[1]);
  EXPECT_TRUE(d.is_merge());
  EXPECT_FALSE(d.is_root());
  EXPECT_EQ(format_timestamp(d.timestamp), "2025-12-31T23:59:59Z");
  EXPECT_EQ(d.message, "merge");
  EXPECT_EQ(c.hash(), d.hash());
}

TEST(Commit, HashDeterminism) {
  Commit a;
  a.root = sha256(bytes_of("r"));
  a.parents = { sha256(bytes_of("p")) };
  a.timestamp = *parse_timestamp("2023-06-01T12:00:00Z");
  a.message = "msg";
  Commit b = a;
  EXPECT_EQ(a.hash(), b.hash());
  b.message = "msg2";
  EXPECT_NE(a.hash(), b.hash());
  b = a;
  b.timestamp = *parse_timestamp("2023-06-01T12:00:01Z");
  EXPECT_NE(a.hash(), b.hash());
}

TEST(Commit, RootVsMergeFlags) {
  Commit r;
  r.root = kNullHash;
  r.timestamp = *parse_timestamp("2020-01-01T00:00:00Z");
  r.message = "root";
  EXPECT_TRUE(r.is_root());
  EXPECT_FALSE(r.is_merge());
  Commit m = r;
  m.parents = { sha256(bytes_of("p1")), sha256(bytes_of("p2")) };
  EXPECT_FALSE(m.is_root());
  EXPECT_TRUE(m.is_merge());
}
