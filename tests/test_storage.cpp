#include "gitdb/storage/memory.hpp"
#include "gitdb/storage/disk.hpp"
#include "gitdb/types.hpp"
#include "gtest/gtest.h"
#include <filesystem>
#include <string>
using namespace gitdb;

static Bytes to_bytes(const std::string& s) { return Bytes(s.begin(), s.end()); }
static std::string to_string(const Bytes& b) { return std::string(b.begin(), b.end()); }

TEST(StorageMemory, ObjectsPutGetExistsRemove) {
  MemoryBackend m;
  Bytes data = to_bytes("hello");
  Hash h1 = m.put(data);
  EXPECT_TRUE(m.exists(h1));
  auto g = m.get(h1);
  ASSERT_TRUE(g.has_value());
  EXPECT_EQ(to_string(*g), "hello");
  Hash h2 = m.put(data);
  EXPECT_EQ(h1, h2);
  EXPECT_TRUE(m.remove(h1));
  EXPECT_FALSE(m.exists(h1));
  EXPECT_FALSE(m.get(h1).has_value());
}

TEST(StorageMemory, RefsAndHead) {
  MemoryBackend m;
  EXPECT_EQ(m.read_head(), "main");
  m.write_head("dev");
  EXPECT_EQ(m.read_head(), "dev");
  Bytes data = to_bytes("x");
  Hash h = m.put(data);
  m.write_ref("heads/dev", h);
  auto r = m.read_ref("heads/dev");
  ASSERT_TRUE(r.has_value());
  EXPECT_EQ(*r, h);
  auto lst = m.list_refs("heads/");
  ASSERT_EQ(lst.size(), 1u);
  EXPECT_EQ(lst[0], "heads/dev");
  EXPECT_TRUE(m.delete_ref("heads/dev"));
  EXPECT_FALSE(m.read_ref("heads/dev").has_value());
}

TEST(StorageDisk, ObjectsPutGetExistsRemove) {
  auto dir = std::filesystem::temp_directory_path() / ("gitdb_storage_" + std::to_string(std::rand()));
  std::filesystem::remove_all(dir);
  {
    DiskBackend d(dir);
    Bytes data = to_bytes("hello");
    Hash h = d.put(data);
    EXPECT_TRUE(d.exists(h));
    auto g = d.get(h);
    ASSERT_TRUE(g.has_value());
    EXPECT_EQ(to_string(*g), "hello");
    EXPECT_TRUE(d.remove(h));
    EXPECT_FALSE(d.exists(h));
  }
  std::filesystem::remove_all(dir);
}

TEST(StorageDisk, RefsAndHead) {
  auto dir = std::filesystem::temp_directory_path() / ("gitdb_storage_" + std::to_string(std::rand()));
  std::filesystem::remove_all(dir);
  {
    DiskBackend d(dir);
    EXPECT_EQ(d.read_head(), "main");
    d.write_head("main");
    EXPECT_EQ(d.read_head(), "main");
    Bytes data = to_bytes("x");
    Hash h = d.put(data);
    d.write_ref("heads/main", h);
    auto r = d.read_ref("heads/main");
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(*r, h);
    auto lst_all = d.list_refs();
    ASSERT_EQ(lst_all.size(), 1u);
    EXPECT_EQ(lst_all[0], "heads/main");
    auto lst_heads = d.list_refs("heads/");
    ASSERT_EQ(lst_heads.size(), 1u);
    EXPECT_EQ(lst_heads[0], "heads/main");
    EXPECT_TRUE(d.delete_ref("heads/main"));
    EXPECT_FALSE(d.read_ref("heads/main").has_value());
  }
  std::filesystem::remove_all(dir);
}
