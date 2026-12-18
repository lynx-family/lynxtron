// Copyright (c) 2013 GitHub, Inc.
// Use of this source code is governed by the MIT license that can be
// found in the LICENSE file.

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <iterator>
#include <optional>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/run_loop.h"
#include "shell/api/api_lynx_window.h"
#include "shell/common/gin_converters/std_converter.h"
#include "shell/common/gin_helper/dictionary.h"
#include "shell/common/gin_helper/handle.h"
#include "shell/common/gin_helper/promise.h"
#include "shell/common/node_includes.h"
#include "v8/include/v8-profiler.h"

namespace gin {

template <typename Type1, typename Type2>
struct Converter<std::pair<Type1, Type2>> {
  static bool FromV8(v8::Isolate* isolate,
                     v8::Local<v8::Value> val,
                     std::pair<Type1, Type2>* out) {
    if (!val->IsArray()) {
      return false;
    }

    v8::Local<v8::Array> array = val.As<v8::Array>();
    if (array->Length() != 2) {
      return false;
    }

    auto context = isolate->GetCurrentContext();
    return Converter<Type1>::FromV8(
               isolate, array->Get(context, 0).ToLocalChecked(), &out->first) &&
           Converter<Type2>::FromV8(
               isolate, array->Get(context, 1).ToLocalChecked(), &out->second);
  }
};

}  // namespace gin

namespace {

v8::Local<v8::Value> GetHiddenValue(v8::Isolate* isolate,
                                    v8::Local<v8::Object> object,
                                    v8::Local<v8::String> key) {
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  v8::Local<v8::Private> privateKey = v8::Private::ForApi(isolate, key);
  v8::Local<v8::Value> value;
  v8::Maybe<bool> result = object->HasPrivate(context, privateKey);
  if (!(result.IsJust() && result.FromJust())) {
    return {};
  }
  if (object->GetPrivate(context, privateKey).ToLocal(&value)) {
    return value;
  }
  return {};
}

void SetHiddenValue(v8::Isolate* isolate,
                    v8::Local<v8::Object> object,
                    v8::Local<v8::String> key,
                    v8::Local<v8::Value> value) {
  if (value.IsEmpty()) {
    return;
  }
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  v8::Local<v8::Private> privateKey = v8::Private::ForApi(isolate, key);
  object->SetPrivate(context, privateKey, value);
}

int32_t GetObjectHash(v8::Local<v8::Object> object) {
  return object->GetIdentityHash();
}

void TakeHeapSnapshot(v8::Isolate* isolate) {
  isolate->GetHeapProfiler()->TakeHeapSnapshot();
}

void RequestGarbageCollectionForTesting(v8::Isolate* isolate) {
  isolate->RequestGarbageCollectionForTesting(
      v8::Isolate::GarbageCollectionType::kFullGarbageCollection);
}

// This causes a fatal error by creating a circular extension dependency.
void TriggerFatalErrorForTesting(v8::Isolate* isolate) {
  static const char* aDeps[] = {"B"};
  v8::RegisterExtension(
      std::make_unique<v8::Extension>("A", "", std::size(aDeps), aDeps));
  static const char* bDeps[] = {"A"};
  v8::RegisterExtension(
      std::make_unique<v8::Extension>("B", "", std::size(aDeps), bDeps));
  v8::ExtensionConfiguration config(1, bDeps);
  v8::Context::New(isolate, &config);
}

void RunUntilIdle() {
  base::RunLoop().RunUntilIdle();
}

bool IsLynxWindowSnapshotSupportedForTesting() {
#if defined(ENABLE_SCREENSHOT_SERVICE)
  return true;
#else
  return false;
#endif
}

v8::Local<v8::Promise> TakeLynxWindowSnapshotForTesting(
    v8::Isolate* isolate,
    gin_helper::Handle<lynxtron::api::LynxWindow> window) {
  gin_helper::Promise<v8::Local<v8::Value>> promise(isolate);
  v8::Local<v8::Promise> handle = promise.GetHandle();
  if (window.IsEmpty()) {
    promise.Resolve(v8::Null(isolate));
    return handle;
  }
  window->TakeSnapshotForTesting(base::BindOnce(
      [](gin_helper::Promise<v8::Local<v8::Value>> promise,
         std::optional<std::string> base64_png) {
        v8::Isolate* isolate = promise.isolate();
        v8::HandleScope handle_scope(isolate);
        if (!base64_png.has_value() || base64_png->empty()) {
          promise.Resolve(v8::Null(isolate));
          return;
        }
        promise.Resolve(gin::ConvertToV8(isolate, *base64_png));
      },
      std::move(promise)));
  return handle;
}

void Initialize(v8::Local<v8::Object> exports,
                v8::Local<v8::Value> unused,
                v8::Local<v8::Context> context,
                void* priv) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  gin_helper::Dictionary dict{isolate, exports};
  dict.SetMethod("getHiddenValue", &GetHiddenValue);
  dict.SetMethod("setHiddenValue", &SetHiddenValue);
  dict.SetMethod("getObjectHash", &GetObjectHash);
  dict.SetMethod("takeHeapSnapshot", &TakeHeapSnapshot);
  dict.SetMethod("requestGarbageCollectionForTesting",
                 &RequestGarbageCollectionForTesting);
  dict.SetMethod("triggerFatalErrorForTesting", &TriggerFatalErrorForTesting);
  dict.SetMethod("runUntilIdle", &RunUntilIdle);
  dict.SetMethod("isLynxWindowSnapshotSupportedForTesting",
                 &IsLynxWindowSnapshotSupportedForTesting);
  dict.SetMethod("takeLynxWindowSnapshotForTesting",
                 &TakeLynxWindowSnapshotForTesting);
}

}  // namespace

NODE_LINKED_BINDING_CONTEXT_AWARE(lynxtron_binding_v8_util, Initialize)
