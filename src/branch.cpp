#include "gitdb/branch.hpp"
#include "gitdb/storage/backend.hpp"

namespace gitdb {

BranchManager::BranchManager(std::shared_ptr<StorageBackend> backend)
  : backend_(std::move(backend)) {}

std::expected<void, Error> BranchManager::create(std::string_view name,
                                                 const Hash& commit_hash) {
  std::string ref = ref_name(name);
  if (backend_->read_ref(ref).has_value()) {
    return std::unexpected(Error::AlreadyExists);
  }
  backend_->write_ref(ref, commit_hash);
  return {};
}

std::expected<void, Error> BranchManager::remove(std::string_view name) {
  std::string n{name};
  if (head() == n) {
    return std::unexpected(Error::AlreadyExists);
  }
  std::string ref = ref_name(n);
  if (!backend_->read_ref(ref).has_value()) {
    return std::unexpected(Error::BranchNotFound);
  }
  backend_->delete_ref(ref);
  return {};
}

std::expected<void, Error> BranchManager::checkout(std::string_view name) {
  std::string ref = ref_name(name);
  if (!backend_->read_ref(ref).has_value()) {
    return std::unexpected(Error::BranchNotFound);
  }
  backend_->write_head(std::string{name});
  return {};
}

std::optional<Hash> BranchManager::resolve(std::string_view name) const {
  return backend_->read_ref(ref_name(name));
}

void BranchManager::advance(std::string_view name, const Hash& commit_hash) {
  backend_->write_ref(ref_name(name), commit_hash);
}

std::vector<std::string> BranchManager::list() const {
  const std::string prefix = "heads/";
  auto refs = backend_->list_refs(prefix);
  std::vector<std::string> names;
  names.reserve(refs.size());
  for (const auto& r : refs) {
    names.push_back(r.substr(prefix.size()));
  }
  return names;
}

std::string BranchManager::head() const {
  return backend_->read_head();
}

std::optional<Hash> BranchManager::head_commit() const {
  auto h = head();
  if (h.empty()) return std::nullopt;
  return resolve(h);
}

std::string BranchManager::ref_name(std::string_view branch) {
  std::string r = "heads/";
  r.append(branch);
  return r;
}

} // namespace gitdb
