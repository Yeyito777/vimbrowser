// Copyright 2026 The vimbrowser Authors. All rights reserved.

#ifndef CEF_INCLUDE_INTERNAL_VIMBROWSER_PRIVATE_API_H_
#define CEF_INCLUDE_INTERNAL_VIMBROWSER_PRIVATE_API_H_
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "include/internal/cef_export.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*vimbrowser_element_activation_callback_t)(
    void* user_data,
    int result,
    int match_count);
typedef void (*vimbrowser_control_inspection_callback_t)(
    void* user_data,
    int result,
    const char* json,
    size_t json_size);

// Evaluate in the current document of the exact tab and frame. Empty frame
// selects the main frame. If accepted, callback runs once on the UI thread,
// with a borrowed UTF-8 response valid until callback returns.
typedef void (*vimbrowser_eval_callback_t)(void* user_data,
                                          const char* data,
                                          size_t size);
CEF_EXPORT bool vimbrowser_evaluate_frame(int browser_id,
                                          const char* frame_identifier,
                                          size_t frame_identifier_size,
                                          const char* source,
                                          size_t source_size,
                                          int timeout_ms,
                                          vimbrowser_eval_callback_t callback,
                                          void* user_data);

// On success the callback receives a borrowed base64 PNG for the duration
// of the call. An empty result indicates capture failure. A false return
// means the request was rejected and the callback will not run.
typedef void (*vimbrowser_snapshot_callback_t)(void* user_data,
                                               const char* data,
                                               size_t size);
CEF_EXPORT bool vimbrowser_capture_tab(int browser_id,
                                       vimbrowser_snapshot_callback_t callback,
                                       void* user_data);

// Called on the UI thread when a tab is created or capture settings change.
// The IO thread applies the two flags together on each request and redirect.
CEF_EXPORT void vimbrowser_set_request_policy(int browser_id,
                                             bool block_trackers,
                                             bool capture);

// UI thread only. The browser rejects stale IDs and owns the lease until
// disabled or the WebContents is destroyed.
CEF_EXPORT bool vimbrowser_set_tab_activity(int browser_id, bool active);

// UI thread only. Applies to current and future renderers in this session.
CEF_EXPORT void vimbrowser_set_shader_enabled(bool enabled);

CEF_EXPORT bool vimbrowser_frame_is_out_of_process(
    int browser_id,
    const char* frame_identifier,
    size_t frame_identifier_size);

CEF_EXPORT bool vimbrowser_inspect_frame_controls(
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
    void* user_data);

CEF_EXPORT bool vimbrowser_activate_element_handle(
    int browser_id,
    const char* handle,
    size_t handle_size,
    bool grant_user_activation,
    uint64_t* activation_nonce_high,
    uint64_t* activation_nonce_low,
    vimbrowser_element_activation_callback_t callback,
    void* user_data);

#ifdef __cplusplus
}
#endif

#endif  // CEF_INCLUDE_INTERNAL_VIMBROWSER_PRIVATE_API_H_
