#include "gitdb/diff.hpp"
#include "gitdb/btree.hpp"
#include "gitdb/iterator.hpp"
#include "gitdb/node.hpp"

namespace gitdb {

DiffEngine::DiffEngine(std::shared_ptr<StorageBackend> backend)
  : backend_(std::move(backend)) {}

std::vector<DiffEntry> DiffEngine::diff(const Hash& from, const Hash& to) const {
  if (from == to) return {};
  BTree a(backend_, from);
  BTree b(backend_, to);
  std::vector<DiffEntry> out;
  auto ia = a.scan("");
  auto ib = b.scan("");
  bool va = ia.valid();
  bool vb = ib.valid();
  while (va || vb) {
    if (va && (!vb || ia.key() < ib.key())) {
      DiffEntry e; e.key = ia.key(); e.type = DiffType::Delete;
      e.old_value = ia.value(); e.new_value = {};
      out.push_back(std::move(e));
      ia.next(); va = ia.valid();
    } else if (vb && (!va || ib.key() < ia.key())) {
      DiffEntry e; e.key = ib.key(); e.type = DiffType::Put;
      e.old_value = {}; e.new_value = ib.value();
      out.push_back(std::move(e));
      ib.next(); vb = ib.valid();
    } else {
      const auto& va_bytes = ia.value();
      const auto& vb_bytes = ib.value();
      if (va_bytes != vb_bytes) {
        DiffEntry e; e.key = ia.key(); e.type = DiffType::Put;
        e.old_value = va_bytes; e.new_value = vb_bytes;
        out.push_back(std::move(e));
      }
      ia.next(); ib.next(); va = ia.valid(); vb = ib.valid();
    }
  }
  return out;
}

void DiffEngine::diff_recursive(const Hash& from,
                                const Hash& to,
                                std::vector<DiffEntry>& out) const {
  auto sub = diff(from, to);
  out.insert(out.end(), sub.begin(), sub.end());
}

void DiffEngine::collect_all(const Hash& root,
                             DiffType type,
                             std::vector<DiffEntry>& out) const {
  BTree t(backend_, root);
  auto it = t.scan("");
  while (it.valid()) {
    DiffEntry e;
    e.key = it.key();
    e.type = type;
    if (type == DiffType::Put) {
      e.old_value = {};
      e.new_value = it.value();
    } else {
      e.old_value = it.value();
      e.new_value = {};
    }
    out.push_back(std::move(e));
    it.next();
  }
}

} // namespace gitdb
