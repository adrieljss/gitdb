#include "gitdb/storage/disk.hpp"
#include "gitdb/types.hpp"
#include <fstream>
#include <atomic>
#include <mutex>

namespace gitdb {

static std::string hex_str(const Hash& h) { return to_hex(h); }

static void write_atomic(const std::filesystem::path& final_path, const Bytes& data) {
  std::filesystem::path dir = final_path.parent_path();
  std::filesystem::create_directories(dir);
  auto tmp = final_path;
  tmp += ".tmp";
  static std::atomic<uint64_t> ctr{0};
  tmp += std::to_string(++ctr);
  {
    std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
    ofs.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    ofs.flush();
    ofs.close();
  }
  std::filesystem::rename(tmp, final_path);
}

DiskBackend::DiskBackend(const std::filesystem::path& root)
  : root_(root) {
  std::unique_lock lock(mu_);
  std::filesystem::create_directories(root_ / "objects");
  std::filesystem::create_directories(root_ / "refs" / "heads");
  std::filesystem::create_directories(root_ / "refs" / "tags");
  auto head = root_ / "HEAD";
  if (!std::filesystem::exists(head)) {
    Bytes b; std::string s = "main";
    b.assign(s.begin(), s.end());
    write_atomic(head, b);
  }
}

Hash DiskBackend::put(const Bytes& data) {
  std::unique_lock lock(mu_);
  Hash h = sha256(data);
  auto hex = hex_str(h);
  staging_[hex] = data;
  return h;
}

std::optional<Bytes> DiskBackend::get(const Hash& hash) const {
  std::shared_lock lock(mu_);
  auto hex = hex_str(hash);
  auto it = staging_.find(hex);
  if (it != staging_.end()) return it->second;
  auto path = object_path(hash);
  if (!std::filesystem::exists(path)) return std::nullopt;
  std::ifstream ifs(path, std::ios::binary);
  Bytes out;
  ifs.seekg(0, std::ios::end);
  std::streamsize size = ifs.tellg();
  ifs.seekg(0, std::ios::beg);
  out.resize(static_cast<size_t>(size));
  if (size > 0) {
    ifs.read(reinterpret_cast<char*>(out.data()), size);
  }
  return out;
}

bool DiskBackend::exists(const Hash& hash) const {
  std::shared_lock lock(mu_);
  auto hex = hex_str(hash);
  if (staging_.find(hex) != staging_.end()) return true;
  return std::filesystem::exists(object_path(hash));
}

bool DiskBackend::remove(const Hash& hash) {
  std::unique_lock lock(mu_);
  auto hex = hex_str(hash);
  bool removed = false;
  if (staging_.erase(hex) > 0) removed = true;
  auto path = object_path(hash);
  if (std::filesystem::exists(path) && std::filesystem::remove(path)) removed = true;
  return removed;
}

std::optional<Hash> DiskBackend::read_ref(const std::string& name) const {
  std::shared_lock lock(mu_);
  auto path = ref_path(name);
  if (!std::filesystem::exists(path)) return std::nullopt;
  std::ifstream ifs(path, std::ios::binary);
  std::string hex; std::getline(ifs, hex);
  auto parsed = from_hex(hex);
  if (!parsed.has_value()) return std::nullopt;
  return *parsed;
}

void DiskBackend::write_ref(const std::string& name, const Hash& hash) {
  std::unique_lock lock(mu_);
  auto path = ref_path(name);
  ensure_parent(path);
  auto hex = hex_str(hash);
  Bytes b(hex.begin(), hex.end());
  write_atomic(path, b);
}

bool DiskBackend::delete_ref(const std::string& name) {
  std::unique_lock lock(mu_);
  auto path = ref_path(name);
  if (!std::filesystem::exists(path)) return false;
  return std::filesystem::remove(path);
}

std::vector<std::string> DiskBackend::list_refs(const std::string& prefix) const {
  std::shared_lock lock(mu_);
  std::vector<std::string> out;
  auto refs_root = root_ / "refs";
  if (!std::filesystem::exists(refs_root)) return out;
  for (auto& entry : std::filesystem::recursive_directory_iterator(refs_root)) {
    if (!entry.is_regular_file()) continue;
    auto rel = std::filesystem::relative(entry.path(), refs_root).generic_string();
    if (prefix.empty()) {
      out.push_back(rel);
    } else {
      if (rel.size() >= prefix.size() && rel.compare(0, prefix.size(), prefix) == 0) {
        out.push_back(rel);
      }
    }
  }
  return out;
}

std::string DiskBackend::read_head() const {
  std::shared_lock lock(mu_);
  auto path = root_ / "HEAD";
  if (!std::filesystem::exists(path)) return "main";
  std::ifstream ifs(path, std::ios::binary);
  std::string name; std::getline(ifs, name);
  if (name.empty()) name = "main";
  return name;
}

void DiskBackend::write_head(const std::string& branch_name) {
  std::unique_lock lock(mu_);
  auto path = root_ / "HEAD";
  Bytes b(branch_name.begin(), branch_name.end());
  write_atomic(path, b);
}

std::filesystem::path DiskBackend::object_path(const Hash& hash) const {
  std::string hex = hex_str(hash);
  std::string pref = hex.substr(0, 2);
  return root_ / "objects" / pref / hex;
}

std::filesystem::path DiskBackend::ref_path(const std::string& name) const {
  return root_ / "refs" / name;
}

void DiskBackend::ensure_parent(const std::filesystem::path& p) {
  auto parent = p.parent_path();
  if (!parent.empty()) std::filesystem::create_directories(parent);
}

void DiskBackend::flush_staging_unlocked() {
  if (staging_.empty()) return;
  for (const auto& [hex, data] : staging_) {
    Hash h{};
    auto hv = from_hex(hex);
    if (!hv.has_value()) continue;
    h = *hv;
    auto path = object_path(h);
    if (std::filesystem::exists(path)) continue;
    ensure_parent(path);
    write_atomic(path, data);
  }
  staging_.clear();
}

void DiskBackend::flush_allowlist(const std::vector<Hash>& allow) {
  std::unique_lock lock(mu_);
  if (staging_.empty()) return;
  for (const auto& h : allow) {
    std::string hex = hex_str(h);
    auto it = staging_.find(hex);
    if (it == staging_.end()) continue;
    auto path = object_path(h);
    if (!std::filesystem::exists(path)) {
      ensure_parent(path);
      write_atomic(path, it->second);
    }
  }
  staging_.clear();
}

std::vector<Hash> DiskBackend::list_objects() const {
  std::shared_lock lock(mu_);
  std::vector<Hash> out;
  auto objroot = root_ / "objects";
  if (!std::filesystem::exists(objroot)) return out;
  for (auto it = std::filesystem::recursive_directory_iterator(objroot);
       it != std::filesystem::recursive_directory_iterator(); ++it) {
    if (!it->is_regular_file()) continue;
    auto name = it->path().filename().string();
    if (name.size() != 64) continue;
    auto hv = from_hex(name);
    if (!hv.has_value()) continue;
    out.push_back(*hv);
  }
  return out;
}

} // namespace gitdb
