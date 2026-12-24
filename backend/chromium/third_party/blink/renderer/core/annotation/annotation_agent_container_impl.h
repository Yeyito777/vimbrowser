// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_ANNOTATION_ANNOTATION_AGENT_CONTAINER_IMPL_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_ANNOTATION_ANNOTATION_AGENT_CONTAINER_IMPL_H_

#include "base/types/pass_key.h"
#include "third_party/blink/public/mojom/annotation/annotation.mojom-blink-forward.h"
#include "third_party/blink/public/mojom/annotation/annotation.mojom-blink.h"
#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_set.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_vector.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/heap/member.h"
#include "third_party/blink/renderer/platform/supplementable.h"

namespace blink {

class AnnotationAgentImpl;
class AnnotationSelector;
class LocalFrame;

// This class provides a per-Document container for AnnotationAgents. It is
// used primarily as an entrypoint to allow clients to create an
// AnnotationAgent in a particular document.
//
// The container is created lazily on demand.
class CORE_EXPORT AnnotationAgentContainerImpl final
    : public GarbageCollected<AnnotationAgentContainerImpl>,
      public Supplement<Document> {
 public:
  using PassKey = base::PassKey<AnnotationAgentContainerImpl>;

  static const char kSupplementName[];

  class Observer : public GarbageCollectedMixin {
   public:
    virtual void WillPerformAttach() {}
  };

  void AddObserver(Observer* observer);
  void RemoveObserver(Observer* observer);

  // Static getter for the container for the given document. Will instantiate a
  // container if the document doesn't yet have one. This can return nullptr if
  // requested from an inactive or detached document.
  static AnnotationAgentContainerImpl* CreateIfNeeded(Document&);

  // Same as above but won't create an instance if one isn't already present on
  // the Document.
  static AnnotationAgentContainerImpl* FromIfExists(Document&);

  // Only instantiated using static From method.
  explicit AnnotationAgentContainerImpl(Document&, PassKey);
  ~AnnotationAgentContainerImpl() = default;

  // Not copyable or movable
  AnnotationAgentContainerImpl(const AnnotationAgentContainerImpl&) = delete;
  AnnotationAgentContainerImpl& operator=(const AnnotationAgentContainerImpl&) =
      delete;

  void Trace(Visitor* visitor) const override;

  // Calls Attach() on any agent that needs an attachment. Must be called in a
  // clean lifecycle state.
  void PerformInitialAttachments();

  // Creates an agent in this container.
  AnnotationAgentImpl* CreateAgent(mojom::blink::AnnotationType type,
                                   AnnotationSelector& selector);

  // Returns true if the document is in a clean state to run annotation
  // attachment. i.e. Parsing has finished and layout and style are clean.
  bool IsLifecycleCleanForAttachment() const;

 private:
  void ScheduleBeginMainFrame();

  Document& GetDocument() const;
  LocalFrame& GetFrame() const;

  HeapVector<Member<AnnotationAgentImpl>> agents_;

  HeapHashSet<Member<Observer>> observers_;

  bool page_has_been_visible_ = false;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_ANNOTATION_ANNOTATION_AGENT_CONTAINER_IMPL_H_
