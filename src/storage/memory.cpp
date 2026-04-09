#include "gitdb/storage/memory.hpp"
#include "gitdb/detail/sha256.hpp"
#include <algorithm>

namespace gitdb {

Hash MemoryBackend::put(const Bytes& data) {
  Hash h = detail::sha256(data.data(), data.size());
  if (!exists(h)) {
    objects_.emplace(h, data);
  }
  return h;
}

std::optional<Bytes> MemoryBackend::get(const Hash& hash) const {
  auto it = objects_.find(hash);
  if (it == objects_.end()) return std::nullopt;
  return it->second;
}

bool MemoryBackend::exists(const Hash& hash) const {
  return objects_.find(hash) != objects_.end();
}

bool MemoryBackend::remove(const Hash& hash) {
  return objects_.erase(hash) > 0;
}

std::optional<Hash> MemoryBackend::read_ref(const std::string& name) const {
  auto it = refs_.find(name);
  if (it == refs_.end()) return std::nullopt;
  return it->second;
}

void MemoryBackend::write_ref(const std::string& name, const Hash& hash) {
  refs_[name] = hash;
}

bool MemoryBackend::delete_ref(const std::string& name) {
  return refs_.erase(name) > 0;
}

std::vector<std::string> MemoryBackend::list_refs(const std::string& prefix) const {
  std::vector<std::string> out;
  if (prefix.empty()) {
    out.reserve(refs_.size());
    for (const auto& [name, _] : refs_) out.push_back(name);
  } else {
    for (const auto& [name, _] : refs_) {
      if (name.size() >= prefix.size() && name.compare(0, prefix.size(), prefix) == 0) {
        out.push_back(name);
      }
    }
  }
  return out;
}

std::string MemoryBackend::read_head() const {
  return head_;
}

void MemoryBackend::write_head(const std::string& branch_name) {
  head_ = branch_name;
}

std::vector<Hash> MemoryBackend::list_objects() const {
  std::vector<Hash> out;
  out.reserve(objects_.size());
  for (const auto& kv : objects_) out.push_back(kv.first);
  return out;
}

} // namespace gitdb
