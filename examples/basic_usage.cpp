#include "gitdb/gitdb.hpp"
#include <iostream>
#include <memory>
#include <string>
#include <vector>
using namespace gitdb;

static std::string to_string(const Bytes& b) { return std::string(b.begin(), b.end()); }

int main() {
  auto backend = std::make_shared<MemoryBackend>();
  Repository repo(backend);
  repo.put("key", "v1");
  auto h0 = repo.commit("init"); if (!h0.has_value()) return 1;
  auto v0 = repo.get("key"); if (!v0) return 1; std::cout << to_string(*v0) << "\n";
  auto c0 = repo.log(1); if (c0.empty()) return 1;

  auto b = repo.createBranch("feature"); if (!b.has_value()) return 1;
  auto co = repo.checkout("feature"); if (!co.has_value()) return 1;
  repo.put("key", "vf"); auto hf = repo.commit("F"); if (!hf.has_value()) return 1;
  auto t1 = repo.tag("F"); if (!t1.has_value()) return 1;

  co = repo.checkout("main"); if (!co.has_value()) return 1;
  repo.put("key", "vm"); auto hm = repo.commit("M"); if (!hm.has_value()) return 1;
  auto t2 = repo.tag("M"); if (!t2.has_value()) return 1;

  auto d = repo.diff("F", "main"); if (!d.has_value()) return 1; std::cout << d->size() << "\n";

  repo.setConflictResolver([](const Conflict& c){ return std::optional<Bytes>(c.ours); });
  auto m = repo.merge("feature", "merge"); if (!m.has_value()) return 1;
  auto v1 = repo.get("key"); if (!v1) return 1; std::cout << to_string(*v1) << "\n";

  auto rF = repo.resolve_tag("F"); if (!rF) return 1;
  auto snap = repo.at(*rF); if (!snap.has_value()) return 1;
  auto vF = snap->get("key"); if (!vF) return 1; std::cout << to_string(*vF) << "\n";

  auto lg = repo.log(); std::cout << lg.size() << "\n";
  return 0;
}
