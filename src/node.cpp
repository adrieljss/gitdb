#include "gitdb/node.hpp"
#include "gitdb/types.hpp"
#include "gitdb/detail/sha256.hpp"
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

Bytes Node::serialise() const {
  Bytes out;
  out.reserve(1 + 4 + keys.size() * 8); // rough
  out.push_back(is_leaf ? Byte(1) : Byte(0));
  write_u32(out, static_cast<uint32_t>(keys.size()));
  for (const auto& k : keys) {
    write_u32(out, static_cast<uint32_t>(k.size()));
    out.insert(out.end(), reinterpret_cast<const Byte*>(k.data()),
               reinterpret_cast<const Byte*>(k.data()) + k.size());
  }
  if (is_leaf) {
    for (const auto& v : values) {
      write_u32(out, static_cast<uint32_t>(v.size()));
      out.insert(out.end(), v.begin(), v.end());
    }
    for (bool f : large_value_flags) {
      out.push_back(f ? Byte(1) : Byte(0));
    }
  } else {
    // children count = keys.size() + 1
    for (const auto& h : children) {
      out.insert(out.end(), h.begin(), h.end());
    }
  }
  return out;
}

Node Node::deserialise(const Bytes& data) {
  Node n;
  size_t off = 0;
  if (data.empty()) return n;
  n.is_leaf = data[off++] != 0;
  uint32_t count = read_u32(data, off);
  n.keys.resize(count);
  for (uint32_t i = 0; i < count; ++i) {
    uint32_t len = read_u32(data, off);
    n.keys[i].assign(reinterpret_cast<const char*>(&data[off]), len);
    off += len;
  }
  if (n.is_leaf) {
    n.values.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
      uint32_t vlen = read_u32(data, off);
      n.values[i].assign(data.begin() + off, data.begin() + off + vlen);
      off += vlen;
    }
    n.large_value_flags.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
      n.large_value_flags[i] = data[off++] != 0;
    }
  } else {
    n.children.resize(static_cast<size_t>(count) + 1);
    for (size_t i = 0; i < n.children.size(); ++i) {
      std::memcpy(n.children[i].data(), &data[off], kHashSize);
      off += kHashSize;
    }
  }
  return n;
}

Hash Node::hash() const {
  Bytes bytes = serialise();
  auto h = detail::sha256(bytes.data(), bytes.size());
  Hash out{};
  std::copy(h.begin(), h.end(), out.begin());
  return out;
}

} // namespace gitdb

