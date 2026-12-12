// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_module.h"

#include <cmath>
#include <utility>

#include "base/functional/bind.h"
#include "base/logging.h"
#include "export_script.h"
#include "shell/common/global_thread.h"

#ifdef USE_WEAK_SUFFIX_NAPI
#include "third_party/weak-node-api/headers/weak_napi_defines.h"
#endif

namespace lynxtron {

ExportModule::ExportModule(std::weak_ptr<const ViewExporterHandlers> handlers)
    : handlers_(std::move(handlers)) {}

lynx_extension_module_t* ExportModule::Create(void* opaque) {
  auto* module = static_cast<ExportModule*>(opaque);
  // The eager BTS module owns the registration data. MTS can also request a
  // separate instance from the same factory while the view is alive.
  if (module->c_module_) {
    module = new ExportModule(module->handlers_);
  }
  auto* c_module = lynx_extension_module_create_with_finalizer(
      module, [](lynx_extension_module_t*, void* data) {
        delete static_cast<ExportModule*>(data);
      });
  module->SetCModule(c_module);
  module->SetNapiModuleCreator([](Napi::Env env, Napi::Value exports,
                                  const char*,
                                  ExportModule& module) -> Napi::Value {
    using WeakHandlers = std::weak_ptr<const ViewExporterHandlers>;
    const auto& weak = module.handlers_;
    auto target = exports.As<Napi::Object>();
    auto ack = [weak](const Napi::CallbackInfo& info) {
      if (!info[0].IsString() || (info.Length() > 1 && !info[1].IsString())) {
        return;
      }
      auto seq = info[0].As<Napi::String>().Utf8Value();
      if (seq.empty()) {
        return;
      }
      auto json = info.Length() > 1 ? info[1].As<Napi::String>().Utf8Value()
                                    : std::string();
      GetUIThreadTaskRunner()->PostTask(
          FROM_HERE,
          base::BindOnce(
              [](WeakHandlers weak, std::string seq, std::string json) {
                if (auto handlers = weak.lock(); handlers && handlers->ack) {
                  auto ack = handlers->ack;
                  ack.Run(std::move(seq), std::move(json));
                }
              },
              weak, std::move(seq), std::move(json)));
    };
    auto metadata = [weak](const Napi::CallbackInfo& info) {
      if (!info[0].IsNumber()) {
        return;
      }
      const double duration = info[0].As<Napi::Number>().DoubleValue();
      if (!std::isfinite(duration) || duration <= 0) {
        return;
      }
      GetUIThreadTaskRunner()->PostTask(
          FROM_HERE, base::BindOnce(
                         [](WeakHandlers weak, double duration) {
                           if (auto handlers = weak.lock();
                               handlers && handlers->metadata) {
                             auto metadata = handlers->metadata;
                             metadata.Run(duration);
                           }
                         },
                         weak, duration));
    };
    auto report = [weak](const Napi::CallbackInfo& info) {
      if (!info[0].IsString() || !info[1].IsString()) {
        return;
      }
      auto channel = info[0].As<Napi::String>().Utf8Value();
      if (channel.empty()) {
        return;
      }
      GetUIThreadTaskRunner()->PostTask(
          FROM_HERE,
          base::BindOnce(
              [](WeakHandlers weak, std::string channel, std::string json) {
                if (auto handlers = weak.lock(); handlers && handlers->report) {
                  auto report = handlers->report;
                  report.Run(std::move(channel), std::move(json));
                }
              },
              weak, std::move(channel),
              info[1].As<Napi::String>().Utf8Value()));
    };
    target.Set("ack", Napi::Function::New(env, std::move(ack), "ack"));
    target.Set("metadata",
               Napi::Function::New(env, std::move(metadata), "metadata"));
    target.Set("report", Napi::Function::New(env, std::move(report), "report"));
    return target;
  });
  return c_module;
}

void ExportModule::OnRuntimeReady(Napi::Env env,
                                  Napi::Value lynx,
                                  const char* url) {
  // BTS provides the page's V8 context and lynx object at runtime readiness.
  Napi::HandleScope scope(env);
  napi_value bootstrap = nullptr;
  if (lynx_napi_run_script_from_file(env, kExportScript,
                                     sizeof(kExportScript) - 1, "export.js",
                                     &bootstrap) != napi_ok ||
      !bootstrap || !Napi::Value(env, bootstrap).IsFunction()) {
    if (env.IsExceptionPending()) {
      env.GetAndClearPendingException();
    }
    LOG(ERROR) << "Could not load export script";
    return;
  }
  napi_value argv[] = {lynx};
  napi_value result;
  if (napi_call_function(env, env.Undefined(), bootstrap, 1, argv, &result) !=
      napi_ok) {
    if (env.IsExceptionPending()) {
      LOG(ERROR) << "Could not install export script: "
                 << env.GetAndClearPendingException().Message();
    } else {
      LOG(ERROR) << "Could not install export script";
    }
  }
}

}  // namespace lynxtron

#ifdef USE_WEAK_SUFFIX_NAPI
#include "third_party/weak-node-api/headers/weak_napi_undefs.h"
#endif
