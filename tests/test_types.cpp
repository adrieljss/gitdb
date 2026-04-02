#include "gitdb/types.hpp"
#include "gtest/gtest.h"
#include <string>

using namespace gitdb;

TEST(Types, ErrorMessage) {
  EXPECT_EQ(std::string(error_message(Error::NotFound)), "key or object does not exist");
  EXPECT_EQ(std::string(error_message(Error::IOError)), "storage backend I/O failure");
}

TEST(Types, HexRoundtrip) {
  Hash h{};
  for (size_t i = 0; i < kHashSize; ++i) h[i] = static_cast<Byte>(i);
  auto hex = to_hex(h);
  auto parsed = from_hex(hex);
  ASSERT_TRUE(parsed.has_value());
  EXPECT_EQ(parsed.value(), h);
}

TEST(Types, NullHashHex) {
  auto hex = to_hex(kNullHash);
  EXPECT_EQ(hex.size(), kHashSize * 2);
  for (char c : hex) EXPECT_EQ(c, '0');
  auto parsed = from_hex(hex);
  ASSERT_TRUE(parsed.has_value());
  EXPECT_EQ(parsed.value(), kNullHash);
}

TEST(Types, FromHexInvalid) {
  auto bad_len = from_hex("abc");
  EXPECT_FALSE(bad_len.has_value());
  auto bad_char = from_hex(std::string(kHashSize * 2, 'g'));
  EXPECT_FALSE(bad_char.has_value());
}

TEST(Types, Sha256KnownVectors) {
  Bytes empty{};
  auto h_empty = sha256(empty);
  EXPECT_EQ(to_hex(h_empty),
            "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

  const char* s = "abc";
  Bytes abc(reinterpret_cast<const Byte*>(s),
            reinterpret_cast<const Byte*>(s) + 3);
  auto h_abc = sha256(abc);
  EXPECT_EQ(to_hex(h_abc),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

  ByteView view_abc(abc);
  auto h_abc_view = sha256(view_abc);
  EXPECT_EQ(h_abc_view, h_abc);
}

TEST(Types, TimestampFormatParse) {
  auto s = format_timestamp(now());
  auto p = parse_timestamp(s);
  ASSERT_TRUE(p.has_value());
  EXPECT_EQ(format_timestamp(p.value()), s);
}

TEST(Types, ParseTimestampInvalid) {
  auto bad_len = parse_timestamp("2024-01-01T00:00:00");
  EXPECT_FALSE(bad_len.has_value());
  auto bad_chars = parse_timestamp("2024-0x-01T00:00:00Z");
  EXPECT_FALSE(bad_chars.has_value());
  auto bad_date = parse_timestamp("2024-13-01T00:00:00Z");
  EXPECT_FALSE(bad_date.has_value());
  auto bad_time = parse_timestamp("2024-01-01T24:00:00Z");
  EXPECT_FALSE(bad_time.has_value());
}
