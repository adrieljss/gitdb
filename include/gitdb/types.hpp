#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gitdb {

// ------------------------------------------------------------------
// Byte types
// ------------------------------------------------------------------

using Byte     = uint8_t;
using Bytes    = std::vector<Byte>;
using ByteView = std::span<const Byte>;

// ------------------------------------------------------------------
// Error type
// ------------------------------------------------------------------

enum class Error {
  NotFound,           // key or object does not exist
  AlreadyExists,      // branch or tag name already taken
  BranchNotFound,     // referenced branch does not exist
  DirtyWorkingTree,   // uncommitted changes prevent the operation
  MergeConflict,      // unresolved conflicts during merge
  InvalidRef,         // malformed ref string
  CorruptedObject,    // hash mismatch or deserialisation failure
  IOError,            // storage backend I/O failure
  Count               // sentinel
};

/// Human-readable description of an error.
std::string_view error_message(Error e);

// ------------------------------------------------------------------
// SHA-256 hash (32 bytes)
// ------------------------------------------------------------------

constexpr size_t kHashSize = 32;
using Hash = std::array<Byte, kHashSize>;

/// A sentinel hash of all zeros — used to represent "no parent" / "empty".
inline constexpr Hash kNullHash{};

/// Convert a hash to its hex string representation.
std::string to_hex(const Hash& h);

/// Parse a hex string into a hash.
std::expected<Hash, Error> from_hex(std::string_view hex);

/// Compute the SHA-256 hash of raw data.
Hash sha256(ByteView data);
Hash sha256(const Bytes& data);

// ------------------------------------------------------------------
// Timestamp
// ------------------------------------------------------------------

using Timestamp = std::chrono::system_clock::time_point;

/// Get the current wall-clock time.
Timestamp now();

/// ISO-8601 string → Timestamp.
std::expected<Timestamp, Error> parse_timestamp(std::string_view iso8601);

/// Timestamp → ISO-8601 string.
std::string format_timestamp(const Timestamp& ts);

// ------------------------------------------------------------------
// Diff entry
// ------------------------------------------------------------------

enum class DiffType : uint8_t {
  Put,    // key was inserted or updated
  Delete, // key was deleted
};

struct DiffEntry {
  std::string key;
  DiffType    type;
  Bytes       old_value; // empty on insert
  Bytes       new_value; // empty on delete
};

// ------------------------------------------------------------------
// Conflict
// ------------------------------------------------------------------

struct Conflict {
  std::string key;
  Bytes       base;   // value in the common ancestor (empty if key didn't exist)
  Bytes       ours;   // value in the current branch   (empty if deleted)
  Bytes       theirs; // value in the incoming branch   (empty if deleted)
};

/// A conflict resolver returns the merged value for a given conflict.
/// Returning std::nullopt aborts the merge.
using ConflictResolver =
  std::function<std::optional<Bytes>(const Conflict&)>;
} // namespace gitdb
