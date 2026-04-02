#include "gitdb/storage/disk.hpp"
#include "gitdb/types.hpp"
#include <fstream>
#include <random>
#include <mutex>

namespace gitdb {

static std::string hex_str(const Hash& h) { return to_hex(h); }

static void write_atomic(const std::filesystem::path& final_path, const Bytes& data) {
  std::filesystem::path dir = final_path.parent_path();
  std::filesystem::create_directories(dir);
  auto tmp = final_path;
  tmp += ".tmp";
  std::random_device rd;
  std::mt19937_64 gen(rd());
  tmp += std::to_string(gen());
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
  auto path = object_path(h);
  if (std::filesystem::exists(path)) return h;
  ensure_parent(path);
  write_atomic(path, data);
  return h;
}

std::optional<Bytes> DiskBackend::get(const Hash& hash) const {
  std::shared_lock lock(mu_);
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
  return std::filesystem::exists(object_path(hash));
}

bool DiskBackend::remove(const Hash& hash) {
  std::unique_lock lock(mu_);
  auto path = object_path(hash);
  return std::filesystem::remove(path);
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

} // namespace gitdb
