# Copyright 2017 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.

"""Templates for generating builder classes for UKM entries."""

import setup_modules

import chromium_src.tools.metrics.ukm.codegen as codegen

HEADER = codegen.Template(basename="ukm_builders.h",
                          file_template="""
// Generated from gen_builders.py.  DO NOT EDIT!
// source: ukm.xml

#ifndef {file.guard_path}
#define {file.guard_path}

#include <cstdint>

#include "services/metrics/public/cpp/ukm_recorder.h"

namespace ukm {{
namespace builders {{

{event_code}

}}  // namespace builders
}}  // namespace ukm

#endif  // {file.guard_path}
""",
                          event_template="""
// Keep event and metric types checked for code shared with Chromium.
// These declarations hold no data and have no recording or decoding backend.
class {event.name} final {{
 public:
  constexpr explicit {event.name}(ukm::SourceId) {{}}
  constexpr explicit {event.name}(ukm::SourceIdObj) {{}}
  constexpr void Record(ukm::UkmRecorder*) const {{}}

  static constexpr char kEntryName[] = "{event.raw_name}";
  static constexpr uint64_t kEntryNameHash = UINT64_C({event.hash});

{metric_code}
}};
""",
                          metric_template="""
  static constexpr char k{metric.name}Name[] = "{metric.raw_name}";
  static constexpr uint64_t k{metric.name}NameHash = UINT64_C({metric.hash});
  constexpr {event.name}& Set{metric.name}(int64_t) {{ return *this; }}
""")


def WriteFiles(outdir, relpath, data):
  HEADER.WriteFile(outdir, relpath, data)
