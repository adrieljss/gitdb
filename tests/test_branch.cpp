#include <gtest/gtest.h>
#include "gitdb/branch.hpp"
#include "gitdb/storage/memory.hpp"
#include "gitdb/types.hpp"

using namespace gitdb;

static Bytes bytes_of(std::string_view s) {
  return Bytes(s.begin(), s.end());
}

TEST(Branch, CreateResolveDuplicate) {
  auto backend = std::make_shared<MemoryBackend>();
  BranchManager bm(backend);
  Hash h1 = sha256(bytes_of("c1"));
  auto ok = bm.create("dev", h1);
  ASSERT_TRUE(ok.has_value());
  auto res = bm.resolve("dev");
  ASSERT_TRUE(res.has_value());
  EXPECT_EQ(*res, h1);
  auto dup = bm.create("dev", h1);
  ASSERT_FALSE(dup.has_value());
  EXPECT_EQ(dup.error(), Error::AlreadyExists);
}

TEST(Branch, CheckoutHeadAndHeadCommit) {
  auto backend = std::make_shared<MemoryBackend>();
  BranchManager bm(backend);
  Hash h1 = sha256(bytes_of("c1"));
  auto fail = bm.checkout("feature");
  ASSERT_FALSE(fail.has_value());
  EXPECT_EQ(fail.error(), Error::BranchNotFound);
  ASSERT_TRUE(bm.create("feature", h1).has_value());
  ASSERT_TRUE(bm.checkout("feature").has_value());
  EXPECT_EQ(bm.head(), "feature");
  auto hc = bm.head_commit();
  ASSERT_TRUE(hc.has_value());
  EXPECT_EQ(*hc, h1);
}

TEST(Branch, AdvanceAndList) {
  auto backend = std::make_shared<MemoryBackend>();
  BranchManager bm(backend);
  Hash h1 = sha256(bytes_of("c1"));
  Hash h2 = sha256(bytes_of("c2"));
  bm.advance("dev", h1);
  bm.advance("feature", h2);
  auto names = bm.list();
  EXPECT_GE(names.size(), 2u);
  EXPECT_NE(std::find(names.begin(), names.end(), "dev"), names.end());
  EXPECT_NE(std::find(names.begin(), names.end(), "feature"), names.end());
  auto rd = bm.resolve("dev");
  auto rf = bm.resolve("feature");
  ASSERT_TRUE(rd.has_value());
  ASSERT_TRUE(rf.has_value());
  EXPECT_EQ(*rd, h1);
  EXPECT_EQ(*rf, h2);
}

TEST(Branch, Remove) {
  auto backend = std::make_shared<MemoryBackend>();
  BranchManager bm(backend);
  Hash h1 = sha256(bytes_of("c1"));
  ASSERT_TRUE(bm.create("dev", h1).has_value());
  ASSERT_TRUE(bm.create("feature", h1).has_value());
  ASSERT_TRUE(bm.checkout("feature").has_value());
  auto cannot = bm.remove("feature");
  ASSERT_FALSE(cannot.has_value());
  ASSERT_TRUE(bm.checkout("dev").has_value());
  auto ok = bm.remove("feature");
  ASSERT_TRUE(ok.has_value());
  EXPECT_FALSE(bm.resolve("feature").has_value());
}
