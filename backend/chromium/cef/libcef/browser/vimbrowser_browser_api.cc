// Copyright 2026 The vimbrowser Authors. All rights reserved.

#include <cstdint>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/json/json_writer.h"
#include "base/location.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "build/build_config.h"
#include "cef/include/internal/cef_export.h"
#include "cef/include/internal/vimbrowser_private_api.h"
#include "cef/include/cef_browser.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/browser_platform_delegate.h"
#include "cef/libcef/browser/frame_host_impl.h"
#include "components/input/render_widget_host_input_event_router.h"
#include "content/browser/renderer_host/render_widget_host_impl.h"
#include "content/browser/renderer_host/render_widget_host_view_base.h"
#include "content/browser/renderer_host/render_frame_host_impl.h"
#include "content/browser/theme_helper.h"
#include "content/browser/web_contents/web_contents_impl.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/weak_document_ptr.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "third_party/blink/public/mojom/frame/frame.mojom.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/compositor/compositor.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/image/image.h"

#if BUILDFLAG(IS_MAC)
#include "base/functional/callback_helpers.h"
#include "base/supports_user_data.h"
#include "cef/libcef/browser/views/view_util.h"
#endif

namespace {

constexpr base::TimeDelta kVimbrowserBackendDeadline =
    base::Milliseconds(2500);

// The frame pipe owns the reply. Dropping a queued command or losing the
// renderer closes the caller promptly. The timer cannot retain a window.
class DocumentReply {
 public:
  DocumentReply(vimbrowser_document_callback_t callback,
                void* data,
                base::TimeDelta timeout,
                bool evaluating)
      : callback_(callback), data_(data), evaluating_(evaluating) {
    timer_.Start(FROM_HERE, timeout, this, &DocumentReply::Timeout);
  }

  void Finish(cef::mojom::DocumentStatus status, const std::string& result) {
    using Status = cef::mojom::DocumentStatus;
    switch (status) {
      case Status::kOk:
        Reply(result);
        break;
      case Status::kChanged:
        Reply(evaluating_ ? "ERR js document changed\n" : "ERR document changed\n");
        break;
      case Status::kExpired:
        Timeout();
        break;
      case Status::kDisconnected:
        Reply(evaluating_ ? "ERR js frame disconnected\n"
                          : "ERR frame disconnected\n");
        break;
    }
  }

 private:
  void Timeout() {
    Reply(evaluating_ ? "ERR js command timed out\n"
                      : "ERR document read timed out\n");
  }

  void Reply(const std::string& result) {
    if (auto callback = std::exchange(callback_, nullptr)) {
      timer_.Stop();
      callback(std::exchange(data_, nullptr), result.data(), result.size());
    }
  }

  base::OneShotTimer timer_;
  vimbrowser_document_callback_t callback_;
  void* data_;
  const bool evaluating_;
};

#if BUILDFLAG(IS_MAC)
struct ActiveSurface : base::SupportsUserData::Data {
  static constexpr char kKey = 0;

  explicit ActiveSurface(gfx::NativeView view)
      : compositing(view_util::KeepCompositing(view)) {}

  base::ScopedClosureRunner compositing;
};
#endif

// Owned only on the UI sequence. A page that is gone may drop its surface
// request without an answer, so give up then. The watchdog covers one that hangs.
class SnapshotReply final : public content::WebContentsObserver {
 public:
  SnapshotReply(content::WebContents* contents,
                vimbrowser_snapshot_callback_t callback,
                void* user_data)
      : WebContentsObserver(contents),
        callback_(callback),
        user_data_(user_data) {}

  bool done() const { return !callback_; }

  void Finish(std::string data) {
    if (auto callback = std::exchange(callback_, nullptr)) {
      Observe(nullptr);
      callback(std::exchange(user_data_, nullptr), data.data(), data.size());
    }
  }

 private:
  void PrimaryPageChanged(content::Page&) override { Finish({}); }
  void PrimaryMainFrameRenderProcessGone(base::TerminationStatus) override {
    Finish({});
  }
  void WebContentsDestroyed() override { Finish({}); }

  vimbrowser_snapshot_callback_t callback_;
  void* user_data_;
};

std::string EncodeSnapshot(const SkBitmap& bitmap) {
  auto png = gfx::PNGCodec::FastEncodeBGRASkBitmap(
      bitmap, /*discard_transparency=*/false);
  return png ? base::Base64Encode(*png) : std::string();
}

void OnSnapshot(std::shared_ptr<SnapshotReply> reply,
                content::WeakDocumentPtr document,
                const gfx::Image& image) {
  if (reply->done()) {
    return;
  }
  auto* frame = document.AsRenderFrameHostIfValid();
  if (!frame || !frame->IsActive() || image.IsEmpty()) {
    reply->Finish({});
    return;
  }

  // Keep the pixels alive independently of the view. Only the encoded image
  // crosses the private ABI, and compression never blocks input dispatch.
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&EncodeSnapshot, *image.ToSkBitmap()),
      base::BindOnce(&SnapshotReply::Finish, std::move(reply)));
}

struct VimbrowserActivationCompletion {
  vimbrowser_element_activation_callback_t callback = nullptr;
  void* user_data = nullptr;
  bool completed = false;
};

void FinishActivation(
    const std::shared_ptr<VimbrowserActivationCompletion>& completion,
    blink::mojom::VimbrowserElementActivationResult result,
    int match_count) {
  if (!completion || completion->completed) {
    return;
  }
  completion->completed = true;
  vimbrowser_element_activation_callback_t callback = completion->callback;
  void* user_data = completion->user_data;
  completion->callback = nullptr;
  completion->user_data = nullptr;
  callback(user_data, static_cast<int>(result), match_count);
}

struct VimbrowserInspectionState {
  CefRefPtr<CefBrowserHostBase> browser;
  content::GlobalRenderFrameHostToken frame_token;
  blink::DocumentToken document_token;
  vimbrowser_control_inspection_callback_t callback = nullptr;
  void* user_data = nullptr;
  bool completed = false;
};

void FinishInspection(
    const std::shared_ptr<VimbrowserInspectionState>& state,
    blink::mojom::VimbrowserControlInspectionResult result,
    std::string json) {
  if (!state || state->completed) {
    return;
  }
  state->completed = true;
  vimbrowser_control_inspection_callback_t callback = state->callback;
  void* user_data = state->user_data;
  state->callback = nullptr;
  state->user_data = nullptr;
  state->browser = nullptr;
  callback(user_data, static_cast<int>(result), json.data(), json.size());
}

void ScheduleInspectionDeadline(
    const std::shared_ptr<VimbrowserInspectionState>& state) {
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(
          [](std::shared_ptr<VimbrowserInspectionState> state) {
            FinishInspection(
                state,
                blink::mojom::VimbrowserControlInspectionResult::
                    kBackendUnavailable,
                "{\"failure\":\"deadline_exceeded\",\"deadline_ms\":2500}");
          },
          state),
      kVimbrowserBackendDeadline);
}

content::RenderFrameHostImpl* ResolveFrame(
    CefRefPtr<CefBrowserHostBase> browser,
    const char* frame_identifier,
    size_t frame_identifier_size,
    CefRefPtr<CefFrameHostImpl>* target_frame = nullptr) {
  if (!browser || (frame_identifier_size && !frame_identifier) ||
      (!frame_identifier_size && !target_frame) || frame_identifier_size > 256) {
    return nullptr;
  }
  CefRefPtr<CefFrame> cef_frame =
      frame_identifier_size
          ? browser->GetFrameByIdentifier(
                std::string(frame_identifier, frame_identifier_size))
          : browser->GetMainFrame();
  auto* frame_impl =
      cef_frame ? static_cast<CefFrameHostImpl*>(cef_frame.get()) : nullptr;
  content::RenderFrameHost* frame =
      frame_impl ? frame_impl->GetRenderFrameHost() : nullptr;
  content::WebContents* web_contents = browser->GetWebContents();
  if (!frame || !web_contents || !frame->IsRenderFrameLive() ||
      !frame->IsActive() ||
      content::WebContents::FromRenderFrameHost(frame) != web_contents ||
      frame->GetOutermostMainFrame() != web_contents->GetPrimaryMainFrame()) {
    return nullptr;
  }
  if (target_frame) {
    *target_frame = frame_impl;
  }
  return content::RenderFrameHostImpl::From(frame);
}

content::RenderFrameHostImpl* ResolveHandleFrame(
    CefRefPtr<CefBrowserHostBase> browser,
    const CefBrowserHostBase::VimbrowserElementHandle& handle) {
  content::RenderFrameHost* frame =
      content::RenderFrameHost::FromFrameToken(handle.frame_token);
  auto* frame_impl = content::RenderFrameHostImpl::From(frame);
  content::WebContents* web_contents = browser ? browser->GetWebContents() : nullptr;
  if (!frame_impl || !web_contents || !frame_impl->IsRenderFrameLive() ||
      !frame_impl->IsActive() ||
      frame_impl->GetDocumentToken() != handle.document_token ||
      content::WebContents::FromRenderFrameHost(frame_impl) != web_contents ||
      frame_impl->GetOutermostMainFrame() !=
          web_contents->GetPrimaryMainFrame()) {
    return nullptr;
  }
  return frame_impl;
}

struct VimbrowserHandleActivationState {
  CefRefPtr<CefBrowserHostBase> browser;
  CefBrowserHostBase::VimbrowserElementHandle handle;
  base::UnguessableToken activation_nonce;
  bool grant_user_activation = false;
  int preflight_retries = 0;
  std::shared_ptr<VimbrowserActivationCompletion> completion;
};

void PrepareHandleActivation(const std::shared_ptr<VimbrowserHandleActivationState>& state);

bool RetryHandlePreflight(const std::shared_ptr<VimbrowserHandleActivationState>& state) {
  if (!state || !state->completion || state->completion->completed ||
      state->preflight_retries++ >= 3) return false;
  // Only retry read-only hit-test preflight. Never replay a dispatched event.
  // A fresh compositor surface for a hidden OOPIF can lag DOM/layout readiness.
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::BindOnce(&PrepareHandleActivation, state),
      base::Milliseconds(50));
  return true;
}

void FinishHandleActivation(
    const std::shared_ptr<VimbrowserHandleActivationState>& state,
    blink::mojom::VimbrowserElementActivationResult result) {
  if (!state || !state->completion || state->completion->completed) {
    return;
  }
  state->browser = nullptr;
  FinishActivation(
      state->completion, result,
      result == blink::mojom::VimbrowserElementActivationResult::kDispatched
          ? 1
          : 0);
}

void ScheduleHandleActivationDeadline(
    const std::shared_ptr<VimbrowserHandleActivationState>& state) {
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(
          [](std::shared_ptr<VimbrowserHandleActivationState> state) {
            FinishHandleActivation(
                state,
                blink::mojom::VimbrowserElementActivationResult::
                    kBackendUnavailable);
          },
          state),
      kVimbrowserBackendDeadline);
}

content::RenderFrameHostImpl* LocalRootForFrame(
    content::RenderFrameHostImpl* frame) {
  content::RenderFrameHostImpl* current = frame;
  while (current && !current->is_local_root()) {
    current = content::RenderFrameHostImpl::From(current->GetParent());
  }
  return current;
}

void ActivatePreparedHandle(
    const std::shared_ptr<VimbrowserHandleActivationState>& state,
    const gfx::PointF& expected_point,
    blink::mojom::VimbrowserElementActivationResult validation) {
  using Result = blink::mojom::VimbrowserElementActivationResult;
  if (!state || !state->completion || state->completion->completed) {
    return;
  }
  if (validation != Result::kDispatched) {
    FinishHandleActivation(state, validation);
    return;
  }
  content::RenderFrameHostImpl* frame =
      ResolveHandleFrame(state->browser, state->handle);
  if (!frame) {
    FinishHandleActivation(state, Result::kStaleFrame);
    return;
  }
  auto callback = base::BindOnce(
      [](std::shared_ptr<VimbrowserHandleActivationState> state,
         Result result) { FinishHandleActivation(state, result); },
      state);
  frame->GetAssociatedLocalFrame()->VimbrowserActivatePreparedElement(
      state->handle.document_token, state->handle.dom_node_id, expected_point,
      state->activation_nonce, state->grant_user_activation,
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          std::move(callback), Result::kBackendUnavailable));
}

void DispatchPreparedHandle(
    const std::shared_ptr<VimbrowserHandleActivationState>& state,
    const gfx::PointF& expected_point,
    base::WeakPtr<input::RenderWidgetHostViewInput> hit_view,
    std::optional<gfx::PointF> hit_point) {
  using Result = blink::mojom::VimbrowserElementActivationResult;
  if (!state || !state->completion || state->completion->completed) {
    return;
  }
  content::RenderFrameHostImpl* frame =
      ResolveHandleFrame(state->browser, state->handle);
  if (!frame) {
    FinishHandleActivation(state, Result::kStaleFrame);
    return;
  }
  auto* target_view = frame->GetView()
                          ? static_cast<content::RenderWidgetHostViewBase*>(
                                frame->GetView())
                          : nullptr;
  if (!target_view || !hit_view || hit_view.get() != target_view ||
      !hit_point ||
      std::hypot(hit_point->x() - expected_point.x(),
                 hit_point->y() - expected_point.y()) > 2.0f) {
    if (RetryHandlePreflight(state)) return;
    if (std::getenv("VIMBROWSER_CONTROL_TRACE"))
      LOG(ERROR) << "control preflight router mismatch expected=" << expected_point.ToString()
                 << " hit=" << (hit_point ? hit_point->ToString() : "none")
                 << " view_match=" << (hit_view && hit_view.get() == target_view);
    FinishHandleActivation(state, Result::kTargetObscured);
    return;
  }

  content::RenderFrameHostImpl* local_root = LocalRootForFrame(frame);
  if (!local_root) {
    FinishHandleActivation(state, Result::kStaleFrame);
    return;
  }
  if (local_root == frame) {
    ActivatePreparedHandle(state, expected_point, Result::kDispatched);
    return;
  }

  local_root->GetAssociatedLocalFrame()->
      VimbrowserValidateDescendantElementHit(
          local_root->GetDocumentToken(), frame->GetFrameToken(),
          state->handle.document_token, state->handle.dom_node_id,
          expected_point,
          mojo::WrapCallbackWithDefaultInvokeIfNotRun(
              base::BindOnce(&ActivatePreparedHandle, state, expected_point),
              Result::kBackendUnavailable));
}

void ContinueHandleActivation(
    const std::shared_ptr<VimbrowserHandleActivationState>& state,
    blink::mojom::VimbrowserElementActivationResult result,
    const gfx::PointF& point_in_local_root) {
  using Result = blink::mojom::VimbrowserElementActivationResult;
  if (!state || !state->completion || state->completion->completed) {
    return;
  }
  if (result != Result::kDispatched) {
    if (result == Result::kTargetObscured && RetryHandlePreflight(state)) return;
    if (std::getenv("VIMBROWSER_CONTROL_TRACE"))
      LOG(ERROR) << "control preflight prepare failure=" << static_cast<int>(result);
    FinishHandleActivation(state, result);
    return;
  }
  content::RenderFrameHostImpl* frame =
      ResolveHandleFrame(state->browser, state->handle);
  content::WebContents* web_contents =
      state->browser ? state->browser->GetWebContents() : nullptr;
  auto* target_view = frame && frame->GetView()
                          ? static_cast<content::RenderWidgetHostViewBase*>(
                                frame->GetView())
                          : nullptr;
  auto* root_view = web_contents && web_contents->GetRenderWidgetHostView()
                        ? static_cast<content::RenderWidgetHostViewBase*>(
                              web_contents->GetRenderWidgetHostView())
                        : nullptr;
  auto* web_contents_impl =
      web_contents ? static_cast<content::WebContentsImpl*>(web_contents)
                   : nullptr;
  auto* router = web_contents_impl ? web_contents_impl->GetInputEventRouter()
                                   : nullptr;
  if (!frame || !target_view || !root_view || !router) {
    FinishHandleActivation(state, Result::kStaleFrame);
    return;
  }
  gfx::Transform target_to_root;
  gfx::PointF point_in_root;
  if (target_view->GetTransformToViewCoordSpace(root_view, &target_to_root)) {
    point_in_root = target_to_root.MapPoint(point_in_local_root);
  } else {
    // A fully covered background view may be absent from Viz's display hit-test
    // transform table. The unchecked TransformPointToRootCoordSpaceF helper can
    // silently return an identity/partial transform in that case. Use current
    // native frame placement only as a READ-ONLY hit-test proposal instead.
    // DispatchPreparedHandle must still prove the exact target view AND the
    // round-trip local point (within 2 DIP), followed by exact-node revalidation.
    // Scaled/rotated/stale placements that don't round-trip fail closed: never
    // click a guessed screen point or bypass an ancestor overlay.
    const gfx::Rect target_bounds = target_view->GetViewBounds();
    const gfx::Rect root_bounds = root_view->GetViewBounds();
    point_in_root = point_in_local_root;
    point_in_root.Offset(target_bounds.x() - root_bounds.x(),
                         target_bounds.y() - root_bounds.y());
    if (std::getenv("VIMBROWSER_CONTROL_TRACE"))
      LOG(ERROR) << "control preflight using verified native-placement proposal";
  }
  router->GetRenderWidgetHostAtPointAsynchronously(
      root_view, point_in_root,
      base::BindOnce(&DispatchPreparedHandle, state, point_in_local_root));
}

void PrepareHandleActivation(const std::shared_ptr<VimbrowserHandleActivationState>& state) {
  using Result = blink::mojom::VimbrowserElementActivationResult;
  if (!state || !state->completion || state->completion->completed) return;
  auto* frame = ResolveHandleFrame(state->browser, state->handle);
  if (!frame) {
    FinishHandleActivation(state, Result::kStaleFrame);
    return;
  }
  frame->GetAssociatedLocalFrame()->VimbrowserPrepareElementActivation(
      state->handle.document_token, state->handle.dom_node_id,
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          base::BindOnce(&ContinueHandleActivation, state),
          Result::kBackendUnavailable, gfx::PointF()));
}

}  // namespace

bool CefBrowserHost::VimbrowserBrowserIsCurrentlyAudible(int browser_id) {
  auto browser = CefBrowserHostBase::GetBrowserForBrowserId(browser_id);
  auto* contents = browser ? browser->GetWebContents() : nullptr;
  return contents && contents->IsCurrentlyAudible();
}

void CefBrowserHost::VimbrowserSendBrowserCommandKeyEvent(
    int browser_id,
    const CefKeyEvent& event) {
  auto browser = CefBrowserHostBase::GetBrowserForBrowserId(browser_id);
  if (browser && browser->platform_delegate()) {
    browser->platform_delegate()->SendVimbrowserBrowserCommandKeyEvent(event);
  }
}

bool CefBrowserHost::VimbrowserActivateElementBySelector(
    int browser_id,
    const CefString& selector,
    uint64_t& activation_nonce_high,
    uint64_t& activation_nonce_low,
    CefRefPtr<CefVimbrowserElementActivationCallback> callback) {
  if (selector.empty() || !callback) {
    return false;
  }

  auto browser = CefBrowserHostBase::GetBrowserForBrowserId(browser_id);
  content::WebContents* web_contents =
      browser ? browser->GetWebContents() : nullptr;
  auto* frame = web_contents
                    ? content::RenderFrameHostImpl::From(
                          web_contents->GetPrimaryMainFrame())
                    : nullptr;
  if (!frame || !frame->IsRenderFrameLive()) {
    return false;
  }

  const base::UnguessableToken activation_nonce =
      base::UnguessableToken::Create();
  activation_nonce_high = activation_nonce.GetHighForSerialization();
  activation_nonce_low = activation_nonce.GetLowForSerialization();

  auto result_callback = base::BindOnce(
      [](CefRefPtr<CefVimbrowserElementActivationCallback> callback,
         blink::mojom::VimbrowserElementActivationResult result,
         uint32_t match_count) {
        callback->OnComplete(static_cast<int>(result),
                             static_cast<int>(match_count));
      },
      callback);
  frame->GetAssociatedLocalFrame()->VimbrowserActivateElement(
      selector.ToString(), frame->GetDocumentToken(), activation_nonce,
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          std::move(result_callback),
          blink::mojom::VimbrowserElementActivationResult::kBackendUnavailable,
          0));
  return true;
}

extern "C" CEF_EXPORT bool vimbrowser_run_document_command(
    int browser_id,
    const char* frame_identifier,
    size_t frame_identifier_size,
    vimbrowser_document_command_t command,
    const char* source,
    size_t source_size,
    int timeout_ms,
    vimbrowser_document_callback_t callback,
    void* user_data) {
  using Command = cef::mojom::DocumentCommand;
  Command action;
  switch (command) {
    case VIMBROWSER_DOCUMENT_MARKUP:
      action = Command::kMarkup;
      break;
    case VIMBROWSER_DOCUMENT_TEXT:
      action = Command::kText;
      break;
    case VIMBROWSER_DOCUMENT_EVALUATE:
      action = Command::kEvaluate;
      break;
    default:
      return false;
  }
  const bool evaluating = action == Command::kEvaluate;
  if (!callback || timeout_ms <= 0 || (source_size && !source) ||
      evaluating != (source_size > 0)) {
    return false;
  }
  auto browser = CefBrowserHostBase::GetBrowserForBrowserId(browser_id);
  CefRefPtr<CefFrameHostImpl> target;
  if (!ResolveFrame(browser, frame_identifier, frame_identifier_size, &target)) {
    return false;
  }
  const auto timeout = base::Milliseconds(timeout_ms);
  auto reply = std::make_unique<DocumentReply>(callback, user_data, timeout,
                                               evaluating);
  target->RunDocumentCommand(
      action, base::TimeTicks::Now() + timeout,
      source_size ? std::string(source, source_size) : std::string(),
      base::BindOnce(&DocumentReply::Finish, std::move(reply)));
  return true;
}

extern "C" CEF_EXPORT bool vimbrowser_capture_tab(
    int browser_id,
    vimbrowser_snapshot_callback_t callback,
    void* user_data) {
  auto browser = CefBrowserHostBase::GetBrowserForBrowserId(browser_id);
  auto* contents = browser ? browser->GetWebContents() : nullptr;
  if (!callback || !contents || contents->IsBeingDestroyed()) {
    return false;
  }
  auto* frame = content::RenderFrameHostImpl::From(contents->GetPrimaryMainFrame());
  if (!frame || !frame->IsActive() || !frame->IsRenderFrameLive()) {
    return false;
  }
  auto* widget = frame->GetRenderWidgetHost();
  if (!widget || !widget->GetView()) {
    return false;
  }

  auto reply = std::make_shared<SnapshotReply>(contents, callback, user_data);
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::BindOnce(&SnapshotReply::Finish, reply, std::string()),
      base::Seconds(30));
  // The activity lease keeps the surface live. Request a fresh compositor
  // frame directly, without attaching a debugger or capturing the desktop.
  widget->GetSnapshotFromBrowser(
      base::BindOnce(&OnSnapshot, std::move(reply), frame->GetWeakDocumentPtr()),
      /*from_surface=*/true);
  return true;
}

extern "C" CEF_EXPORT void vimbrowser_set_request_policy(int browser_id,
                                                         bool block_trackers,
                                                         bool capture) {
  if (auto browser = CefBrowserHostBase::GetBrowserForBrowserId(browser_id)) {
    browser->SetRequestPolicy({block_trackers, capture});
  }
}

extern "C" CEF_EXPORT bool vimbrowser_set_tab_activity(int browser_id,
                                                        bool active) {
  auto browser = CefBrowserHostBase::GetBrowserForBrowserId(browser_id);
  auto* contents = browser ? browser->GetWebContents() : nullptr;
  if (!contents || contents->IsBeingDestroyed()) {
    return false;
  }
#if BUILDFLAG(IS_MAC)
  // macOS stops drawing windows that are hidden, minimized or never shown.
  // An active tab there would stall after a few frames.
  contents->RemoveUserData(&ActiveSurface::kKey);
  if (active) {
    contents->SetUserData(
        &ActiveSurface::kKey,
        std::make_unique<ActiveSurface>(contents->GetNativeView()));
  }
#endif
  static_cast<content::WebContentsImpl*>(contents)->SetVimbrowserActivity(active);
  return true;
}

#if defined(__AVX2__)
// Built with vimbrowser_x64_v3. The shell looks for this and checks the CPU
// before any code here runs (src/cpu_check.h).
extern "C" CEF_EXPORT const char vimbrowser_needs_x86_64_v3 = 1;
#endif

extern "C" CEF_EXPORT void vimbrowser_set_shader_enabled(bool enabled) {
  content::ThemeHelper::GetInstance()->SetVimbrowserShaderEnabled(enabled);
}

extern "C" CEF_EXPORT double vimbrowser_frame_rate(int browser_id,
                                                    double* refresh_rate) {
  auto browser = CefBrowserHostBase::GetBrowserForBrowserId(browser_id);
  auto* contents = browser ? browser->GetWebContents() : nullptr;
  auto* view = contents && !contents->IsBeingDestroyed()
                   ? static_cast<content::RenderWidgetHostViewBase*>(
                         contents->GetRenderWidgetHostView())
                   : nullptr;
  auto* compositor = view ? view->GetCompositor() : nullptr;
  if (refresh_rate) {
    *refresh_rate = compositor ? compositor->refresh_rate() : 0.0;
  }
  return compositor ? compositor->submitted_fps() : 0.0;
}

extern "C" CEF_EXPORT bool vimbrowser_frame_is_out_of_process(
    int browser_id,
    const char* frame_identifier,
    size_t frame_identifier_size) {
  auto browser = CefBrowserHostBase::GetBrowserForBrowserId(browser_id);
  content::RenderFrameHostImpl* frame =
      ResolveFrame(browser, frame_identifier, frame_identifier_size);
  content::WebContents* web_contents = browser ? browser->GetWebContents() : nullptr;
  content::RenderFrameHost* main =
      web_contents ? web_contents->GetPrimaryMainFrame() : nullptr;
  return frame && main && frame->GetProcess()->GetID() != main->GetProcess()->GetID();
}

extern "C" CEF_EXPORT const char* vimbrowser_control_backend_build() {
  return "controls-v2 " __DATE__ " " __TIME__;
}

extern "C" CEF_EXPORT bool vimbrowser_inspect_frame_controls(
    int browser_id,
    const char* frame_identifier,
    size_t frame_identifier_size,
    const char* role,
    size_t role_size,
    const char* exact_name,
    size_t exact_name_size,
    const char* context_contains,
    size_t context_contains_size,
    uint32_t limit,
    vimbrowser_control_inspection_callback_t callback,
    void* user_data) {
  if (!callback || role_size > 128 || exact_name_size > 256 ||
      context_contains_size > 512 || (!role && role_size) ||
      (!exact_name && exact_name_size) ||
      (!context_contains && context_contains_size)) {
    return false;
  }
  auto browser = CefBrowserHostBase::GetBrowserForBrowserId(browser_id);
  content::RenderFrameHostImpl* frame =
      ResolveFrame(browser, frame_identifier, frame_identifier_size);
  if (!browser || !frame) {
    callback(user_data,
             static_cast<int>(
                 blink::mojom::VimbrowserControlInspectionResult::kDocumentUnavailable),
             "{}", 2);
    return true;
  }

  auto query = blink::mojom::VimbrowserControlQuery::New();
  query->role = role ? std::string(role, role_size) : std::string();
  query->exact_name =
      exact_name ? std::string(exact_name, exact_name_size) : std::string();
  query->context_contains = context_contains
                                ? std::string(context_contains,
                                              context_contains_size)
                                : std::string();
  query->limit = std::clamp<uint32_t>(limit, 1, 100);
  auto state = std::make_shared<VimbrowserInspectionState>();
  state->browser = browser;
  state->frame_token = frame->GetGlobalFrameToken();
  state->document_token = frame->GetDocumentToken();
  state->callback = callback;
  state->user_data = user_data;
  ScheduleInspectionDeadline(state);
  auto result_callback = base::BindOnce(
      [](std::shared_ptr<VimbrowserInspectionState> state,
         blink::mojom::VimbrowserControlInspectionResult result,
         std::vector<blink::mojom::VimbrowserControlInfoPtr> controls,
         uint32_t match_count,
         bool truncated) {
        if (!state || state->completed) {
          return;
        }
        base::DictValue body;
        body.Set("match_count", static_cast<int>(match_count));
        body.Set("returned_count", static_cast<int>(controls.size()));
        body.Set("truncated", truncated);
        body.Set("handle_ttl_ms", 15000);
        base::ListValue output_controls;
        if (result ==
            blink::mojom::VimbrowserControlInspectionResult::kSuccess) {
          for (const auto& control : controls) {
            base::DictValue item;
            item.Set("handle",
                     state->browser->RegisterVimbrowserElementHandle(
                         state->frame_token, state->document_token,
                         control->dom_node_id));
            item.Set("role", control->role);
            item.Set("name", control->name);
            item.Set("tag", control->tag);
            item.Set("type", control->type);
            item.Set("id", control->id);
            item.Set("text", control->text);
            item.Set("context", control->context);
            item.Set("disabled", control->disabled);
            item.Set("visible", true);
            output_controls.Append(std::move(item));
          }
        }
        body.Set("controls", std::move(output_controls));
        std::string json;
        base::JSONWriter::Write(body, &json);
        FinishInspection(state, result, std::move(json));
      },
      state);
  frame->GetAssociatedLocalFrame()->VimbrowserInspectControls(
      state->document_token, std::move(query),
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          std::move(result_callback),
          blink::mojom::VimbrowserControlInspectionResult::kBackendUnavailable,
          std::vector<blink::mojom::VimbrowserControlInfoPtr>(), 0, false));
  return true;
}

extern "C" CEF_EXPORT bool vimbrowser_activate_element_handle(
    int browser_id,
    const char* capability,
    size_t capability_size,
    bool grant_user_activation,
    uint64_t* activation_nonce_high,
    uint64_t* activation_nonce_low,
    vimbrowser_element_activation_callback_t callback,
    void* user_data) {
  using Result = blink::mojom::VimbrowserElementActivationResult;
  if (!capability || capability_size == 0 || capability_size > 128 ||
      !activation_nonce_high || !activation_nonce_low || !callback) {
    return false;
  }
  auto browser = CefBrowserHostBase::GetBrowserForBrowserId(browser_id);
  if (!browser) {
    return false;
  }
  CefBrowserHostBase::VimbrowserElementHandle handle;
  const auto consume = browser->ConsumeVimbrowserElementHandle(
      std::string(capability, capability_size), &handle);
  if (consume !=
      CefBrowserHostBase::VimbrowserElementHandleResult::kSuccess) {
    callback(user_data,
             static_cast<int>(
                 consume == CefBrowserHostBase::VimbrowserElementHandleResult::kExpired
                     ? Result::kExpiredHandle
                     : Result::kInvalidHandle),
             0);
    return true;
  }
  content::RenderFrameHostImpl* frame = ResolveHandleFrame(browser, handle);
  if (!frame) {
    callback(user_data, static_cast<int>(Result::kStaleFrame), 0);
    return true;
  }

  auto state = std::make_shared<VimbrowserHandleActivationState>();
  state->browser = browser;
  state->handle = std::move(handle);
  state->activation_nonce = base::UnguessableToken::Create();
  state->grant_user_activation = grant_user_activation;
  state->completion = std::make_shared<VimbrowserActivationCompletion>();
  state->completion->callback = callback;
  state->completion->user_data = user_data;
  *activation_nonce_high = state->activation_nonce.GetHighForSerialization();
  *activation_nonce_low = state->activation_nonce.GetLowForSerialization();
  ScheduleHandleActivationDeadline(state);
  PrepareHandleActivation(state);
  return true;
}

bool CefBrowserHost::VimbrowserGetCurrentFileDialogActivationNonce(
    int browser_id,
    uint64_t& activation_nonce_high,
    uint64_t& activation_nonce_low) {
  auto browser = CefBrowserHostBase::GetBrowserForBrowserId(browser_id);
  const std::optional<base::UnguessableToken> activation_nonce =
      browser ? browser->GetCurrentVimbrowserFileDialogActivationNonce()
              : std::nullopt;
  if (!activation_nonce) {
    return false;
  }

  activation_nonce_high = activation_nonce->GetHighForSerialization();
  activation_nonce_low = activation_nonce->GetLowForSerialization();
  return true;
}
