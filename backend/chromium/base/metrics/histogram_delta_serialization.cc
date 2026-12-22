// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "base/metrics/histogram_delta_serialization.h"

#include <utility>

#include "base/containers/span.h"
#include "base/logging.h"
#include "base/metrics/histogram.h"
#include "base/metrics/histogram_base.h"
#include "base/metrics/histogram_samples.h"
#include "base/metrics/histogram_snapshot_manager.h"
#include "base/metrics/statistics_recorder.h"
#include "base/pickle.h"

namespace base {

namespace {

// Create or find existing histogram and add the samples from pickle.
// Silently returns when seeing any data problem in the pickle.
void DeserializeHistogramAndAddSamples(PickleIterator* iter) {
  HistogramBase* histogram = DeserializeHistogramInfo(iter, {});
  if (!histogram) {
    return;
  }

  if (histogram->HasFlags(HistogramBase::kIPCSerializationSourceFlag)) {
    DVLOG(1) << "Single process mode, histogram observed and not copied: "
             << histogram->histogram_name();
    return;
  }
  histogram->AddSamplesFromPickle(iter);
}

class DeltaWriter final : public HistogramSnapshotManager {
 public:
  std::vector<std::string> deltas;

 private:
  void RecordDelta(const HistogramBase& histogram,
                   const HistogramSamples& snapshot) override {
    DCHECK_NE(0, snapshot.TotalCount());
    Pickle pickle;
    histogram.SerializeInfo(&pickle);
    snapshot.Serialize(&pickle);
    deltas.emplace_back(pickle.AsStringView());
  }
};

}  // namespace

std::vector<std::string> SerializeHistogramDeltas() {
  DeltaWriter writer;
  // Mark sources so single-process mode never counts the same samples twice.
  StatisticsRecorder::PrepareDeltas(/*include_persistent=*/false,
                                    Histogram::kIPCSerializationSourceFlag,
                                    Histogram::kNoFlags, &writer);
  return std::move(writer.deltas);
}

void MergeHistogramDeltas(const std::vector<std::string>& deltas) {
  for (const auto& delta : deltas) {
    auto iter = PickleIterator::WithData(as_byte_span(delta));
    DeserializeHistogramAndAddSamples(&iter);
  }
}

}  // namespace base
