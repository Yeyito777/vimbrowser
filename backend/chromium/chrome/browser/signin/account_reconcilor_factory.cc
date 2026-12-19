// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/signin/account_reconcilor_factory.h"

#include "base/no_destructor.h"
#include "chrome/browser/profiles/profile.h"

// vimbrowser: there is no Chrome sign-in, so there is no account reconcilor
// (nothing keeps browser accounts and Google web cookies in step).

AccountReconcilorFactory::AccountReconcilorFactory()
    : ProfileKeyedServiceFactory("AccountReconcilor",
                                 ProfileSelections::BuildNoProfilesSelected()) {
}

AccountReconcilorFactory::~AccountReconcilorFactory() = default;

// static
AccountReconcilor* AccountReconcilorFactory::GetForProfile(Profile* profile) {
  return nullptr;
}

// static
AccountReconcilorFactory* AccountReconcilorFactory::GetInstance() {
  static base::NoDestructor<AccountReconcilorFactory> instance;
  return instance.get();
}

std::unique_ptr<KeyedService>
AccountReconcilorFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return nullptr;
}
