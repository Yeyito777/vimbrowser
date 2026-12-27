#!/usr/bin/env python3
"""Exercise document, standalone and compiled XPath against the same XML nodes."""
import argparse

from engine_harness import launch, until


CHECKS = r"""(() => {
  const xml = new DOMParser().parseFromString(
      '<r xmlns:p="urn:items"><p:i>4</p:i><p:i>8</p:i></r>', 'application/xml');
  const root = xml.documentElement;
  const resolve = prefix => prefix === 'p' ? 'urn:items' : null;
  function check(condition, why) {
    if (!condition) throw new Error(why);
  }
  function throws(name, fn) {
    try { fn(); } catch (e) {
      if (e.name === name) return;
      throw e;
    }
    throw new Error('Expected ' + name);
  }
  for (const evaluator of [document, xml, new XPathEvaluator()]) {
    check(evaluator.createNSResolver(root) === root, 'resolver identity');
    const expr = evaluator.createExpression('sum(p:i)', resolve);
    const sum = expr.evaluate(root);
    check(sum.numberValue === 12, 'namespace or sum');
    check(expr.evaluate(root, XPathResult.STRING_TYPE, sum).stringValue === '12',
          'result conversion');
    check(evaluator.evaluate('string($unknown)', root).stringValue === '',
          'unbound variable');
    const ordered = evaluator.evaluate('./p:i', root, root,
                                       XPathResult.ORDERED_NODE_ITERATOR_TYPE);
    check(ordered.iterateNext() === root.firstChild, 'first child');
    root.appendChild(xml.createElement('other'));
    check(ordered.invalidIteratorState, 'mutation');
    throws('InvalidStateError', () => ordered.iterateNext());
    root.lastChild.remove();
    throws('NamespaceError', () => evaluator.createExpression('//x:i', resolve));
    throws('SyntaxError', () => evaluator.createExpression('1+'));
    const fragment = xml.createDocumentFragment();
    throws('NotSupportedError', () => evaluator.evaluate('.', fragment));
    throws('NotSupportedError', () => expr.evaluate(fragment));
    check(expr.evaluate(root).numberValue === 12, 'reuse after exception');
  }
  throws('TypeError', () => XPathEvaluator.prototype.evaluate.call({}, '.', root));
  return true;
})()"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    args = parser.parse_args()
    with launch(args.binary, url="about:blank") as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "document.readyState === 'complete'"), "page load")
        if browser.js(tab, CHECKS) is not True:
            raise RuntimeError("XPath checks did not complete")
    print("XPath checks passed.")


if __name__ == "__main__":
    main()
