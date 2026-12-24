commit 14a107581ba435ff072bed15e5ad8f53ab53c38e
Author: Yeyito <alinerob31@gmail.com>
Date:   Thu Dec 24 17:45:40 2026 -0500

    Blink CSS: apply declarations that come after a nested rule again
    
    fde922c8ee folded the @mixin code in RuleSet::AddChildRules and lost the
    branch for StyleRuleNestedDeclarations next to it. Declarations after a
    nested rule, or directly in @container, @media, @supports, @layer and @scope
    inside a style rule, were parsed but never matched. The UA stylesheet uses
    them for <progress>, <input type=color> and others too.
    
    The branch is the old one without the mixin arguments.
    
    Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>

diff --git a/backend/chromium/third_party/blink/renderer/core/css/rule_set.cc b/backend/chromium/third_party/blink/renderer/core/css/rule_set.cc
index b96a67f8af..2f95f84ad8 100644
--- a/backend/chromium/third_party/blink/renderer/core/css/rule_set.cc
+++ b/backend/chromium/third_party/blink/renderer/core/css/rule_set.cc
@@ -1049,6 +1049,10 @@ void RuleSet::AddChildRules(StyleRule* parent_rule,
       AddChildRules(parent_rule, starting_style_rule->ChildRules(), medium,
                     add_rule_flags | kRuleIsStartingStyle, container_query,
                     cascade_layer, style_scope);
+    } else if (auto* nested_declarations =
+                   DynamicTo<StyleRuleNestedDeclarations>(rule)) {
+      AddStyleRule(nested_declarations->InnerStyleRule(), parent_rule, medium,
+                   add_rule_flags, container_query, cascade_layer, style_scope);
     }
   }
 }
