#include "gitdb/commit.hpp"
#include "gitdb/types.hpp"
#include <cstring>

namespace gitdb {

static void write_u32(Bytes& out, uint32_t v) {
  out.push_back(Byte((v >> 24) & 0xFF));
  out.push_back(Byte((v >> 16) & 0xFF));
  out.push_back(Byte((v >> 8) & 0xFF));
  out.push_back(Byte(v & 0xFF));
}

static uint32_t read_u32(const Bytes& in, size_t& off) {
  uint32_t v = (uint32_t(in[off]) << 24) |
               (uint32_t(in[off + 1]) << 16) |
               (uint32_t(in[off + 2]) << 8) |
               (uint32_t(in[off + 3]));
  off += 4;
  return v;
}

Bytes Commit::serialise() const {
  Bytes out;
  out.reserve(kHashSize + 4 + parents.size() * kHashSize + 20 + 4 + message.size());
  out.insert(out.end(), root.begin(), root.end());
  write_u32(out, static_cast<uint32_t>(parents.size()));
  for (const auto& p : parents) {
    out.insert(out.end(), p.begin(), p.end());
  }
  std::string ts = format_timestamp(timestamp);
  out.insert(out.end(), reinterpret_cast<const Byte*>(ts.data()),
             reinterpret_cast<const Byte*>(ts.data()) + ts.size());
  write_u32(out, static_cast<uint32_t>(message.size()));
  out.insert(out.end(), reinterpret_cast<const Byte*>(message.data()),
             reinterpret_cast<const Byte*>(message.data()) + message.size());
  return out;
}

Commit Commit::deserialise(const Bytes& data) {
  Commit c{};
  size_t off = 0;
  if (data.size() < kHashSize + 4 + 20 + 4) return c;
  std::memcpy(c.root.data(), data.data() + off, kHashSize);
  off += kHashSize;
  uint32_t parent_count = read_u32(data, off);
  c.parents.resize(parent_count);
  for (uint32_t i = 0; i < parent_count; ++i) {
    std::memcpy(c.parents[i].data(), data.data() + off, kHashSize);
    off += kHashSize;
  }
  if (off + 20 <= data.size()) {
    std::string iso(reinterpret_cast<const char*>(data.data() + off), 20);
    off += 20;
    auto parsed = parse_timestamp(iso);
    if (parsed.has_value()) {
      c.timestamp = *parsed;
    } else {
      c.timestamp = Timestamp{};
    }
  }
  if (off + 4 <= data.size()) {
    uint32_t mlen = read_u32(data, off);
    if (off + mlen <= data.size()) {
      c.message.assign(reinterpret_cast<const char*>(data.data() + off), mlen);
      off += mlen;
    }
  }
  return c;
}

Hash Commit::hash() const {
  Bytes bytes = serialise();
  return sha256(bytes);
}

} // namespace gitdb
