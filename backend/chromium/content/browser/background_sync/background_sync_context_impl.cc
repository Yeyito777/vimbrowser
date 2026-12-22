// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/background_sync/background_sync_context_impl.h"

#include <utility>

#include "base/functional/bind.h"
#include "content/browser/background_sync/background_sync_manager.h"
#include "content/browser/devtools/devtools_background_services_context_impl.h"
#include "content/browser/service_worker/service_worker_context_wrapper.h"
#include "content/browser/service_worker/service_worker_registration.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/render_process_host.h"
#include "third_party/blink/public/mojom/background_sync/background_sync.mojom.h"
#include "url/origin.h"

namespace content {

BackgroundSyncContextImpl::BackgroundSyncContextImpl() {
  DCHECK_CURRENTLY_ON(BrowserThread::UI);
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
}

BackgroundSyncContextImpl::~BackgroundSyncContextImpl() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  DCHECK(!background_sync_manager_);
  DCHECK(clients_.empty());
}

void BackgroundSyncContextImpl::Init(
    const scoped_refptr<ServiceWorkerContextWrapper>& service_worker_context,
    DevToolsBackgroundServicesContextImpl& devtools_context) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  CreateBackgroundSyncManager(service_worker_context, devtools_context);
}

void BackgroundSyncContextImpl::Shutdown() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  clients_.Clear();
  background_sync_manager_.reset();
}

void BackgroundSyncContextImpl::CreateOneShotSyncService(
    const url::Origin& origin,
    RenderProcessHost* render_process_host,
    mojo::PendingReceiver<blink::mojom::OneShotBackgroundSyncService>
        receiver) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  DCHECK(background_sync_manager_);
  clients_.Add(this, std::move(receiver),
               Client{origin, render_process_host->GetDeprecatedID()});
}

bool BackgroundSyncContextImpl::IsValidRegistration(
    int64_t sw_registration_id) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  auto registration =
      background_sync_manager_->service_worker_context()->GetLiveRegistration(
          sw_registration_id);
  return registration && registration->key().origin().IsSameOriginWith(
                             clients_.current_context().origin);
}

void BackgroundSyncContextImpl::Register(
    blink::mojom::SyncRegistrationOptionsPtr options,
    int64_t sw_registration_id,
    RegisterCallback callback) {
  if (!IsValidRegistration(sw_registration_id)) {
    std::move(callback).Run(blink::mojom::BackgroundSyncError::STORAGE,
                            nullptr);
    return;
  }

  background_sync_manager_->Register(
      sw_registration_id, clients_.current_context().render_process_host_id,
      *options,
      base::BindOnce(
          [](RegisterCallback callback, BackgroundSyncStatus status,
             std::unique_ptr<BackgroundSyncRegistration> registration) {
            std::move(callback).Run(
                static_cast<blink::mojom::BackgroundSyncError>(status),
                status == BACKGROUND_SYNC_STATUS_OK
                    ? registration->options()->Clone()
                    : nullptr);
          },
          std::move(callback)));
}

void BackgroundSyncContextImpl::DidResolveRegistration(
    blink::mojom::BackgroundSyncRegistrationInfoPtr info) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  background_sync_manager_->DidResolveRegistration(
      std::move(info), clients_.current_context().origin);
}

void BackgroundSyncContextImpl::GetRegistrations(
    int64_t sw_registration_id,
    GetRegistrationsCallback callback) {
  if (!IsValidRegistration(sw_registration_id)) {
    std::move(callback).Run(blink::mojom::BackgroundSyncError::STORAGE, {});
    return;
  }

  background_sync_manager_->GetRegistrations(
      sw_registration_id,
      base::BindOnce(
          [](GetRegistrationsCallback callback, BackgroundSyncStatus status,
             std::vector<std::unique_ptr<BackgroundSyncRegistration>>
                 registrations) {
            std::vector<blink::mojom::SyncRegistrationOptionsPtr> options;
            options.reserve(registrations.size());
            for (const auto& registration : registrations) {
              options.push_back(registration->options()->Clone());
            }
            std::move(callback).Run(
                static_cast<blink::mojom::BackgroundSyncError>(status),
                std::move(options));
          },
          std::move(callback)));
}

BackgroundSyncManager* BackgroundSyncContextImpl::background_sync_manager()
    const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  return background_sync_manager_.get();
}

void BackgroundSyncContextImpl::set_background_sync_manager_for_testing(
    std::unique_ptr<BackgroundSyncManager> manager) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  background_sync_manager_ = std::move(manager);
}

void BackgroundSyncContextImpl::CreateBackgroundSyncManager(
    scoped_refptr<ServiceWorkerContextWrapper> service_worker_context,
    DevToolsBackgroundServicesContextImpl& devtools_context) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  DCHECK(!background_sync_manager_);

  background_sync_manager_ = BackgroundSyncManager::Create(
      std::move(service_worker_context), devtools_context);
}

}  // namespace content
