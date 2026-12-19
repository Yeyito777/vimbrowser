// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_LOADER_ANCHOR_ELEMENT_INTERACTION_TRACKER_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_LOADER_ANCHOR_ELEMENT_INTERACTION_TRACKER_H_

#include "base/feature_list.h"
#include "base/time/time.h"
#include "third_party/blink/public/mojom/preloading/anchor_element_interaction_host.mojom-blink.h"
#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/mojo/heap_mojo_remote.h"
#include "third_party/blink/renderer/platform/supplementable.h"
#include "third_party/blink/renderer/platform/timer.h"
#include "third_party/blink/renderer/platform/weborigin/kurl.h"
#include "third_party/blink/renderer/platform/weborigin/kurl_hash.h"
#include "third_party/blink/renderer/platform/wtf/hash_map.h"

namespace blink {

class Document;
class EventTarget;
class PointerEvent;

CORE_EXPORT BASE_DECLARE_FEATURE(kPreloadingNoSamePageFragmentAnchorTracking);

// Bind the document's preloading interface on the first eligible interaction.
// No state is needed for documents whose links the user never touches.
class BLINK_EXPORT AnchorElementInteractionTracker final
    : public GarbageCollected<AnchorElementInteractionTracker>,
      public Supplement<Document> {
 public:
  static const char kSupplementName[];
  static void OnPointerEvent(Document&, EventTarget&, const PointerEvent&);

  explicit AnchorElementInteractionTracker(Document&);
  void Trace(Visitor*) const override;

 private:
  void StartHover(const KURL&);
  void HoverTimerFired(TimerBase*);

  struct Hover {
    base::TimeTicks eager;
    base::TimeTicks moderate;
  };

  HeapMojoRemote<mojom::blink::AnchorElementInteractionHost> interaction_host_;
  HeapTaskRunnerTimer<AnchorElementInteractionTracker> hover_timer_;
  HashMap<KURL, Hover> pending_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_LOADER_ANCHOR_ELEMENT_INTERACTION_TRACKER_H_
