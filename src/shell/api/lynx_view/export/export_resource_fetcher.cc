// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_resource_fetcher.h"

#include <algorithm>
#include <utility>

#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/strings/escape.h"
#include "base/strings/string_util.h"
#include "base/task/thread_pool.h"
#include "shell/common/file_url_util.h"
#include "shell/common/thread_restrictions.h"
#include "shell/lynx/resource_fetcher/lynx_file_resource_loader.h"

namespace lynxtron {
namespace {

constexpr std::string_view kMediaPrefix = "media://";

// Normalize only the scheme, as Lynx2Video does. The rest of the request URL,
// including the query string, is part of the lookup key.
std::string MappingKey(std::string_view url) {
  const size_t colon = url.find(':');
  if (colon == std::string_view::npos || colon == 0 ||
      url.find('\0') != std::string_view::npos || !base::IsAsciiAlpha(url[0])) {
    return {};
  }
  const std::string_view scheme = url.substr(0, colon);
  if (!std::ranges::all_of(scheme, [](char c) {
        return base::IsAsciiAlphaNumeric(c) || c == '+' || c == '-' || c == '.';
      })) {
    return {};
  }
  std::string key = base::ToLowerASCII(scheme);
  if (key == "file" || key == "data") {
    return {};
  }
  key.append(url.substr(colon));
  return key;
}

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

std::string ExportResourceFetcher::Configure(
    const base::FilePath& media_directory,
    const base::FilePath& mapping_file) {
  ScopedAllowBlockingForLynxtron allow_blocking;
  base::FilePath media_root;
  if (!media_directory.empty()) {
    media_root = base::MakeAbsoluteFilePath(media_directory);
    if (media_root.empty() || !base::DirectoryExists(media_root)) {
      return "Invalid export media directory: " + media_directory.value();
    }
  }

  std::map<std::string, base::FilePath> mapping;
  if (!mapping_file.empty()) {
    std::string contents;
    if (!base::ReadFileToString(mapping_file, &contents)) {
      return "Cannot read export resource mapping: " + mapping_file.value();
    }
    auto root = base::JSONReader::ReadDict(contents, base::JSON_PARSE_RFC);
    const auto* entries = root ? root->FindDict("resource_mapping") : nullptr;
    if (!entries) {
      return "Export resource mapping must contain a resource_mapping object";
    }
    const base::FilePath directory =
        base::MakeAbsoluteFilePath(mapping_file.DirName());
    if (directory.empty()) {
      return "Cannot resolve the export resource mapping directory";
    }
    for (const auto [url, value] : *entries) {
      std::string key = MappingKey(url);
      const auto* file = value.GetIfString();
      if (key.empty() || !file || file->empty() ||
          file->find('\0') != std::string::npos) {
        return "Export resource mapping entries require a URL and a local path";
      }
      auto path = base::FilePath::FromUTF8Unsafe(*file);
      if (!path.IsAbsolute()) {
        path = directory.Append(path);
      }
      mapping.insert_or_assign(std::move(key), std::move(path));
    }
  }

  base::AutoLock lock(resources_lock_);
  media_root_ = std::move(media_root);
  resource_mapping_ = std::move(mapping);
  return {};
}

base::FilePath ExportResourceFetcher::ResolveMediaPath(std::string_view url) {
  base::FilePath media_root;
  {
    base::AutoLock lock(resources_lock_);
    if (!resource_mapping_.empty()) {
      const auto found = resource_mapping_.find(MappingKey(url));
      if (found != resource_mapping_.end()) {
        return found->second;
      }
    }
    media_root = media_root_;
  }
  if (media_root.empty()) {
    return {};
  }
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

  ScopedAllowBlockingForLynxtron allow_blocking;
  const base::FilePath resolved =
      base::MakeAbsoluteFilePath(media_root.Append(relative));
  if (!media_root.IsParent(resolved) || base::DirectoryExists(resolved)) {
    return {};
  }
  return resolved;
}

}  // namespace lynxtron
