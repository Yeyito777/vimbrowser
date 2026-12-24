// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SERVICES_DEVICE_PUBLIC_CPP_HID_HID_BLOCKLIST_H_
#define SERVICES_DEVICE_PUBLIC_CPP_HID_HID_BLOCKLIST_H_

#include "base/feature_list.h"
#include "base/metrics/field_trial_params.h"
#include "base/no_destructor.h"
#include "services/device/public/mojom/hid.mojom-forward.h"

namespace device {

class HidBlocklist final {
 public:
  enum ReportType {
    kReportTypeAny = 0,
    kReportTypeInput,
    kReportTypeOutput,
    kReportTypeFeature,
  };

  struct Entry {
    bool has_vendor_id;
    uint16_t vendor_id;

    bool has_product_id;
    uint16_t product_id;

    bool has_usage_page;
    uint16_t usage_page;

    bool has_usage;
    uint16_t usage;

    bool has_report_id;
    uint8_t report_id;

    ReportType report_type;
  };

  HidBlocklist(const HidBlocklist&) = delete;
  HidBlocklist& operator=(const HidBlocklist&) = delete;
  ~HidBlocklist();

  // Returns a singleton instance of the blocklist.
  static HidBlocklist& Get();

  // Returns true if a device is blocked given the |vendor_id| and |product_id|.
  bool IsVendorProductBlocked(uint16_t vendor_id, uint16_t product_id);

  // Returns true if |vendor_id| and |product_id| are blocked by an |entry|.
  static bool IsVendorProductBlockedByEntry(const HidBlocklist::Entry& entry,
                                            uint16_t vendor_id,
                                            uint16_t product_id);

  // Given the |vendor_id|, |product_id|, and |collections| for a HID device,
  // returns a vector of protected report IDs for reports of type |report_type|.
  std::vector<uint8_t> GetProtectedReportIds(
      ReportType report_type,
      uint16_t vendor_id,
      uint16_t product_id,
      const std::vector<mojom::HidCollectionInfoPtr>& collections);

  // Returns true if |vendor_id| and |product_id| identify a known FIDO HID
  // security key. Used when deciding device access for extensions allowed to
  // bypass the blocklist to access FIDO HID capabilities.
  static bool IsKnownSecurityKey(uint16_t vendor_id, uint16_t product_id);

  struct VendorProduct {
    uint16_t vendor_id;
    uint16_t product_id;

    friend bool operator==(const VendorProduct&,
                           const VendorProduct&) = default;
  };

  static base::span<const VendorProduct> GetKnownSecurityKeysForTesting();

 private:
  // Friend NoDestructor to permit access to the private constructor.
  friend class base::NoDestructor<HidBlocklist>;

  HidBlocklist();
};

}  // namespace device

#endif  // SERVICES_DEVICE_PUBLIC_CPP_HID_HID_BLOCKLIST_H_
