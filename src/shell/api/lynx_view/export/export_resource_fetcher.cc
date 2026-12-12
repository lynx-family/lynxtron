// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_resource_fetcher.h"

#include <utility>

#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/strings/escape.h"
#include "base/strings/string_util.h"
#include "base/task/thread_pool.h"
#include "shell/common/file_url_util.h"
#include "shell/common/thread_restrictions.h"
#include "shell/lynx/resource_fetcher/lynx_file_resource_loader.h"

namespace lynxtron {
namespace {

constexpr std::string_view kMediaPrefix = "media://";

}  // namespace

void ExportResourceFetcher::FetchResource(
    std::shared_ptr<lynx::pub::resource::LynxResourceRequest> request,
    std::shared_ptr<lynx::pub::resource::LynxResourceResponse> response) {
  if (!request || !response || !request->GetUrl()) {
    return;
  }
  const std::string url(request->GetUrl());
  const base::FilePath path = ResolveMediaPath(url);
  if (path.empty()) {
    response->SetCode(1);
    response->SetErrorMessage(
        ("Cannot resolve export media URL: " + url).c_str());
    response->Complete();
    return;
  }
  base::ThreadPool::PostTask(
      FROM_HERE, {base::MayBlock()},
      base::BindOnce(base::IgnoreResult(&resource_fetcher::TryLoadFileResource),
                     FilePathToFileURL(path).spec(), std::move(response)));
}

std::string ExportResourceFetcher::InterceptUrl(const std::string& origin_url,
                                                bool) {
  const base::FilePath path = ResolveMediaPath(origin_url);
  return path.empty() ? origin_url : FilePathToFileURL(path).spec();
}

bool ExportResourceFetcher::SetMediaRoot(
    const base::FilePath& media_directory) {
  base::FilePath media_root;
  if (!media_directory.empty()) {
    ScopedAllowBlockingForLynxtron allow_blocking;
    media_root = base::MakeAbsoluteFilePath(media_directory);
    if (media_root.empty() || !base::DirectoryExists(media_root)) {
      LOG(ERROR) << "Invalid export media directory: "
                 << media_directory.value();
      return false;
    }
  }
  base::AutoLock lock(media_root_lock_);
  media_root_ = std::move(media_root);
  return true;
}

base::FilePath ExportResourceFetcher::ResolveMediaPath(std::string_view url) {
  if (!base::StartsWith(url, kMediaPrefix,
                        base::CompareCase::INSENSITIVE_ASCII)) {
    return {};
  }
  const std::string_view path = url.substr(kMediaPrefix.size());
  if (path.find_first_of("?#") != std::string_view::npos) {
    return {};
  }
  const std::string decoded = base::UnescapeURLComponent(
      path, base::UnescapeRule::NORMAL | base::UnescapeRule::SPACES |
                base::UnescapeRule::URL_SPECIAL_CHARS_EXCEPT_PATH_SEPARATORS);
  if (decoded.find('\0') != std::string::npos) {
    return {};
  }
  const base::FilePath relative = base::FilePath::FromUTF8Unsafe(decoded);
  if (relative.empty() || relative.IsAbsolute() ||
      relative.ReferencesParent()) {
    return {};
  }

  base::FilePath media_root;
  {
    base::AutoLock lock(media_root_lock_);
    media_root = media_root_;
  }
  if (media_root.empty()) {
    return {};
  }

  ScopedAllowBlockingForLynxtron allow_blocking;
  const base::FilePath resolved =
      base::MakeAbsoluteFilePath(media_root.Append(relative));
  if (!media_root.IsParent(resolved) || base::DirectoryExists(resolved)) {
    return {};
  }
  return resolved;
}

}  // namespace lynxtron
