#include "gitdb/types.hpp"
#include "gitdb/detail/sha256.hpp"
#include <ctime>
#include <iomanip>
#include <sstream>

namespace gitdb {
  constexpr std::array<std::string_view, static_cast<size_t>(Error::Count)> error_messages = {
    "key or object does not exist",
    "branch or tag name already taken",
    "referenced branch not found",
    "uncommitted changes prevent the operation",
    "unresolved conflicts during merge",
    "malformed ref string",
    "hash mismatch or deserialisation failure",
    "storage backend I/O failure"
  };

  std::string_view error_message(Error e) {
    return error_messages[static_cast<size_t>(e)];
  }

  std::string to_hex(const Hash& h) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    out.resize(kHashSize * 2);
    for (size_t i = 0; i < kHashSize; ++i) {
      Byte b = h[i];
      out[i * 2]     = kDigits[b >> 4];
      out[i * 2 + 1] = kDigits[b & 0x0F];
    }
    return out;
  }

  std::expected<Hash, Error> from_hex(std::string_view hex) {
    if (hex.size() != kHashSize * 2) {
      return std::unexpected(Error::CorruptedObject);
    }
    auto to_nibble = [](char c) -> int {
      if (c >= '0' && c <= '9') return c - '0';
      if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
      if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
      return -1;
    };

    Hash result{};
    for (size_t i = 0; i < kHashSize; ++i) {
      int hi = to_nibble(hex[i * 2]);
      int lo = to_nibble(hex[i * 2 + 1]);
      if (hi < 0 || lo < 0) {
        return std::unexpected(Error::CorruptedObject);
      }
      result[i] = static_cast<Byte>((hi << 4) | lo);
    }
    return result;
  }

  Timestamp now() {
    return std::chrono::system_clock::now();
  }

  std::string format_timestamp(const Timestamp& ts) {
    using namespace std::chrono;
    std::time_t tt = system_clock::to_time_t(ts);
    std::tm* gmt = std::gmtime(&tt);
    if (!gmt) return {};
    std::ostringstream oss;
    oss << std::put_time(gmt, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
  }

  std::expected<Timestamp, Error> parse_timestamp(std::string_view iso8601) {
    if (iso8601.size() != 20) {
      return std::unexpected(Error::CorruptedObject);
    }
    auto is_digit = [](char c) { return c >= '0' && c <= '9'; };
    auto check = [&](size_t pos, char ch) {
      return iso8601[pos] == ch;
    };
    for (size_t i : {0uz,1uz,2uz,3uz,5uz,6uz,8uz,9uz,11uz,12uz,14uz,15uz,17uz,18uz}) {
      if (!is_digit(iso8601[i])) return std::unexpected(Error::CorruptedObject);
    }
    if (!check(4, '-') || !check(7, '-') || !check(10, 'T') ||
        !check(13, ':') || !check(16, ':') || !check(19, 'Z')) {
      return std::unexpected(Error::CorruptedObject);
    }
    auto parse_int = [&](size_t pos, size_t len) -> int {
      int v = 0;
      for (size_t i = 0; i < len; ++i) {
        v = v * 10 + (iso8601[pos + i] - '0');
      }
      return v;
    };
    int y  = parse_int(0, 4);
    int mo = parse_int(5, 2);
    int d  = parse_int(8, 2);
    int hh = parse_int(11, 2);
    int mm = parse_int(14, 2);
    int ss = parse_int(17, 2);
    if (mo < 1 || mo > 12 || hh < 0 || hh > 23 ||
        mm < 0 || mm > 59 || ss < 0 || ss > 59) {
      return std::unexpected(Error::CorruptedObject);
    }
    using namespace std::chrono;
    year_month_day ymd{year{y}, month{static_cast<unsigned>(mo)}, day{static_cast<unsigned>(d)}};
    if (!ymd.ok()) {
      return std::unexpected(Error::CorruptedObject);
    }
    sys_days days{ymd};
    auto time = days + hours{hh} + minutes{mm} + seconds{ss};
    return system_clock::time_point(time.time_since_epoch());
  }

  /// Compute the SHA-256 hash of raw data.
  Hash sha256(ByteView data) {
    return detail::sha256(data.data(), data.size_bytes());
  }

  Hash sha256(const Bytes& data) {
    return detail::sha256(data.data(), data.size());
  }
}
