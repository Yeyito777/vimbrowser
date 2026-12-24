// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_BROWSER_INTERFACE_BROKER_IMPL_H_
#define CONTENT_BROWSER_BROWSER_INTERFACE_BROKER_IMPL_H_

#include <type_traits>

#include "base/memory/raw_ptr.h"
#include "content/browser/browser_interface_binders.h"
#include "mojo/public/cpp/bindings/binder_map.h"
#include "mojo/public/cpp/bindings/generic_pending_receiver.h"
#include "third_party/blink/public/common/features.h"
#include "third_party/blink/public/mojom/browser_interface_broker.mojom.h"

namespace content {

namespace internal {

// Workers have per-instance registrations, including callbacks that own
// cross-sequence state. Look up their live origin or version at dispatch.
template <typename Host, typename Context>
class WorkerBinders {
 public:
  explicit WorkerBinders(Host* host) {
    PopulateBinderMap(host, &direct_);
    PopulateBinderMapWithContext(host, &contextual_);
  }

  bool TryBind(Host* host, mojo::GenericPendingReceiver* receiver) {
    return direct_.TryBind(receiver) ||
           contextual_.TryBind(GetContextForHost(host), receiver);
  }

  void GetInterfacesForTesting(std::vector<std::string>& out) {
    direct_.GetInterfacesForTesting(out);
    contextual_.GetInterfacesForTesting(out);
  }

 private:
  mojo::BinderMap direct_;
  mojo::BinderMapWithContext<Context> contextual_;
};

}  // namespace internal

// content's implementation of the BrowserInterfaceBroker interface that binds
// interfaces requested by the renderer. Every execution context owns a
// broker, which runs the registered handler as soon as the interface is
// requested.
//
// Note: BrowserInterfaceBrokerImpl will eventually replace the usage of
// InterfaceProvider and browser manifests, as well as DocumentInterfaceBroker.
template <typename ExecutionContextHost, typename InterfaceBinderContext>
class BrowserInterfaceBrokerImpl : public blink::mojom::BrowserInterfaceBroker {
 public:
  explicit BrowserInterfaceBrokerImpl(ExecutionContextHost* host)
      : host_(host), binders_(host) {}

  // Disallows copy and move operations.
  BrowserInterfaceBrokerImpl(const BrowserInterfaceBrokerImpl& other) = delete;
  BrowserInterfaceBrokerImpl& operator=(
      const BrowserInterfaceBrokerImpl& other) = delete;
  BrowserInterfaceBrokerImpl(BrowserInterfaceBrokerImpl&&) = delete;
  BrowserInterfaceBrokerImpl& operator=(BrowserInterfaceBrokerImpl&&) = delete;

  // blink::mojom::BrowserInterfaceBroker
  void GetInterface(mojo::GenericPendingReceiver receiver) override {
    DCHECK(receiver.interface_name().has_value());
    if (!binders_.TryBind(host_.get(), &receiver)) {
      host_->ReportNoBinderForInterface("No binder found for interface " +
                                        *receiver.interface_name());
    }
  }

  void GetBinderMapInterfacesForTesting(std::vector<std::string>& out) {
    binders_.GetInterfacesForTesting(out);
  }

 private:
  const raw_ptr<ExecutionContextHost> host_;
  using Binders = std::conditional_t<
      std::is_same_v<ExecutionContextHost, RenderFrameHostImpl>,
      internal::FrameBinders,
      internal::WorkerBinders<ExecutionContextHost, InterfaceBinderContext>>;
  Binders binders_;
};

}  // namespace content

#endif  // CONTENT_BROWSER_BROWSER_INTERFACE_BROKER_IMPL_H_
