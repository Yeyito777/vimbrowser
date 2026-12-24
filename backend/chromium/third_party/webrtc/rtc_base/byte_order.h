/*
 *  Copyright 2004 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef RTC_BASE_BYTE_ORDER_H_
#define RTC_BASE_BYTE_ORDER_H_

#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "api/array_view.h"
#include "rtc_base/checks.h"
#include "rtc_base/system/arch.h"  // IWYU pragma: keep

#include <arpa/inet.h>  // IWYU pragma: keep

#if defined(WEBRTC_MAC)
#include <libkern/OSByteOrder.h>

#define htobe16(v) OSSwapHostToBigInt16(v)
#define htobe32(v) OSSwapHostToBigInt32(v)
#define htobe64(v) OSSwapHostToBigInt64(v)
#define be16toh(v) OSSwapBigToHostInt16(v)
#define be32toh(v) OSSwapBigToHostInt32(v)
#define be64toh(v) OSSwapBigToHostInt64(v)

#define htole16(v) OSSwapHostToLittleInt16(v)
#define htole32(v) OSSwapHostToLittleInt32(v)
#define htole64(v) OSSwapHostToLittleInt64(v)
#define le16toh(v) OSSwapLittleToHostInt16(v)
#define le32toh(v) OSSwapLittleToHostInt32(v)
#define le64toh(v) OSSwapLittleToHostInt64(v)

#else
#include <endian.h>
#endif  // defined(WEBRTC_MAC)

namespace webrtc {

// Reading and writing of little and big-endian numbers from memory

inline void Set8(ArrayView<uint8_t> data, size_t offset, uint8_t v) {
  data[offset] = v;
}

inline uint8_t Get8(ArrayView<const uint8_t> data, size_t offset) {
  return data[offset];
}

inline void SetBE16(ArrayView<uint8_t> data, uint16_t v) {
  RTC_DCHECK_GE(data.size(), sizeof(v));
  uint16_t val = htobe16(v);
  memcpy(data.data(), &val, sizeof(val));
}

inline void SetBE32(ArrayView<uint8_t> data, uint32_t v) {
  RTC_DCHECK_GE(data.size(), sizeof(v));
  uint32_t val = htobe32(v);
  memcpy(data.data(), &val, sizeof(val));
}

inline void SetBE64(ArrayView<uint8_t> data, uint64_t v) {
  RTC_DCHECK_GE(data.size(), sizeof(v));
  uint64_t val = htobe64(v);
  memcpy(data.data(), &val, sizeof(val));
}

inline uint16_t GetBE16(ArrayView<const uint8_t> data) {
  uint16_t val;
  RTC_DCHECK_GE(data.size(), sizeof(val));
  memcpy(&val, data.data(), sizeof(val));
  return be16toh(val);
}

inline uint32_t GetBE32(ArrayView<const uint8_t> data) {
  uint32_t val;
  RTC_DCHECK_GE(data.size(), sizeof(val));
  memcpy(&val, data.data(), sizeof(val));
  return be32toh(val);
}

inline uint64_t GetBE64(ArrayView<const uint8_t> data) {
  uint64_t val;
  RTC_DCHECK_GE(data.size(), sizeof(val));
  memcpy(&val, data.data(), sizeof(val));
  return be64toh(val);
}

inline void SetLE16(ArrayView<uint8_t> data, uint16_t v) {
  RTC_DCHECK_GE(data.size(), sizeof(v));
  uint16_t val = htole16(v);
  memcpy(data.data(), &val, sizeof(val));
}

inline void SetLE32(ArrayView<uint8_t> data, uint32_t v) {
  RTC_DCHECK_GE(data.size(), sizeof(v));
  uint32_t val = htole32(v);
  memcpy(data.data(), &val, sizeof(val));
}

inline void SetLE64(ArrayView<uint8_t> data, uint64_t v) {
  RTC_DCHECK_GE(data.size(), sizeof(v));
  uint64_t val = htole64(v);
  memcpy(data.data(), &val, sizeof(val));
}

inline uint16_t GetLE16(ArrayView<const uint8_t> data) {
  uint16_t val;
  RTC_DCHECK_GE(data.size(), sizeof(val));
  memcpy(&val, data.data(), sizeof(val));
  return le16toh(val);
}

inline uint32_t GetLE32(ArrayView<const uint8_t> data) {
  uint32_t val;
  RTC_DCHECK_GE(data.size(), sizeof(val));
  memcpy(&val, data.data(), sizeof(val));
  return le32toh(val);
}

inline uint64_t GetLE64(ArrayView<const uint8_t> data) {
  uint64_t val;
  RTC_DCHECK_GE(data.size(), sizeof(val));
  memcpy(&val, data.data(), sizeof(val));
  return le64toh(val);
}

// Check if the current host is big endian.
inline bool IsHostBigEndian() {
#if defined(WEBRTC_ARCH_BIG_ENDIAN)
  return true;
#else
  return false;
#endif
}

inline uint16_t HostToNetwork16(uint16_t n) {
  return htobe16(n);
}

inline uint32_t HostToNetwork32(uint32_t n) {
  return htobe32(n);
}

inline uint64_t HostToNetwork64(uint64_t n) {
  return htobe64(n);
}

inline uint16_t NetworkToHost16(uint16_t n) {
  return be16toh(n);
}

inline uint32_t NetworkToHost32(uint32_t n) {
  return be32toh(n);
}

inline uint64_t NetworkToHost64(uint64_t n) {
  return be64toh(n);
}

}  //  namespace webrtc

#endif  // RTC_BASE_BYTE_ORDER_H_
