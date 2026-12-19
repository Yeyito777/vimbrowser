// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_POLICY_SCHEMA_REGISTRY_SERVICE_H_
#define CHROME_BROWSER_POLICY_SCHEMA_REGISTRY_SERVICE_H_

#include <memory>

namespace policy {

class CombinedSchemaRegistry;
class Schema;
class SchemaRegistry;

// Owns a profile's schema registry and connects it to the global registry.
class SchemaRegistryService {
 public:
  // If provided, the global registry must outlive this service.
  SchemaRegistryService(const Schema& chrome_schema,
                        CombinedSchemaRegistry* global_registry);
  SchemaRegistryService(const SchemaRegistryService&) = delete;
  SchemaRegistryService& operator=(const SchemaRegistryService&) = delete;
  ~SchemaRegistryService();

  SchemaRegistry* registry() const { return registry_.get(); }

 private:
  std::unique_ptr<SchemaRegistry> registry_;
};

}  // namespace policy

#endif  // CHROME_BROWSER_POLICY_SCHEMA_REGISTRY_SERVICE_H_
