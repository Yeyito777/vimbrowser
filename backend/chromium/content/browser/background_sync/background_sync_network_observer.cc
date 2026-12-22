// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/background_sync/background_sync_network_observer.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/single_thread_task_runner.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/network_service_instance.h"

namespace content {

// static
bool BackgroundSyncNetworkObserver::ignore_network_changes_ = false;

// static
void BackgroundSyncNetworkObserver::SetIgnoreNetworkChangesForTests(
    bool ignore) {
  ignore_network_changes_ = ignore;
}

BackgroundSyncNetworkObserver::BackgroundSyncNetworkObserver(
    base::RepeatingClosure connection_changed_callback)
    : network_connection_tracker_(GetNetworkConnectionTracker()),
      connection_changed_callback_(std::move(connection_changed_callback)) {
  DCHECK_CURRENTLY_ON(BrowserThread::UI);
  DCHECK(connection_changed_callback_);
  network_connection_tracker_->AddNetworkConnectionObserver(this);

  // A new observer is created just before checking connectivity. A synchronous
  // answer can be used directly without queueing another dispatch pass. If the
  // tracker is starting up, wait for its first answer, even if it is UNKNOWN.
  net::NetworkChangeNotifier::ConnectionType initial;
  if (network_connection_tracker_->GetConnectionType(
          &initial,
          base::BindOnce(&BackgroundSyncNetworkObserver::OnConnectionChanged,
                         weak_ptr_factory_.GetWeakPtr())) &&
      !ignore_network_changes_) {
    connection_type_ = initial;
  }
}

BackgroundSyncNetworkObserver::~BackgroundSyncNetworkObserver() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  network_connection_tracker_->RemoveNetworkConnectionObserver(this);
}

bool BackgroundSyncNetworkObserver::NetworkSufficient() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  return connection_type_ !=
         net::NetworkChangeNotifier::ConnectionType::CONNECTION_NONE;
}

void BackgroundSyncNetworkObserver::OnConnectionChanged(
    net::NetworkChangeNotifier::ConnectionType connection_type) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (ignore_network_changes_)
    return;
  NotifyManagerIfConnectionChanged(connection_type);
}

void BackgroundSyncNetworkObserver::NotifyManagerIfConnectionChangedForTesting(
    net::NetworkChangeNotifier::ConnectionType connection_type) {
  NotifyManagerIfConnectionChanged(connection_type);
}

void BackgroundSyncNetworkObserver::NotifyManagerIfConnectionChanged(
    net::NetworkChangeNotifier::ConnectionType connection_type) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (connection_type == connection_type_)
    return;

  connection_type_ = connection_type;
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, connection_changed_callback_);
}

}  // namespace content
