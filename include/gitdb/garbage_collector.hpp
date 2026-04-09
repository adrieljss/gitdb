#pragma once

#include "gitdb/types.hpp"
#include "gitdb/storage/backend.hpp"
#include <utility>

namespace gitdb {

std::pair<size_t, size_t> garbage_collect(StorageBackend& backend);

}
