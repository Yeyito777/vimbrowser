// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BASE_METRICS_HISTOGRAM_MACROS_LOCAL_H_
#define BASE_METRICS_HISTOGRAM_MACROS_LOCAL_H_

#include "base/metrics/histogram_macros_internal.h"
#include "base/time/time.h"

#define LOCAL_HISTOGRAM_ENUMERATION(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define LOCAL_HISTOGRAM_BOOLEAN(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define LOCAL_HISTOGRAM_PERCENTAGE(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define LOCAL_HISTOGRAM_COUNTS_100(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define LOCAL_HISTOGRAM_COUNTS_10000(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define LOCAL_HISTOGRAM_COUNTS_1000000(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define LOCAL_HISTOGRAM_CUSTOM_COUNTS(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define LOCAL_HISTOGRAM_TIMES(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define LOCAL_HISTOGRAM_CUSTOM_TIMES(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define LOCAL_HISTOGRAM_CUSTOM_MICROSECONDS_TIMES(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define LOCAL_HISTOGRAM_MEMORY_KB(...) ::base::internal::IgnoreSample(__VA_ARGS__)
#define LOCAL_HISTOGRAM_COUNTS(...) ::base::internal::IgnoreSample(__VA_ARGS__)

#endif  // BASE_METRICS_HISTOGRAM_MACROS_LOCAL_H_
