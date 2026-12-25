// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_RESOURCE_FETCHER_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_RESOURCE_FETCHER_H_

#include <map>
#include <memory>
#include <string>
#include <string_view>

#include "base/files/file_path.h"
#include "base/synchronization/lock.h"
#include "platform/embedder/public/lynx_generic_resource_fetcher.h"

namespace lynxtron {

class ExportResourceFetcher final
    : public lynx::pub::LynxGenericResourceFetcher {
 public:
  void FetchResource(
      std::shared_ptr<lynx::pub::resource::LynxResourceRequest> request,
      std::shared_ptr<lynx::pub::resource::LynxResourceResponse> response)
      override;
  std::string InterceptUrl(const std::string& origin_url,
                           bool should_decode) override;

  // Empty paths disable their respective lookup. Returns an error message on
  // failure without changing the active configuration.
  std::string Configure(const base::FilePath& media_directory,
                        const base::FilePath& mapping_file);
  // Returns an empty path if the URL does not resolve to a local media file.
  base::FilePath ResolveMediaPath(std::string_view url);

 private:
  base::Lock resources_lock_;
  base::FilePath media_root_ GUARDED_BY(resources_lock_);
  std::map<std::string, base::FilePath> resource_mapping_
      GUARDED_BY(resources_lock_);
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_RESOURCE_FETCHER_H_
