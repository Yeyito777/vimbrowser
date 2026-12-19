// Copyright 2026 The vimbrowser Authors. All rights reserved.

#include "cef/libcef/renderer/frame_endpoint.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>

#include "base/json/string_escape.h"
#include "base/strings/string_number_conversions.h"
#include "base/time/time.h"
#include "cef/libcef/renderer/blink_glue.h"
#include "content/public/renderer/render_frame.h"
#include "third_party/blink/public/platform/scheduler/web_agent_group_scheduler.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/platform/web_url.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "v8/include/v8.h"

namespace {

// Keep the shell's wire format. The page can replace JSON.stringify, install
// getters, return a cycle, or hand us a proxy whose enumeration throws.
constexpr int kDepth = 3;
constexpr uint32_t kItems = 100;
constexpr size_t kMaxReplyBytes = 64 * 1024 * 1024;

std::string_view Type(v8::Local<v8::Value> v) {
  if (v->IsUndefined())
    return "undefined";
  if (v->IsNull())
    return "null";
  if (v->IsBoolean())
    return "boolean";
  if (v->IsNumber())
    return "number";
  if (v->IsString())
    return "string";
  if (v->IsArray())
    return "array";
  if (v->IsFunction())
    return "function";
  if (v->IsPromise())
    return "promise";
  if (v->IsObject())
    return "object";
  return "unknown";
}

// The handles belong to the current frame's V8 scope. Nothing is persisted on
// the isolate or passed out through the CEF C ABI except the finished JSON.
class JsReply {
 public:
  JsReply(v8::Local<v8::Context> context, v8::Isolate* isolate)
      : context_(context), isolate_(isolate) {}

  std::string Error(v8::Local<v8::Message> message) {
    if (message.IsEmpty()) {
      return R"({"ok":false,"error":"evaluation failed"})";
    }
    out_ = R"({"ok":false,"error":)";
    Quoted(message->Get());
    out_ += R"(,"line":)";
    out_ += base::NumberToString(message->GetLineNumber(context_).FromMaybe(0));
    out_ += R"(,"source":)";
    v8::Local<v8::String> source;
    if (message->GetSourceLine(context_).ToLocal(&source)) {
      Quoted(source);
    } else {
      out_ += "\"\"";
    }
    return Finish();
  }

  std::string Success(v8::Local<v8::Value> result) {
    out_ = R"({"ok":true,"type":")";
    out_ += Type(result);
    out_ += R"(","result":)";
    Append(result, kDepth);
    if (result->IsPromise()) {
      out_ +=
          R"(,"promise":"not awaited; IPC JS eval is currently synchronous")";
    }
    return Finish();
  }

 private:
  std::string Finish() {
    if (oversize_ || out_.size() >= kMaxReplyBytes) {
      return R"({"ok":false,"error":"JS result exceeds 64 MiB"})";
    }
    out_ += '}';
    return std::move(out_);
  }

  void Quoted(v8::Local<v8::String> str) {
    if (out_.size() + static_cast<size_t>(str->Length()) > kMaxReplyBytes) {
      oversize_ = true;
      return;
    }
    v8::String::Utf8Value text(isolate_, str);
    if (!*text) {
      out_ += "null";
      return;
    }
    base::EscapeJSONString(std::string_view(*text, text.length()), true, &out_);
  }

  void Append(v8::Local<v8::Value> v, int depth) {
    if (oversize_ || out_.size() >= kMaxReplyBytes) {
      oversize_ = true;
      return;
    }
    if (v->IsString()) {
      Quoted(v.As<v8::String>());
    } else if (v->IsNumber()) {
      double d = v.As<v8::Number>()->Value();
      out_ += std::isfinite(d) ? base::NumberToString(d) : "null";
    } else if (v->IsBoolean()) {
      out_ += v->IsTrue() ? "true" : "false";
    } else if (v->IsFunction()) {
      out_ += "\"[function ";
      auto name = v.As<v8::Function>()->GetName();
      if (!name.IsEmpty() && name->IsString()) {
        v8::String::Utf8Value str(isolate_, name);
        if (*str) {
          base::EscapeJSONString(std::string_view(*str, str.length()), false,
                                 &out_);
        }
      }
      out_ += "]\"";
    } else if (v->IsPromise()) {
      out_ += "\"[promise]\"";
    } else if (v->IsArray()) {
      if (depth == 0) {
        out_ += "\"[array]\"";
        return;
      }
      auto array = v.As<v8::Array>();
      const uint32_t length = std::min(array->Length(), kItems);
      out_ += '[';
      for (uint32_t i = 0; i < length && !oversize_; ++i) {
        v8::HandleScope scope(isolate_);
        v8::TryCatch caught(isolate_);
        if (i)
          out_ += ',';
        v8::Local<v8::Value> item;
        if (array->Get(context_, i).ToLocal(&item)) {
          Append(item, depth - 1);
        } else {
          out_ += "null";
        }
      }
      out_ += ']';
    } else if (v->IsObject()) {
      auto object = v.As<v8::Object>();
      v8::TryCatch enumerate(isolate_);
      v8::Local<v8::Array> keys;
      if (depth == 0 || !object->GetPropertyNames(context_).ToLocal(&keys)) {
        out_ += "\"[object]\"";
        return;
      }
      out_ += '{';
      uint32_t written = 0;
      const uint32_t length = std::min(keys->Length(), kItems);
      for (uint32_t i = 0; i < length && !oversize_; ++i) {
        v8::HandleScope scope(isolate_);
        v8::TryCatch caught(isolate_);
        v8::Local<v8::Value> key, value;
        v8::Local<v8::String> name;
        if (!keys->Get(context_, i).ToLocal(&key) ||
            !key->ToString(context_).ToLocal(&name) ||
            !object->Get(context_, key).ToLocal(&value)) {
          continue;
        }
        if (written++)
          out_ += ',';
        Quoted(name);
        out_ += ':';
        Append(value, depth - 1);
      }
      out_ += '}';
    } else {
      out_ += "null";
    }
  }

  v8::Local<v8::Context> context_;
  v8::Isolate* const isolate_;
  std::string out_;
  bool oversize_ = false;
};

std::string Evaluate(blink::WebLocalFrame* frame, const std::string& source) {
  if (blink_glue::IsScriptForbidden()) {
    return R"({"ok":false,"error":"failed to enter V8 context"})";
  }
  auto* isolate = frame->GetAgentGroupScheduler()->Isolate();
  v8::HandleScope handles(isolate);
  auto context = frame->MainWorldScriptContext();
  if (context.IsEmpty()) {
    return R"({"ok":false,"error":"no valid V8 context"})";
  }
  v8::Context::Scope scope(context);
  v8::TryCatch caught(isolate);
  caught.SetVerbose(true);
  v8::Local<v8::Value> result;
  {
    v8::MicrotasksScope tasks(isolate, context->GetMicrotaskQueue(),
                              v8::MicrotasksScope::kRunMicrotasks);
    result = blink_glue::ExecuteV8ScriptAndReturnValue(
        blink::WebString::FromUTF8(source),
        frame->GetDocument().Url().GetString(), 1, context, caught, isolate);
  }
  // Script and getters can detach the frame. Stay inside the local V8 scope
  // and never access the WebLocalFrame after executing page code.
  v8::MicrotasksScope tasks(isolate, context->GetMicrotaskQueue(),
                            v8::MicrotasksScope::kRunMicrotasks);
  JsReply reply(context, isolate);
  if (caught.HasCaught() || result.IsEmpty()) {
    return reply.Error(caught.Message());
  }
  return reply.Success(result);
}

}  // namespace

void CefFrameEndpoint::RunDocumentCommand(
    const blink::DocumentToken& document,
    base::TimeTicks deadline,
    cef::mojom::DocumentCommand command,
    const std::string& source,
    RunDocumentCommandCallback callback) {
  using Command = cef::mojom::DocumentCommand;
  using Status = cef::mojom::DocumentStatus;
  auto* frame = render_frame()->GetWebFrame();
  if (!frame || frame->GetDocument().IsNull() ||
      frame->GetDocument().Token() != document) {
    std::move(callback).Run(Status::kChanged, {});
    return;
  }
  if (base::TimeTicks::Now() >= deadline) {
    std::move(callback).Run(Status::kExpired, {});
    return;
  }

  std::string result;
  switch (command) {
    case Command::kMarkup:
      result = blink_glue::DumpDocumentMarkup(frame).Utf8();
      break;
    case Command::kText:
      result = blink_glue::DumpDocumentText(frame).Utf8();
      break;
    case Command::kEvaluate:
      result = Evaluate(frame, source);
      break;
  }
  std::move(callback).Run(Status::kOk, result);
}
