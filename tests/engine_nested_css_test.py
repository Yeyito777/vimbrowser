#!/usr/bin/env python3
"""Check that declarations after and inside nested CSS rules apply.

python3 tests/engine_nested_css_test.py build-source/Release/vimbrowser

Such declarations are rules of their own, also when they stand directly in a
conditional rule within a style rule. They were once parsed and never matched,
which also broke the built-in style of <progress> and color inputs.
"""
import argparse
import json

from engine_harness import launch, until

# Each style must give #x a z-index of 1.
CASES = {
    "after a nested rule": "#x { z-index: 2; & i { color: red } z-index: 1 }",
    "after a nested rule for itself": "#x { &.c { z-index: 2 } z-index: 2 } #x.c { & i { color: red } z-index: 1 }",
    "@media": "#x { z-index: 2; @media (min-width: 1px) { z-index: 1 } }",
    "after @media": "#x { @media (min-width: 1px) { z-index: 2 } z-index: 1 }",
    "@media that does not match": "#x { z-index: 1; @media (max-width: 1px) { z-index: 2 } }",
    "@supports": "#x { z-index: 2; @supports (display: block) { z-index: 1 } }",
    "@container size": "#x { z-index: 2; @container (width > 100px) { z-index: 1 } }",
    "@container style": "#x { z-index: 2; @container style(--a: b) { z-index: 1 } }",
    "@container name": "#x { z-index: 2; @container box (width > 100px) { z-index: 1 } }",
    "@container that does not match": "#x { z-index: 1; @container (width > 900px) { z-index: 2 } }",
    "@layer": "#x { @layer one { z-index: 2 } @layer two { z-index: 1 } }",
    "outside of @layer": "#x { z-index: 1; @layer one { z-index: 2 } }",
    "@starting-style": "#x { z-index: 1; @starting-style { z-index: 2 } }",
    "@scope": "@scope (#x) { z-index: 1 }",
    "@scope in a style rule": "#box { @scope (& #x) { z-index: 1 } }",
    "after a rule in @scope": "@scope (#x) { i { color: red } z-index: 1 }",
    "a group in a group": "#x { @media all { z-index: 2; @supports (color: red) { z-index: 1 } } }",
    "a nested rule in a group": "#box { @media all { #x { z-index: 2; & i { color: red } z-index: 1 } } }",
    "specificity of the list": "#x, .none { z-index: 2; @media all { z-index: 1 } } .c { @media all { z-index: 3 } }",
    "pseudo-element": "#x { z-index: 1 } #x::before { content: 'a'; z-index: 2; @media all { z-index: 5 } }",
}
# The built-in style of these stands in conditional rules.
BUILT_IN = {
    "progress": ["<progress id=e></progress>", "[s.inlineSize, s.blockSize].join()", "160px,16px"],
    "color input": ["<input type=color id=e>", "[s.inlineSize, s.blockSize, s.borderTopWidth].join()", "50px,27px,1px"],
}
SCRIPT = r"""((cases, builtIn) => {
const bad = [], sheet = document.head.appendChild(document.createElement('style'));
document.body.innerHTML = '<div id=box style="container:box/size;--a:b;width:300px;height:50px;overflow:auto"><p id=x class=c style="position:relative;height:200px"><i>text</i></p></div><main></main>';
const value = () => getComputedStyle(document.getElementById('x')).zIndex;
for (const [name, css] of Object.entries(cases)) {
  sheet.textContent = css;
  if (value() != '1') bad.push([name, value()]);
}
sheet.textContent = cases['pseudo-element'];
const before = getComputedStyle(document.getElementById('x'), '::before').zIndex; if (before != '5') bad.push(['in ::before', before]);
sheet.textContent = '#x { & i { color: red } z-index: 4 }'; value();
const inner = sheet.sheet.cssRules[0].cssRules; if (inner.length != 2 || inner[1].constructor.name != 'CSSNestedDeclarations') bad.push(['rules', inner.length]);
else { inner[1].style.zIndex = '1'; if (value() != '1') bad.push(['changed by script', value()]); }
const main = document.querySelector('main');
for (const [name, [html, read, want]] of Object.entries(builtIn)) {
  main.innerHTML = html; const s = getComputedStyle(document.getElementById('e')), got = new Function('s', 'return ' + read)(s);
  if (got != want) bad.push([name, got]);
}
return JSON.stringify(bad); })"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    args = parser.parse_args()
    with launch(args.binary, url="data:text/html,<!doctype html><title>nested</title><body>") as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "document.title") == "nested", "the page")
        bad = json.loads(browser.js(tab, f"{SCRIPT}({json.dumps(CASES)}, {json.dumps(BUILT_IN)})"))
    assert not bad, bad
    print(f"ok: {len(CASES) + 2} nested rules and {len(BUILT_IN)} built-in styles apply")


if __name__ == "__main__":
    main()
