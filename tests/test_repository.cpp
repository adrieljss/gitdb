#include "gitdb/repository.hpp"
#include "gitdb/storage/memory.hpp"
#include "gtest/gtest.h"
using namespace gitdb;
#include <filesystem>
#include <thread>
#include <atomic>
#include <chrono>

static std::string to_string(const Bytes& b) { return std::string(b.begin(), b.end()); }

TEST(Repository, BasicKVCommit) {
  auto backend = std::make_shared<MemoryBackend>();
  Repository repo(backend);
  repo.put("a", "1");
  repo.put("b", "2");
  EXPECT_TRUE(repo.is_dirty());
  auto h1 = repo.commit("c1");
  ASSERT_TRUE(h1.has_value());
  EXPECT_FALSE(repo.is_dirty());
  auto va = repo.get("a"); ASSERT_TRUE(va); EXPECT_EQ(to_string(*va), "1");
  auto vb = repo.get("b"); ASSERT_TRUE(vb); EXPECT_EQ(to_string(*vb), "2");

  repo.put("a", "x");
  auto h2 = repo.commit("c2");
  ASSERT_TRUE(h2.has_value());
  auto log = repo.log();
  ASSERT_GE(log.size(), 2u);
  EXPECT_EQ(log[0].message, "c2");
  EXPECT_EQ(log[1].message, "c1");
}

TEST(Repository, AtSnapshot) {
  auto backend = std::make_shared<MemoryBackend>();
  Repository repo(backend);
  repo.put("a", "v1");
  auto h1 = repo.commit("c1"); ASSERT_TRUE(h1.has_value());
  repo.put("a", "v2");
  auto h2 = repo.commit("c2"); ASSERT_TRUE(h2.has_value());
  auto snap = repo.at(*h1);
  ASSERT_TRUE(snap.has_value());
  auto v = snap->get("a"); ASSERT_TRUE(v); EXPECT_EQ(to_string(*v), "v1");
  auto vnow = repo.get("a"); ASSERT_TRUE(vnow); EXPECT_EQ(to_string(*vnow), "v2");
}

TEST(Repository, BranchCheckoutAndDirtyGuard) {
  auto backend = std::make_shared<MemoryBackend>();
  Repository repo(backend);
  repo.put("base", "x");
  auto h = repo.commit("base"); ASSERT_TRUE(h.has_value());
  auto created = repo.createBranch("feature");
  ASSERT_TRUE(created.has_value());
  repo.put("temp", "t"); // staged change
  auto co = repo.checkout("feature");
  ASSERT_FALSE(co.has_value());
  EXPECT_EQ(co.error(), Error::DirtyWorkingTree);
  auto h2 = repo.commit("make-dirty"); ASSERT_TRUE(h2.has_value());
  co = repo.checkout("feature");
  ASSERT_TRUE(co.has_value());
  auto v = repo.get("base"); ASSERT_TRUE(v); EXPECT_EQ(to_string(*v), "x");
}

TEST(Repository, MergeConflictAndResolver) {
  auto backend = std::make_shared<MemoryBackend>();
  Repository repo(backend);
  repo.put("key", "base");
  auto h0 = repo.commit("base"); ASSERT_TRUE(h0.has_value());
  ASSERT_TRUE(repo.createBranch("feature").has_value());
  ASSERT_TRUE(repo.checkout("feature").has_value());
  repo.put("key", "T"); auto hf = repo.commit("F"); ASSERT_TRUE(hf.has_value());
  ASSERT_TRUE(repo.checkout("main").has_value());
  repo.put("key", "O"); auto ho = repo.commit("O"); ASSERT_TRUE(ho.has_value());

  auto m1 = repo.merge("feature", "merge");
  ASSERT_TRUE(m1.has_value());
  EXPECT_FALSE(m1->success);
  ASSERT_EQ(m1->conflicts.size(), 1u);
  EXPECT_EQ(m1->conflicts[0].key, "key");

  repo.setConflictResolver([](const Conflict& c) { return std::optional<Bytes>(c.ours); });
  auto m2 = repo.merge("feature", "resolved");
  ASSERT_TRUE(m2.has_value());
  EXPECT_TRUE(m2->success);
  auto v = repo.get("key"); ASSERT_TRUE(v); EXPECT_EQ(to_string(*v), "O");
}

TEST(Repository, DiffByHashAndRef) {
  auto backend = std::make_shared<MemoryBackend>();
  Repository repo(backend);
  repo.put("a", "1"); auto h1 = repo.commit("c1"); ASSERT_TRUE(h1.has_value());
  repo.put("b", "2"); auto h2 = repo.commit("c2"); ASSERT_TRUE(h2.has_value());

  auto d1 = repo.diff(*h1, *h2);
  ASSERT_EQ(d1.size(), 1u);
  EXPECT_EQ(d1[0].key, "b");
  EXPECT_EQ(d1[0].type, DiffType::Put);
  EXPECT_EQ(to_string(d1[0].new_value), "2");
}

TEST(Repository, Tags) {
  auto backend = std::make_shared<MemoryBackend>();
  Repository repo(backend);
  repo.put("k", "v1"); auto h1 = repo.commit("v1"); ASSERT_TRUE(h1.has_value());
  ASSERT_TRUE(repo.tag("v1").has_value());
  repo.put("k", "v2"); auto h2 = repo.commit("v2"); ASSERT_TRUE(h2.has_value());
  ASSERT_TRUE(repo.tag("v2", *h2).has_value());
  auto r1 = repo.resolve_tag("v1"); ASSERT_TRUE(r1); EXPECT_EQ(*r1, *h1);
  auto r2 = repo.resolve_tag("v2"); ASSERT_TRUE(r2); EXPECT_EQ(*r2, *h2);
}

TEST(RepositoryDisk, PersistenceAcrossInstances) {
  auto ts = std::chrono::steady_clock::now().time_since_epoch().count();
  auto dir = std::filesystem::temp_directory_path() / ("gitdb_test_" + std::to_string(ts));
  std::filesystem::remove_all(dir);
  Repository repo(dir.string());
  repo.put("key", "value");
  auto h = repo.commit("persist"); ASSERT_TRUE(h.has_value());
  {
    Repository repo2(dir.string());
    auto v = repo2.get("key");
    ASSERT_TRUE(v);
    EXPECT_EQ(to_string(*v), "value");
    auto log = repo2.log(1);
    ASSERT_EQ(log.size(), 1u);
    EXPECT_EQ(log[0].message, "persist");
  }
  std::filesystem::remove_all(dir);
}

TEST(RepositoryLocking, MultiReaderSingleWriter) {
  auto backend = std::make_shared<MemoryBackend>();
  Repository repo(backend);
  repo.put("k", "0"); auto h0 = repo.commit("init"); ASSERT_TRUE(h0.has_value());
  std::atomic<bool> stop{false};
  std::atomic<int> reads{0};
  std::thread r1([&](){
    while (!stop.load()) { auto v = repo.get("k"); if (v) ++reads; }
  });
  std::thread r2([&](){
    while (!stop.load()) { auto v = repo.get("k"); if (v) ++reads; }
  });
  for (int i = 1; i <= 100; ++i) {
    repo.put("k", std::to_string(i));
    auto h = repo.commit("c"); ASSERT_TRUE(h.has_value());
  }
  stop.store(true);
  r1.join(); r2.join();
  auto v = repo.get("k"); ASSERT_TRUE(v); EXPECT_EQ(to_string(*v), "100");
  EXPECT_GT(reads.load(), 0);
}
