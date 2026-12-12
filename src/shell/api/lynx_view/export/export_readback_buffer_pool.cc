// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_readback_buffer_pool.h"

#include <limits>
#include <utility>

namespace lynxtron {

ExportReadbackBuffer ExportReadbackBufferPool::Acquire(int width, int height) {
  constexpr int kBytesPerPixel = 4;
  if (width <= 0 || height <= 0 ||
      width > std::numeric_limits<int>::max() / kBytesPerPixel) {
    return {};
  }
  const size_t stride = static_cast<size_t>(width) * kBytesPerPixel;
  if (static_cast<size_t>(height) >
      static_cast<size_t>(std::numeric_limits<ptrdiff_t>::max()) / stride) {
    return {};
  }

  uint64_t generation;
  std::unique_ptr<Storage> storage;
  {
    base::AutoLock lock(lock_);
    if (width_ != width || height_ != height) {
      width_ = width;
      height_ = height;
      ++generation_;
      idle_ = {};
      idle_count_ = 0;
    }
    generation = generation_;
    if (idle_count_ != 0) {
      storage = std::move(idle_[--idle_count_]);
    }
  }
  if (!storage) {
    // A successful glReadPixels call overwrites the entire buffer.
    storage = std::make_unique<Storage>(Storage::Uninit(stride * height));
  }

  return ExportReadbackBuffer(
      storage.release(), [pool = weak_from_this(), generation](Storage* bytes) {
        std::unique_ptr<Storage> returned(bytes);
        if (auto owner = pool.lock()) {
          owner->Recycle(generation, std::move(returned));
        }
      });
}

void ExportReadbackBufferPool::Recycle(uint64_t generation,
                                       std::unique_ptr<Storage> storage) {
  base::AutoLock lock(lock_);
  if (generation == generation_ && idle_count_ < idle_.size()) {
    idle_[idle_count_++] = std::move(storage);
  }
}

}  // namespace lynxtron
