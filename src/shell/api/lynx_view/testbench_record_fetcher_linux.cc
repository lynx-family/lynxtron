// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/testbench_record_fetcher.h"

#include <cstdlib>
#include <memory>
#include <string>
#include <utility>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/logging.h"
#include "base/task/thread_pool.h"
#include "shell/common/file_url_util.h"
#include "third_party/httplib/httplib.h"
#include "url/gurl.h"

namespace lynxtron {
namespace {

constexpr const char* kSystemCaCertPaths[] = {
    "/etc/ssl/certs/ca-certificates.crt",
    "/etc/pki/tls/certs/ca-bundle.crt",
    "/etc/ssl/ca-bundle.pem",
    "/etc/ssl/cert.pem",
};

void ConfigureSystemCaBundle(httplib::Client* client) {
  if (!client) {
    return;
  }
  const char* cert_file_env = std::getenv("SSL_CERT_FILE");
  const char* cert_dir_env = std::getenv("SSL_CERT_DIR");
  if ((cert_file_env && cert_file_env[0] != '\0') ||
      (cert_dir_env && cert_dir_env[0] != '\0')) {
    return;
  }
  for (const char* path : kSystemCaCertPaths) {
    if (base::PathExists(base::FilePath(path))) {
      client->set_ca_cert_path(path);
      return;
    }
  }
}

std::string FetchRecordBlocking(const std::string& url) {
  GURL parsed_url(url);
  if (!parsed_url.is_valid()) {
    LOG(ERROR) << "Invalid TestBench record URL: " << url;
    return "";
  }

  if (parsed_url.SchemeIsFile()) {
    base::FilePath file_path;
    if (!FileURLToFilePath(parsed_url, &file_path)) {
      LOG(ERROR) << "Failed to resolve TestBench record file URL: " << url;
      return "";
    }
    std::string response;
    if (!base::ReadFileToString(file_path, &response)) {
      LOG(ERROR) << "Failed to read TestBench record file: "
                 << file_path.value();
      return "";
    }
    LOG(INFO) << "Read TestBench record " << url << " (" << response.size()
              << " bytes)";
    return response;
  }

  if (!parsed_url.SchemeIsHTTPOrHTTPS()) {
    LOG(ERROR) << "Unsupported TestBench record URL scheme: " << url;
    return "";
  }

  std::string scheme_host_port;
  scheme_host_port.append(parsed_url.scheme_piece());
  scheme_host_port.append("://");
  scheme_host_port.append(parsed_url.host_piece());
  if (parsed_url.has_port()) {
    scheme_host_port.push_back(':');
    scheme_host_port.append(parsed_url.port_piece());
  }

  httplib::Client client(scheme_host_port);
  if (!client.is_valid()) {
    LOG(ERROR) << "Failed to initialize HTTP client for TestBench record: "
               << url;
    return "";
  }

  client.set_follow_location(true);
  client.set_connection_timeout(10, 0);
  client.set_read_timeout(30, 0);
  client.set_write_timeout(30, 0);
  ConfigureSystemCaBundle(&client);

  httplib::Result result = client.Get(parsed_url.PathForRequest());
  if (!result) {
    LOG(ERROR) << "Failed to fetch TestBench record " << url
               << ": error=" << httplib::to_string(result.error());
    return "";
  }

  if (result->status < 200 || result->status >= 300) {
    LOG(ERROR) << "Failed to fetch TestBench record " << url
               << ": HTTP=" << result->status;
    return "";
  }

  LOG(INFO) << "Fetched TestBench record " << url << " (" << result->body.size()
            << " bytes)";
  return result->body;
}

void FetchAndRunCallback(const std::string& url,
                         std::unique_ptr<TestbenchRecordCallback> callback) {
  (*callback)(FetchRecordBlocking(url));
}

}  // namespace

void FetchTestbenchRecord(const std::string& url,
                          TestbenchRecordCallback callback) {
  if (!callback) {
    return;
  }

  // TestBenchActionManager synchronously waits for this callback from the UI
  // thread. Do not post the reply back to that thread, or it would deadlock.
  base::ThreadPool::PostTask(
      FROM_HERE, {base::MayBlock()},
      base::BindOnce(
          &FetchAndRunCallback, url,
          std::make_unique<TestbenchRecordCallback>(std::move(callback))));
}

}  // namespace lynxtron
