#pragma once

// ------------------------------------------------------------------
// Minimal SHA-256 implementation (header-only)
// ------------------------------------------------------------------
// Based on the public domain implementation by Brad Conte.
// Bundled to avoid requiring OpenSSL just for a hash function.
// ------------------------------------------------------------------

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace gitdb::detail {
/// Compute SHA-256 of arbitrary data.
std::array<uint8_t, 32> sha256(const uint8_t* data, size_t len);
} // namespace gitdb::detail
