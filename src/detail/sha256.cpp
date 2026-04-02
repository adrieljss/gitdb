#include "gitdb/detail/sha256.hpp"

namespace gitdb::detail {

struct SHA256Context {
  uint8_t  data[64]{};
  uint32_t datalen  = 0;
  uint64_t bitlen   = 0;
  uint32_t state[8] = {
    0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
  };
};

inline constexpr uint32_t k[64] = {
  0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
  0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
  0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
  0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
  0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
  0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
  0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
  0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
  0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
  0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
  0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
  0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
  0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
  0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
  0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
  0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

inline uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }
inline uint32_t ch(uint32_t x, uint32_t y, uint32_t z) { return (x & y) ^ (~x & z); }
inline uint32_t maj(uint32_t x, uint32_t y, uint32_t z) { return (x & y) ^ (x & z) ^ (y & z); }
inline uint32_t ep0(uint32_t x) { return rotr(x, 2) ^ rotr(x, 13) ^ rotr(x, 22); }
inline uint32_t ep1(uint32_t x) { return rotr(x, 6) ^ rotr(x, 11) ^ rotr(x, 25); }
inline uint32_t sig0(uint32_t x) { return rotr(x, 7) ^ rotr(x, 18) ^ (x >> 3); }
inline uint32_t sig1(uint32_t x) { return rotr(x, 17) ^ rotr(x, 19) ^ (x >> 10); }

inline void sha256_transform(SHA256Context& ctx);
inline void sha256_update(SHA256Context& ctx, const uint8_t* data, size_t len);
inline std::array<uint8_t, 32> sha256_final(SHA256Context& ctx);

inline void sha256_transform(SHA256Context& ctx) {
  uint32_t m[64];
  for (int i = 0; i < 16; ++i) {
    m[i] = (uint32_t(ctx.data[i * 4])     << 24) |
            (uint32_t(ctx.data[i * 4 + 1]) << 16) |
            (uint32_t(ctx.data[i * 4 + 2]) << 8)  |
            (uint32_t(ctx.data[i * 4 + 3]));
  }
  
  for (int i = 16; i < 64; ++i) m[i] = sig1(m[i - 2]) + m[i - 7] + sig0(m[i - 15]) + m[i - 16];

  uint32_t a = ctx.state[0], b = ctx.state[1], c = ctx.state[2], d = ctx.state[3];
  uint32_t e = ctx.state[4], f = ctx.state[5], g = ctx.state[6], h = ctx.state[7];

  for (int i = 0; i < 64; ++i) {
    uint32_t t1 = h + ep1(e) + ch(e, f, g) + k[i] + m[i];
    uint32_t t2 = ep0(a) + maj(a, b, c);
    h = g; g = f; f = e; e = d + t1;
    d = c; c = b; b = a; a = t1 + t2;
  }

  ctx.state[0] += a; ctx.state[1] += b; ctx.state[2] += c; ctx.state[3] += d;
  ctx.state[4] += e; ctx.state[5] += f; ctx.state[6] += g; ctx.state[7] += h;
}

inline void sha256_update(SHA256Context& ctx, const uint8_t* data, size_t len) {
  for (size_t i = 0; i < len; ++i) {
    ctx.data[ctx.datalen++] = data[i];
    if (ctx.datalen == 64) {
      sha256_transform(ctx);
      ctx.bitlen += 512;
      ctx.datalen = 0;
    }
  }
}

inline std::array<uint8_t, 32> sha256_final(SHA256Context& ctx) {
  uint32_t i = ctx.datalen;

  ctx.data[i++] = 0x80;
  if (i > 56) {
    while (i < 64) ctx.data[i++] = 0x00;
    sha256_transform(ctx);
    ctx.bitlen += ctx.datalen * 8;
    ctx.datalen = 0;
    i = 0;
  } else {
    ctx.bitlen += ctx.datalen * 8;
  }
  while (i < 56) ctx.data[i++] = 0x00;

  uint64_t bits = ctx.bitlen;
  ctx.data[63] = uint8_t(bits);
  ctx.data[62] = uint8_t(bits >> 8);
  ctx.data[61] = uint8_t(bits >> 16);
  ctx.data[60] = uint8_t(bits >> 24);
  ctx.data[59] = uint8_t(bits >> 32);
  ctx.data[58] = uint8_t(bits >> 40);
  ctx.data[57] = uint8_t(bits >> 48);
  ctx.data[56] = uint8_t(bits >> 56);
  sha256_transform(ctx);

  std::array<uint8_t, 32> hash;
  for (int j = 0; j < 8; ++j) {
    hash[j * 4 + 0] = uint8_t(ctx.state[j] >> 24);
    hash[j * 4 + 1] = uint8_t(ctx.state[j] >> 16);
    hash[j * 4 + 2] = uint8_t(ctx.state[j] >> 8);
    hash[j * 4 + 3] = uint8_t(ctx.state[j]);
  }
  return hash;
}

std::array<uint8_t, 32> sha256(const uint8_t* data, size_t len) {
  SHA256Context ctx;
  sha256_update(ctx, data, len);
  return sha256_final(ctx);
}

}
