// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_READBACK_BUFFER_POOL_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_READBACK_BUFFER_POOL_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "base/containers/heap_array.h"
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"

namespace lynxtron {

using ExportReadbackBuffer = std::shared_ptr<base::HeapArray<uint8_t>>;

// The last buffer owner can release it on any thread, including after the
// renderer has been destroyed.
class ExportReadbackBufferPool final
    : public std::enable_shared_from_this<ExportReadbackBufferPool> {
 public:
  ExportReadbackBuffer Acquire(int width, int height);

 private:
  using Storage = base::HeapArray<uint8_t>;

  void Recycle(uint64_t generation, std::unique_ptr<Storage> storage);

  static constexpr size_t kMaxIdleBuffers = 2;
  base::Lock lock_;
  int width_ GUARDED_BY(lock_) = 0;
  int height_ GUARDED_BY(lock_) = 0;
  uint64_t generation_ GUARDED_BY(lock_) = 0;
  size_t idle_count_ GUARDED_BY(lock_) = 0;
  std::array<std::unique_ptr<Storage>, kMaxIdleBuffers> idle_ GUARDED_BY(lock_);
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_READBACK_BUFFER_POOL_H_
