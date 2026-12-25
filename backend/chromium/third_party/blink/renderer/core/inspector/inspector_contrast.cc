// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/inspector/inspector_contrast.h"

#include "base/trace_event/trace_event.h"
#include "third_party/blink/renderer/core/css/css_color.h"
#include "third_party/blink/renderer/core/css/css_computed_style_declaration.h"
#include "third_party/blink/renderer/core/css/css_gradient_value.h"
#include "third_party/blink/renderer/core/css/properties/computed_style_utils.h"
#include "third_party/blink/renderer/core/css/properties/longhands.h"
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/core/dom/flat_tree_traversal.h"
#include "third_party/blink/renderer/core/dom/node.h"
#include "third_party/blink/renderer/core/dom/text.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/html/canvas/html_canvas_element.h"
#include "third_party/blink/renderer/core/html/html_embed_element.h"
#include "third_party/blink/renderer/core/html/html_image_element.h"
#include "third_party/blink/renderer/core/html/html_object_element.h"
#include "third_party/blink/renderer/core/html/html_picture_element.h"
#include "third_party/blink/renderer/core/html/media/html_video_element.h"
#include "third_party/blink/renderer/core/inspector/inspector_dom_agent.h"
#include "third_party/blink/renderer/core/inspector/inspector_dom_snapshot_agent.h"
#include "third_party/blink/renderer/core/layout/geometry/physical_rect.h"
#include "third_party/blink/renderer/core/layout/layout_view.h"
#include "third_party/blink/renderer/core/style/style_generated_image.h"
#include "third_party/blink/renderer/platform/wtf/text/string_to_number.h"
#include "ui/gfx/color_utils.h"

namespace blink {

namespace {

bool NodeIsElementWithLayoutObject(Node* node) {
  if (auto* element = DynamicTo<Element>(node)) {
    if (element->GetLayoutObject())
      return true;
  }
  return false;
}

// Blends the colors from the given gradient with the existing colors.
void BlendWithColorsFromGradient(cssvalue::CSSGradientValue* gradient,
                                 Vector<Color>& colors,
                                 bool& found_non_transparent_color,
                                 bool& found_opaque_color,
                                 const LayoutObject& layout_object) {
  const Document& document = layout_object.GetDocument();
  const ComputedStyle& style = layout_object.StyleRef();

  Vector<Color> stop_colors = gradient->GetStopColors(document, style);
  if (colors.empty()) {
    colors.append_range(stop_colors);
  } else {
    if (colors.size() > 1) {
      // Gradient on gradient is too complicated, bail out.
      colors.clear();
      return;
    }

    Color existing_color = colors.front();
    colors.clear();
    for (auto stop_color : stop_colors) {
      found_non_transparent_color =
          found_non_transparent_color || !stop_color.IsFullyTransparent();
      colors.push_back(existing_color.Blend(stop_color));
    }
  }
  found_opaque_color =
      found_opaque_color || gradient->KnownToBeOpaque(document, style);
}

// Gets the colors from an image style, if one exists and it is a gradient.
void AddColorsFromImageStyle(const ComputedStyle& style,
                             const LayoutObject& layout_object,
                             Vector<Color>& colors,
                             bool& found_opaque_color,
                             bool& found_non_transparent_color) {
  const FillLayer& background_layers = style.BackgroundLayers();
  if (!background_layers.AnyLayerHasImage())
    return;

  StyleImage* style_image = background_layers.GetImage();
  // hasImage() does not always indicate that this is non-null
  if (!style_image)
    return;

  if (!style_image->IsGeneratedImage()) {
    // Make no assertions about the colors in non-generated images
    colors.clear();
    found_opaque_color = false;
    return;
  }

  StyleGeneratedImage* gen_image = To<StyleGeneratedImage>(style_image);
  CSSValue* image_css = gen_image->CssValue();
  if (auto* gradient = DynamicTo<cssvalue::CSSGradientValue>(image_css)) {
    BlendWithColorsFromGradient(gradient, colors, found_non_transparent_color,
                                found_opaque_color, layout_object);
  }
}

PhysicalRect GetNodeRect(Node* node) {
  PhysicalRect rect = node->BoundingBox();
  Document* document = &node->GetDocument();
  while (!document->IsInMainFrame()) {
    HTMLFrameOwnerElement* owner_element = document->LocalOwner();
    if (!owner_element)
      break;
    rect.offset.left += owner_element->BoundingBox().offset.left;
    rect.offset.top += owner_element->BoundingBox().offset.top;
    document = &owner_element->GetDocument();
  }
  return rect;
}

}  // namespace

InspectorContrast::InspectorContrast(Document* document) {
  if (!document->IsInMainFrame()) {
    // If document is in a frame, use the top level document to collect nodes
    // for all frames.
    for (HTMLFrameOwnerElement* owner_element = document->LocalOwner();
         owner_element;
         owner_element = owner_element->GetDocument().LocalOwner()) {
      document = &owner_element->GetDocument();
    }
  }

  document_ = document;
}

void InspectorContrast::CollectNodesAndBuildRTreeIfNeeded() {
  TRACE_EVENT0("devtools.contrast",
               "InspectorContrast::CollectNodesAndBuildRTreeIfNeeded");

  if (rtree_built_)
    return;

  LocalFrame* frame = document_->GetFrame();
  if (!frame)
    return;
  LayoutView* layout_view = frame->ContentLayoutObject();
  if (!layout_view)
    return;

  if (!layout_view->GetFrameView()->UpdateAllLifecyclePhasesExceptPaint(
          DocumentUpdateReason::kInspector)) {
    return;
  }

  InspectorDOMAgent::CollectNodes(
      document_, INT_MAX, true, InspectorDOMAgent::IncludeWhitespaceEnum::NONE,
      BindRepeating(&NodeIsElementWithLayoutObject), &elements_);
  SortElementsByPaintOrder(elements_, document_);
  rtree_.Build(
      elements_.size(),
      [this](size_t index) {
        return ToPixelSnappedRect(
            GetNodeRect(elements_[static_cast<wtf_size_t>(index)]));
      },
      [this](size_t index) {
        return elements_[static_cast<wtf_size_t>(index)];
      });

  rtree_built_ = true;
}

TextInfo InspectorContrast::GetTextInfo(Element* element) {
  TextInfo info;
  auto* computed_style_info =
      MakeGarbageCollected<CSSComputedStyleDeclaration>(element, true);
  const CSSValue* font_size =
      computed_style_info->GetPropertyCSSValue(CSSPropertyID::kFontSize);
  if (font_size)
    info.font_size = font_size->CssText();
  const CSSValue* font_weight =
      computed_style_info->GetPropertyCSSValue(CSSPropertyID::kFontWeight);
  if (font_weight)
    info.font_weight = font_weight->CssText();
  return info;
}

Vector<Color> InspectorContrast::GetBackgroundColors(Element* element,
                                                     float* text_opacity) {
  Vector<Color> colors;
  // TODO: only support the single text child node here.
  // Follow up with a larger fix post-merge.
  auto* text_node = DynamicTo<Text>(element->firstChild());
  if (!text_node || element->firstChild()->nextSibling()) {
    return colors;
  }

  PhysicalRect content_bounds = GetNodeRect(text_node);
  LocalFrameView* view = text_node->GetDocument().View();
  if (!view)
    return colors;

  // Start with the "default" page color (typically white).
  colors.push_back(view->BaseBackgroundColor());

  GetColorsFromRect(content_bounds, text_node->GetDocument(), element, colors,
                    text_opacity);

  return colors;
}

// Get the elements which overlap the given rectangle.
HeapVector<Member<Node>> InspectorContrast::ElementsFromRect(
    const PhysicalRect& rect,
    Document& document) {
  CollectNodesAndBuildRTreeIfNeeded();
  HeapVector<Member<Node>> overlapping_elements;
  rtree_.Search(ToPixelSnappedRect(rect),
                [&overlapping_elements](const Member<Node>& payload,
                                        const gfx::Rect& rect) {
                  overlapping_elements.push_back(payload);
                });
  return overlapping_elements;
}

bool InspectorContrast::GetColorsFromRect(PhysicalRect rect,
                                          Document& document,
                                          Element* top_element,
                                          Vector<Color>& colors,
                                          float* text_opacity) {
  HeapVector<Member<Node>> elements_under_rect =
      ElementsFromRect(rect, document);

  bool found_opaque_color = false;
  bool found_top_element = false;

  *text_opacity = 1.0f;

  for (const Member<Node>& node : elements_under_rect) {
    if (found_top_element) {
      break;
    }
    const Element* element = To<Element>(node.Get());
    if (element == top_element)
      found_top_element = true;

    const LayoutObject* layout_object = element->GetLayoutObject();

    if (IsA<HTMLCanvasElement>(element) || IsA<HTMLEmbedElement>(element) ||
        IsA<HTMLImageElement>(element) || IsA<HTMLObjectElement>(element) ||
        IsA<HTMLPictureElement>(element) || element->IsSVGElement() ||
        IsA<HTMLVideoElement>(element)) {
      colors.clear();
      found_opaque_color = false;
      continue;
    }

    const ComputedStyle* style = layout_object->Style();
    if (!style)
      continue;

    // If background elements are hidden, ignore their background colors.
    if (element != top_element && style->Visibility() == EVisibility::kHidden) {
      continue;
    }

    Color background_color =
        style->VisitedDependentColor(GetCSSPropertyBackgroundColor());

    // Opacity applies to the entire element so mix it with the alpha channel.
    if (style->HasOpacity()) {
      background_color.SetAlpha(background_color.Alpha() * style->Opacity());
      // If the background element is the ancestor of the top element or is the
      // top element, the opacity affects the text color of the top element.
      if (element == top_element ||
          FlatTreeTraversal::IsDescendantOf(*top_element, *element)) {
        *text_opacity *= style->Opacity();
      }
    }

    bool found_non_transparent_color = false;
    if (!background_color.IsFullyTransparent()) {
      found_non_transparent_color = true;
      if (!background_color.IsOpaque()) {
        if (colors.empty()) {
          colors.push_back(background_color);
        } else {
          for (auto& color : colors)
            color = color.Blend(background_color);
        }
      } else {
        colors.clear();
        colors.push_back(background_color);
        found_opaque_color = true;
      }
    }

    AddColorsFromImageStyle(*style, *layout_object, colors, found_opaque_color,
                            found_non_transparent_color);

    bool contains = found_top_element || GetNodeRect(node).Contains(rect);
    if (!contains && found_non_transparent_color) {
      // Only return colors if some opaque element covers up this one.
      colors.clear();
      found_opaque_color = false;
    }
  }
  return found_opaque_color;
}

// Sorts unsorted_elements in place, first painted go first.
void InspectorContrast::SortElementsByPaintOrder(
    HeapVector<Member<Node>>& unsorted_elements,
    Document* document) {
  InspectorDOMSnapshotAgent::PaintOrderMap* paint_layer_tree =
      InspectorDOMSnapshotAgent::BuildPaintLayerTree(document);

  std::stable_sort(
      unsorted_elements.begin(), unsorted_elements.end(),
      [&paint_layer_tree = paint_layer_tree](Node* a, Node* b) {
        const LayoutObject* a_layout = To<Element>(a)->GetLayoutObject();
        const LayoutObject* b_layout = To<Element>(b)->GetLayoutObject();
        int a_order = 0;
        int b_order = 0;

        auto a_item = paint_layer_tree->find(a_layout->PaintingLayer());
        if (a_item != paint_layer_tree->end())
          a_order = a_item->value;

        auto b_item = paint_layer_tree->find(b_layout->PaintingLayer());
        if (b_item != paint_layer_tree->end())
          b_order = b_item->value;

        return a_order < b_order;
      });
}

}  // namespace blink
