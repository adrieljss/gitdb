#include "gitdb/repository.hpp"
#include "gitdb/branch.hpp"
#include "gitdb/storage/memory.hpp"
#include "gtest/gtest.h"
#include <string>
#include <vector>

using namespace gitdb;

static std::string to_string(const Bytes& b) { return std::string(b.begin(), b.end()); }

TEST(GC, PreservesReachable) {
  auto backend = std::make_shared<MemoryBackend>();
  Repository repo(backend);
  repo.put("k1", "v1");
  auto c1 = repo.commit("c1"); ASSERT_TRUE(c1.has_value());
  repo.put("k2", "v2");
  auto c2 = repo.commit("c2"); ASSERT_TRUE(c2.has_value());
  auto before = backend->list_objects();
  auto res = repo.gc();
  auto after = backend->list_objects();
  EXPECT_EQ(res.first, 0u);
  EXPECT_EQ(before.size(), after.size());
  auto v = repo.get("k2"); ASSERT_TRUE(v); EXPECT_EQ(to_string(*v), "v2");
}

TEST(GC, RemovesDanglingBranchHistory) {
  auto backend = std::make_shared<MemoryBackend>();
  Repository repo(backend);
  repo.put("base", "x");
  auto c0 = repo.commit("base"); ASSERT_TRUE(c0.has_value());
  // create tmp branch at base and advance on it
  ASSERT_TRUE(repo.createBranch("tmp").has_value());
  ASSERT_TRUE(repo.checkout("tmp").has_value());
  repo.put("only_tmp", "y");
  auto ctmp = repo.commit("tmp1"); ASSERT_TRUE(ctmp.has_value());
  // switch back and remove tmp branch
  ASSERT_TRUE(repo.checkout("main").has_value());
  BranchManager bm(backend);
  auto ok = bm.remove("tmp"); ASSERT_TRUE(ok.has_value());
  auto before = backend->list_objects().size();
  auto res = repo.gc();
  auto after = backend->list_objects().size();
  EXPECT_GT(res.first, 0u);
  EXPECT_LT(after, before);
  auto v = repo.get("base"); ASSERT_TRUE(v); EXPECT_EQ(to_string(*v), "x");
}

TEST(GC, TagProtectsDangling) {
  auto backend = std::make_shared<MemoryBackend>();
  Repository repo(backend);
  repo.put("base", "x");
  auto c0 = repo.commit("base"); ASSERT_TRUE(c0.has_value());
  ASSERT_TRUE(repo.createBranch("tmp").has_value());
  ASSERT_TRUE(repo.checkout("tmp").has_value());
  repo.put("only_tmp", "y");
  auto ctmp = repo.commit("tmp1"); ASSERT_TRUE(ctmp.has_value());
  ASSERT_TRUE(repo.tag("keep_tmp", *ctmp).has_value());
  ASSERT_TRUE(repo.checkout("main").has_value());
  BranchManager bm(backend);
  ASSERT_TRUE(bm.remove("tmp").has_value());
  auto res = repo.gc();
  EXPECT_EQ(res.first, 0u);
  auto v = repo.at(*ctmp);
  ASSERT_TRUE(v.has_value());
  auto vv = v->get("only_tmp"); ASSERT_TRUE(vv); EXPECT_EQ(to_string(*vv), "y");
}

