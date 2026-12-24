// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/utility/services.h"

#include <memory>
#include <utility>

#include "build/build_config.h"
#include "components/paint_preview/buildflags/buildflags.h"
#include "components/safe_browsing/buildflags.h"
#include "components/services/unzip/public/mojom/unzipper.mojom.h"
#include "components/services/unzip/unzipper_impl.h"
#include "content/public/utility/utility_thread.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/service_factory.h"
#include "pdf/buildflags.h"
#include "ui/accessibility/accessibility_features.h"

#if BUILDFLAG(IS_MAC)
#include "services/proxy_resolver/public/mojom/proxy_resolver.mojom.h"
#include "services/proxy_resolver_mac/mac_system_proxy_resolver_impl.h"
#endif  // BUILDFLAG(IS_MAC)

#include "services/proxy_resolver/proxy_resolver_factory_impl.h"  // nogncheck
#include "services/proxy_resolver/public/mojom/proxy_resolver.mojom.h"

namespace {

auto RunUnzipper(mojo::PendingReceiver<unzip::mojom::Unzipper> receiver) {
  return std::make_unique<unzip::UnzipperImpl>(std::move(receiver));
}

#if BUILDFLAG(IS_MAC)
auto RunMacSystemProxyResolver(
    mojo::PendingReceiver<proxy_resolver::mojom::SystemProxyResolver>
        receiver) {
  return std::make_unique<proxy_resolver_mac::MacSystemProxyResolverImpl>(
      std::move(receiver));
}
#endif  // BUILDFLAG(IS_MAC)

auto RunProxyResolver(
    mojo::PendingReceiver<proxy_resolver::mojom::ProxyResolverFactory>
        receiver) {
  return std::make_unique<proxy_resolver::ProxyResolverFactoryImpl>(
      std::move(receiver));
}

}  // namespace

void RegisterElevatedMainThreadServices(mojo::ServiceFactory& services) {
  // NOTE: This ServiceFactory is only used in utility processes which are run
  // with elevated system privileges.
}

void RegisterMainThreadServices(mojo::ServiceFactory& services) {
  services.Add(RunUnzipper);

}

void RegisterIOThreadServices(mojo::ServiceFactory& services) {
  services.Add(RunProxyResolver);
#if BUILDFLAG(IS_MAC)
  services.Add(RunMacSystemProxyResolver);
#endif  // BUILDFLAG(IS_MAC)
}
