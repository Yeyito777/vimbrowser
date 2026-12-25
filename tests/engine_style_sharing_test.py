#!/usr/bin/env python3
"""Check computed styles and text geometry that many elements may share.

Linux: python3 tests/engine_style_sharing_test.py build-ci/Release/vimbrowser

Give an earlier build with --control to compare every computed style with it
too, including the colours made by the page shader.

The engine starts sharing finished styles once a document has styled a few
dozen elements. Every case is repeated in a large document and compared with
one copy in a small frame, where nothing is shared. The layout part resizes the
large document through many widths and compares it to a frame laid out once.
"""
import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import io
import json
from threading import Thread
import urllib.parse

from PIL import Image

from engine_harness import MAC, launch, until

CSS = """
body { margin: 0; font: 14px/20px sans-serif; --gap: 3px; background: #fff }
.row { display: block; padding: var(--gap); color: inherit; border: 1px solid }
.warm { color: #a03010; --gap: 7px }
.cool { color: #1040a0; --gap: 5px; direction: rtl }
.grey { background: #ddd; width: 90px }
.blue { background: #3060d0; width: 90px }
.dark { background: #111 }
.move { transition: opacity 30s; opacity: 1 }
.pseudo:nth-child(odd)::before { content: "odd " attr(data-n) }
.pseudo:nth-child(even)::before { content: "even " attr(data-n) }
.wrap { display: contents }
.shadow { box-shadow: 1px 2px 3px rgba(200, 10, 10, .4); border-radius: 8px }
.fade { background: linear-gradient(currentcolor, transparent) }
a:visited { color: #808 }
.pick::selection { color: #123456; background: #fedcba }
.cool .pick::selection { background: #abcdef }
.item { display: list-item }
.item::marker { color: #c00 }
.tail::after { content: "tail"; color: #0a0 }
.near { position: relative; width: 200px; height: 60px }
.far { position: relative; width: 120px; height: 90px; padding: 6px }
.pin { position: absolute; right: 10%; width: 50%; height: 50%; margin: auto }
.shape { fill: currentcolor; stroke: #0a7; stroke-width: 2 }
svg { display: block }
.out { position: absolute; right: 4px; height: 50% }

.hue { background: #804040; color: #804040; border: 2px solid #00aa00; height: 100% }
.leaf { background: #408040; color: transparent }
.paper { background: #ddd; border: 1px solid transparent }
.tint { background: #804040 }
.small { width: 300px; height: 50px }
.large { width: 700px; height: 400px }
"""

STYLE_CASES = {
    "inherited colour": '<div class="warm"><p class="row">x</p></div>',
    "other inherited colour": '<div class="cool"><p class="row">x</p></div>',
    "variable on the element": '<p class="row" style="--gap:11px">x</p>',
    "grey on light": '<div><p class="row grey">x</p></div>',
    "grey on dark": '<div class="dark"><p class="row grey">x</p></div>',
    "grey on blue": '<div class="blue"><p class="row grey">x</p></div>',
    "chromatic background": '<p class="row blue">x</p>',
    "link": '<a class="row" href="/never-visited">x</a>',
    "visited link": '<a class="row" href="">x</a>',
    "pseudo-elements": '<div><p class="pseudo" data-n="1">x</p>'
                       '<p class="pseudo" data-n="2">x</p></div>',
    "display contents": '<div class="wrap warm"><span>x</span></div>',
    "nested equal": '<div class="row"><div class="row"><div class="row">x</div></div></div>',
    "shadow and radius": '<p class="shadow">x</p>',
    "gradient": '<div class="warm"><p class="fade">x</p></div>',
    "transition": '<p class="move">x</p>',
    "form control": '<input value="x"><button>x</button>',
    "inert": '<div inert><p class="row">x</p></div>',
    "selection": '<p class="row pick">x</p>',
    "selection by ancestor": '<div class="cool"><p class="row pick">x</p></div>',
    "marker": '<ul><li class="item">x</li><li class="item">y</li></ul>',
    "pseudo-element beside a plain sibling":
        '<div><p class="row">x</p><p class="row tail">x</p><p class="row">x</p></div>',
    # The same style resolves to other lengths in each containing block.
    "absolute": '<div class="near"><i class="pin">x</i></div>',
    "absolute in a larger box": '<div class="far"><i class="pin">x</i></div>',
    "svg": '<div class="warm"><svg width="80" height="30"><g class="shape"><rect width="9" '
           'height="9"/><rect width="9" height="9" fill="#00f"/><text y="20">x<tspan>y</tspan>'
           '</text></g></svg></div>',
    "svg with another colour": '<div class="cool"><svg width="80" height="30"><g class="shape">'
                               '<rect width="9" height="9"/><text y="20">x</text></g></svg></div>',
}

WORDS = "Layout keeps words together until a narrow column wraps 日本語 مرحبا them. "

LAYOUT_CASES = {
    "grid": '<div style="display:grid;grid-template-columns:1fr 2fr;gap:4px">'
            f'<div>{WORDS * 2}</div><div>{WORDS}</div></div>',
    "nested grid in flex": '<div style="display:flex"><div style="flex:1;display:grid">'
                           f'<p>{WORDS}</p></div><div style="flex:2">{WORDS * 2}</div></div>',
    "column flex": '<div style="display:flex;flex-direction:column">'
                   f'<div>{WORDS}</div><div style="align-self:center">{WORDS}</div></div>',
    "inline block": f'<div>{WORDS}<span style="display:inline-block;width:50%">{WORDS}'
                    f'</span>{WORDS}</div>',
    "table": f'<table><tr><td>{WORDS}</td><td style="height:100%"><div style="height:50%">'
             f'{WORDS}</div></td></tr></table>',
    "subgrid": '<div style="display:grid;grid-template-columns:auto 1fr"><div style='
               '"display:grid;grid-column:span 2;grid-template-columns:subgrid">'
               f'<div>{WORDS}</div><div>{WORDS}</div></div></div>',
    # The anonymous block around the first text places the absolute child.
    "split inline": '<div style="display:flex;flex-direction:column"><div>'
                    f'{WORDS}<span style="position:relative">{WORDS}<div>block</div>'
                    '<i style="position:absolute;top:0;left:0">abs</i>tail</span></div></div>',
    "hyphen and break": '<div style="display:grid;grid-template-columns:repeat(3,1fr)">'
                        '<div>extra&shy;ordinary&shy;ness</div>'
                        '<div style="overflow-wrap:anywhere">Unbreakablelongword</div>'
                        '<div style="text-align:justify">' + WORDS + '</div></div>',
    # Layout shares the string of a block with one text, unless it is altered.
    "whole text": f'<p>{WORDS.strip()}</p><p><b>{WORDS.strip()}</b></p><p>  {WORDS}\n</p>'
                  f'<p style="text-transform:uppercase">stra&szlig;e {WORDS.strip()}</p>'
                  '<p style="-webkit-text-security:disc">narrow secret</p>'
                  '<pre style="white-space:pre-wrap">narrow\n  tab\there\n</pre>'
                  '<p dir="rtl">narrow (a) one</p><p style="direction:rtl">narrow (b) two</p>',
    "absolute switch": '<div style="position:relative;display:grid;height:120px">'
                       f'<div class="flip">{WORDS}</div><div class="flip">{WORDS}'
                       '<div style="height:50%">half</div></div></div>',
    "absolute in inline": f'<div>{WORDS}<span style="position:relative">{WORDS}'
                          '<i style="position:absolute;right:0;bottom:0;width:50%">abs</i>'
                          f'</span>{WORDS}</div>',
    "svg": '<svg viewBox="0 0 200 80" style="width:100%"><g transform="translate(3 4)">'
           '<rect width="50%" height="9"/><text x="90" y="30" text-anchor="middle">Drawn '
           '<tspan dy="8">label</tspan></text><foreignObject x="10" y="40" width="120" '
           f'height="40"><p>{WORDS}</p></foreignObject></g></svg>',
}

# Boxes measured at several widths. The flex and grid items, table cells and
# columns depend on the baselines, borders and overflow of earlier measurements.
EDGES = "border:2px solid;border-left-width:5px;padding:3px 7px 1px;margin:2px 6px"
RESIZE_CASES = {
    **{name: LAYOUT_CASES[name] for name in (
        "grid", "nested grid in flex", "column flex", "table", "subgrid", "split inline",
        "hyphen and break")},
    "flex baselines": '<div style="display:flex;align-items:baseline;flex-wrap:wrap">'
                      f'<div style="flex:1;font-size:22px;{EDGES}">{WORDS}</div>'
                      f'<div style="flex:1">{WORDS}</div><p style="flex:1">{WORDS}</p>'
                      f'<div style="flex:1;align-self:last baseline">{WORDS}</div></div>',
    "grid baselines": '<div style="display:grid;grid-template-columns:1fr auto minmax(0,1fr);'
                      f'align-items:baseline"><div style="{EDGES}">{WORDS}</div>'
                      f'<b style="font-size:20px">wide</b><div>{WORDS}<ul><li>{WORDS}</li></ul>'
                      '</div></div>',
    "cell baselines": f'<table><tr style="vertical-align:baseline"><td style="{EDGES}">{WORDS}'
                      f'</td><td style="font-size:20px">{WORDS}</td><td><div>{WORDS}</div></td>'
                      '</tr><tr><td colspan="2" style="height:60px">tall</td><td rowspan="2">'
                      f'{WORDS}</td></tr></table>',
    # Cells count for the baseline of a row only if they have content.
    "empty and block cells": '<table><tr style="vertical-align:baseline">'
                             f'<td style="{EDGES};padding-bottom:30px"></td><td><p>{WORDS}</p>'
                             f'</td><td style="font-size:20px">{WORDS}</td><td><i style='
                             '"position:absolute">abs</i></td></tr></table>',
    "scrolling items": '<div style="display:grid;grid-template-columns:1fr 1fr">'
                       f'<div style="overflow:hidden;height:50px;{EDGES}">{WORDS * 2}</div>'
                       '<div style="overflow:scroll;height:50px"><p style="width:150%">'
                       f'{WORDS * 2}</p></div></div>',
    "columns": '<div style="columns:2;column-gap:10px"><div style="display:flex"><div style='
               f'"flex:1;{EDGES}">{WORDS * 2}</div><p style="flex:1">{WORDS}</p></div>'
               f'<div style="display:grid;grid-template-columns:1fr 1fr"><p>{WORDS}</p><div '
               f'style="break-inside:avoid">{WORDS}</div></div><table><tr><td>{WORDS}</td></tr>'
               '</table></div>',
    "flex in columns in flex": '<div style="display:flex"><div style="flex:1;columns:2">'
                               f'<div style="display:flex"><p>{WORDS * 2}</p></div>{WORDS}</div>'
                               '</div>',
    "vertical item": '<div style="display:flex;height:120px"><div style="writing-mode:'
                     f'vertical-rl;{EDGES}">{WORDS}</div><div style="flex:1">{WORDS}</div></div>',
}

# Shader colours that must not change, as (selector, property, off, on).
SHADER_HTML = (
    '<div class="small"><p class="hue" style="margin:0">x</p></div>'
    '<div class="large"><p class="hue" style="margin:0">x</p></div>'
    '<p class="leaf">x</p><p class="paper">x</p><p class="shadow">x</p>'
    '<div class="tint"><p class="paper">x</p></div><div class="dark"><p class="paper">x</p></div>')
SHADER_COLORS = [
    (".small .hue", "color", "rgb(128, 64, 64)", "rgb(232, 125, 125)"),
    (".small .hue", "background-color", "rgb(128, 64, 64)", "rgb(57, 19, 19)"),
    (".small .hue", "border-top-color", "rgb(0, 170, 0)", "rgb(29, 155, 240)"),
    (".leaf", "background-color", "rgb(64, 128, 64)", "rgb(19, 57, 19)"),
    (".leaf", "color", "rgba(0, 0, 0, 0)", "rgba(255, 255, 255, 0)"),
    (":scope > .paper", "background-color", "rgb(221, 221, 221)", "rgb(9, 13, 53)"),
    (":scope > .paper", "color", "rgb(0, 0, 0)", "rgb(255, 255, 255)"),
    (":scope > .paper", "border-top-color", "rgba(0, 0, 0, 0)", "rgba(0, 0, 0, 0)"),
    # Only a transparent or very dark parent makes a grey box stand out.
    (".dark > .paper", "background-color", "rgb(221, 221, 221)", "rgb(9, 13, 53)"),
    (".tint > .paper", "background-color", "rgb(221, 221, 221)", "rgb(0, 5, 15)"),
    (".small", "background-color", "rgba(0, 0, 0, 0)", "rgba(0, 5, 15, 0)"),
    (".shadow", "border-top-left-radius", "8px", "0px"),
    (".shadow", "box-shadow", "rgba(200, 10, 10, 0.4) 1px 2px 3px 0px",
     "rgba(9, 13, 53, 0.4) 1px 2px 3px 0px"),
    # The shader reads the size of the previous layout: chromatic when first
    # styled, then dark because the box is large.
    (".large .hue", "background-color", "rgb(128, 64, 64)",
     ["rgb(57, 19, 19)", "rgb(0, 5, 15)", "rgb(0, 5, 15)"]),
]

SCRIPT = r"""
const COPIES = 16;
const PSEUDOS = ['::before', '::after', '::first-line', '::selection', '::marker'];
const PSEUDO_VALUES = ['content', 'color', 'background-color', 'display', 'width', 'font-weight'];
// The first copies are styled before sharing starts, the last ones after it.
const sample = list => [list[0], list.at(-2), list.at(-1)];
function dump(root) {
  const view = root.ownerDocument.defaultView;
  return [root, ...root.querySelectorAll('*')].map(element =>
    ['', ...PSEUDOS].map(pseudo => {
      const style = view.getComputedStyle(element, pseudo || null);
      const values = {};
      for (const name of pseudo ? PSEUDO_VALUES : style)
        values[name] = style.getPropertyValue(name);
      values['--gap'] = style.getPropertyValue('--gap');
      return values;
    }));
}
function geometry(root) {
  const origin = root.getBoundingClientRect(), found = [];
  const add = rects => found.push([...rects].map(r =>
    [r.x - origin.x, r.y - origin.y, r.width, r.height]));
  const walker = root.ownerDocument.createTreeWalker(root);
  while (walker.nextNode()) {
    const node = walker.currentNode;
    if (node.nodeType === 1) { add(node.getClientRects()); continue; }
    const range = root.ownerDocument.createRange();
    range.selectNodeContents(node);
    add(range.getClientRects());
  }
  return found;
}
function difference(actual, expected, path = '') {
  // Far down the page, SVG positions have fewer bits left for the fraction.
  if (typeof expected === 'number' && Math.abs(actual - expected) < 1 / 64) return null;
  if (typeof expected !== 'object' || expected === null)
    return Object.is(actual, expected) ? null : `${path}: ${actual} != ${expected}`;
  for (const key of new Set([...Object.keys(expected), ...Object.keys(actual)])) {
    const result = difference(actual[key], expected[key], `${path}/${key}`);
    if (result) return result;
  }
  return null;
}
function box(doc, html, width) {
  const element = doc.createElement('section');
  element.style.width = width + 'px';
  element.innerHTML = html;
  doc.body.append(element);
  return element;
}
// A fresh frame styles too few elements to share anything.
function reference(html, width, css = '') {
  const frame = document.createElement('iframe');
  frame.style.cssText = `width:${innerWidth}px;height:${innerHeight}px;border:0;` +
                        'position:absolute;left:0;top:0;visibility:visible';
  document.documentElement.append(frame);
  const doc = frame.contentDocument;
  doc.open();
  doc.write(`<!doctype html><base href="${location.href}"><style>${CSS}${css}</style><body>`);
  doc.close();
  return {frame, root: box(doc, html, width)};
}
function compare(name, roots, html, read, width, css = '') {
  const {frame, root} = reference(html, width, css);
  const expected = read(root);
  frame.remove();
  const errors = [];
  roots.forEach((copy, index) => {
    const result = difference(read(copy), expected);
    if (result) errors.push(`${name}, copy ${index}: ${result}`);
  });
  return errors.slice(0, 2);
}
function styleBoxes() {
  const roots = {};
  // Interleave the cases, so that similar styles compete for the same entries.
  for (let i = 0; i < COPIES; ++i)
    for (const name in STYLE_CASES)
      (roots[name] ??= []).push(box(document, STYLE_CASES[name], 300));
  return roots;
}
// Every style of the last copies, to compare with another build.
let table;
function styleTable() {
  const roots = styleBoxes();
  table = {};
  for (const name in roots) table[name] = dump(roots[name].at(-1));
  for (const name in roots) roots[name].forEach(root => root.remove());
  return Object.keys(table);
}
function shaderChecks(on) {
  const errors = [], roots = [];
  for (let i = 0; i < COPIES; ++i) roots.push(box(document, SHADER_HTML, 800));
  const near = (actual, expected) => {
    // Colours made from HSL may round either way.
    const numbers = /[\d.]+/g, list = actual.match(numbers), wanted = expected.match(numbers);
    return actual.replace(numbers, '#') === expected.replace(numbers, '#') &&
        list.every((value, i) => Math.abs(value - wanted[i]) <= (wanted[i] > 1 ? 1 : 0));
  };
  ['', '1px', ''].forEach((spacing, round) => {
    document.body.style.letterSpacing = spacing;
    for (const [selector, property, off, shaded] of SHADER_COLORS) {
      const expected = !on ? off : Array.isArray(shaded) ? shaded[round] : shaded;
      roots.forEach((root, copy) => {
        const actual = getComputedStyle(root.querySelector(selector)).getPropertyValue(property);
        if (!near(actual, expected))
          errors.push(`round ${round}, copy ${copy}, ${selector} ${property}: ` +
                      `${actual} != ${expected}`);
      });
    }
    document.body.offsetHeight;
  });
  document.body.removeAttribute('style');
  roots.forEach(root => root.remove());
  return errors;
}
// In steps, because one call may take 10 s at most and a memory-checked build
// on a busy machine needs longer than that for all of them.
function* styleSteps() {
  const errors = [], roots = styleBoxes();
  const check = (label, css) => {
    for (const name in STYLE_CASES)
      errors.push(...compare(`${label}: ${name}`, sample(roots[name]), STYLE_CASES[name],
                             dump, 300, css));
  };
  check('initial');
  yield;
  // Changing one element must not reach the others that had the same style.
  const last = (name, selector = 'p') =>
      roots[name].slice(-2).map(root => root.querySelector(selector));
  const alone = (label, [changed, sibling], change, restore) => {
    const own = dump(changed), other = dump(sibling);
    change(changed);
    if (!difference(dump(changed), own)) errors.push(`${label} had no effect`);
    const reached = difference(dump(sibling), other);
    if (reached) errors.push(`${label} reached a sibling: ${reached}`);
    restore(changed);
    const left = difference(dump(changed), own);
    if (left) errors.push(`${label} was not undone: ${left}`);
  };
  const toggle = name => element => element.classList.toggle(name);
  const rows = last('inherited colour');
  alone('an inline change', rows,
        row => { row.style.color = '#a0f'; row.style.setProperty('--gap', '20px'); },
        row => row.removeAttribute('style'));
  alone('a new ::after', rows, toggle('tail'), toggle('tail'));
  alone('a new ::selection', rows, toggle('pick'), toggle('pick'));
  alone('leaving the flow', rows, toggle('pin'), toggle('pin'));
  alone('returning to the flow', last('absolute', '.pin'), toggle('pin'), toggle('pin'));
  alone('an SVG attribute', last('svg', 'rect'),
        rect => rect.setAttribute('fill', '#f80'), rect => rect.removeAttribute('fill'));
  check('after changing single elements');
  yield;
  const moving = last('transition');
  moving[0].style.opacity = '0';
  if (getComputedStyle(moving[0]).opacity <= 0) errors.push('the transition did not start');
  if (getComputedStyle(moving[1]).opacity !== '1') errors.push('a transition reached a sibling');
  moving[0].getAnimations().forEach(animation => animation.cancel());
  moving[0].removeAttribute('style');
  moving[0].getAnimations().forEach(animation => animation.cancel());
  // These rules arrive once the styles are already shared. First-line styles
  // also depend on the ancestors, and stop sharing for the whole document.
  const sheets = [];
  let late = '';
  for (const rule of ['section:has(> .cool) { font-weight: 700 }',
                      '.dark .row::before { content: "late" }',
                      '.warm::first-line { color: #0a0 }']) {
    late += rule;
    document.head.insertAdjacentHTML('beforeend', `<style>${rule}</style>`);
    sheets.push(document.head.lastChild);
    check(`after ${rule}`, late);
    yield;
  }
  sheets.forEach(sheet => sheet.remove());
  for (const name in roots) roots[name].forEach(root => root.remove());
  return errors;
}
let styleRun;
function styleChecks() {
  styleRun ??= styleSteps();
  const {done, value} = styleRun.next();
  return done ? value : null;
}
// The bold text gets the size it already has, then loses it again. That only shows
// on the first line, which Blink detects by comparing first-line styles. Stock
// Blink misses the second change, so builds before the fix fail "restored".
// Sharing has to end when the rule arrives, and may start again in round 2.
function firstLineChecks() {
  const errors = [];
  const plain = '<div class="lead"><p class="row">A first line <b>with bold <i>and slanted</i> ' +
      'words</b> that wraps <b>over several lines</b> of the paragraph.</p></div>';
  const sized = plain.replaceAll('<b>', '<b style="font-size:14px">');
  const rule = '.lead::first-line { font-size: 22px }';
  for (const round of [1, 2]) {
    const roots = [];
    for (let i = 0; i < 40; ++i) roots.push(box(document, plain, 260));
    const check = (label, html, css) => errors.push(...compare(
        `round ${round}, ${label}`, sample(roots), html, geometry, 260, css));
    check('no rule', plain, '');
    document.head.insertAdjacentHTML('beforeend', `<style>${rule}</style>`);
    const sheet = document.head.lastChild;
    check('first-line rule', plain, rule);
    const bold = roots.flatMap(root => [...root.querySelectorAll('b')]);
    for (const element of bold) element.style.fontSize = '14px';
    check('sized bold text', sized, rule);
    for (const element of bold) element.removeAttribute('style');
    check('bold text restored', plain, rule);
    // The same with a colour change, which alone needs no layout.
    for (const element of bold) element.style.cssText = 'font-size:14px;color:#a00';
    document.body.offsetHeight;
    for (const element of bold) element.removeAttribute('style');
    check('bold red text restored', plain, rule);
    for (const root of roots) root.querySelector('i').style.fontSize = '14px';
    document.body.offsetHeight;
    for (const root of roots) root.querySelector('i').removeAttribute('style');
    check('slanted text restored', plain, rule);
    roots.forEach(root => root.remove());
    sheet.remove();
  }
  return errors;
}
// Measured boxes keep results for up to 8 sizes. Go through |count| widths again
// and again, so that they are reused, with a collection now and then.
const WIDTHS = [400, 180, 320, 240, 360, 210, 290, 150];
const scrolling = root => ({
  boxes: geometry(root),
  scroll: [...root.querySelectorAll('*')].map(e => [e.scrollWidth, e.scrollHeight]),
});
const expectedAt = {};
function resizeChecks(count) {
  const errors = [], roots = {};
  for (let i = 0; i < 2; ++i)
    for (const name in RESIZE_CASES)
      (roots[name] ??= []).push(box(document, RESIZE_CASES[name], 500));
  const all = Object.values(roots).flat();
  for (let cycle = 0; cycle < 4; ++cycle) {
    for (const width of WIDTHS.slice(0, count)) {
      for (const root of all) root.style.width = width + 'px';
      document.body.offsetHeight;
      if (cycle === 1) gc();
      // The first and last passes check every width, the others only resize.
      if (cycle % 3) continue;
      for (const name in roots) {
        const expected = (expectedAt[width] ??= {})[name] ??= (() => {
          const {frame, root} = reference(RESIZE_CASES[name], width);
          const result = scrolling(root);
          frame.remove();
          return result;
        })();
        roots[name].forEach((root, copy) => {
          const result = difference(scrolling(root), expected);
          if (result)
            errors.push(`${name}, cycle ${cycle}, width ${width}, copy ${copy}: ${result}`);
        });
      }
    }
  }
  all.forEach(root => root.remove());
  return errors;
}
function layoutChecks() {
  const errors = [], roots = {};
  for (let i = 0; i < 3; ++i)
    for (const name in LAYOUT_CASES)
      (roots[name] ??= []).push(box(document, LAYOUT_CASES[name], 400));
  const all = Object.values(roots).flat();
  const resize = width => {
    for (const root of all) root.style.width = width + 'px';
    document.body.offsetHeight;
  };
  for (const width of [400, 380, 350, 310, 290, 260, 240, 220, 200, 180, 400, 260, 333]) resize(width);
  const check = (label, html) => {
    for (const name in LAYOUT_CASES)
      errors.push(...compare(`${label}: ${name}`, roots[name], html(LAYOUT_CASES[name]),
                             geometry, 333));
  };
  check('after resizing', html => html);
  const flips = document.querySelectorAll('.flip');
  const flipped = html => html.replaceAll('class="flip"', 'class="flip out"');
  for (const element of flips) element.classList.add('out');
  check('out of flow', flipped);
  resize(290);
  resize(333);
  check('out of flow after resizing', flipped);
  for (const element of flips) element.classList.remove('out');
  check('back in flow', html => html);
  // Edit text that older measurements were made for, then return to a width
  // they covered.
  for (const root of all) {
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
    while (walker.nextNode())
      walker.currentNode.data = walker.currentNode.data.replaceAll('narrow', 'very narrow');
  }
  resize(260);
  resize(333);
  check('after editing', html => html.replaceAll('narrow', 'very narrow'));
  all.forEach(root => root.remove());
  document.body.offsetHeight;
  return errors;
}
"""


def script_json(value):
    return json.dumps(value).replace("</", "<\\/")


@contextmanager
def serve():
    page = ("<!doctype html><meta charset=utf-8><title>styles</title>"
            f"<style>{CSS}</style><body><script>"
            f"const CSS={json.dumps(CSS)};"
            f"const STYLE_CASES={script_json(STYLE_CASES)};"
            f"const LAYOUT_CASES={script_json(LAYOUT_CASES)};"
            f"const RESIZE_CASES={script_json(RESIZE_CASES)};"
            f"const SHADER_HTML={script_json(SHADER_HTML)};"
            f"const SHADER_COLORS={script_json(SHADER_COLORS)};"
            f"{SCRIPT}</script>").encode()

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            found = self.path == "/"
            self.send_response(200 if found else 404)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(page) if found else 0))
            self.end_headers()
            if found:
                self.wfile.write(page)

        def log_message(self, *_):
            pass

    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    Thread(target=server.serve_forever, daemon=True).start()
    try:
        yield server.server_port
    finally:
        server.shutdown()


@contextmanager
def page(binary, shader, switches=()):
    with serve() as port, launch(binary, url=f"http://127.0.0.1:{port}/",
                                 switches=[f"--vimbrowser-shader={shader}",
                                           "--js-flags=--expose-gc", *switches]) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(
            tab, "document.readyState==='complete' && typeof layoutChecks==='function'"),
            "the test page")

        # A JSON string is not subject to the reply's array limits.
        yield lambda code: json.loads(browser.js(tab, f"JSON.stringify({code})"))


def first_line_animation(binary):
    """A transition that only paints must show on the first line as on the others,
    also in a box that inherits from the one in transition."""
    html = """<!doctype html><style>body { margin: 0; background: #fff; font: 60px sans-serif }
        p::first-line { color: #00f } b { background: inherit }
        span { background: #000; transition: background-color 1000s steps(2, start) }
        .lime { background: #0f0 }</style><p><span>one <b>two</b><br>three</span>"""
    with launch(binary, url="data:text/html," + urllib.parse.quote(html),
                switches=["--vimbrowser-shader=off"]) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "!!document.querySelector('span')"), "the page")

        def greens():
            data = base64.b64decode(browser.json("screenshot", tab)["data"])
            colors = Image.open(io.BytesIO(data)).convert("RGB").getcolors(1 << 24)
            green = [(n, g) for n, (r, g, b) in colors if g > 90 and r < g / 2 and b < g / 2]
            return [sum(n for n, g in green if low < g <= high)
                    for low, high in ((90, 180), (180, 255))]

        browser.js(tab, "document.body.offsetHeight; "
                        "document.querySelector('span').className = 'lime'; true")
        half, full = until(lambda: next((g for g in [greens()] if sum(g)), None), "green text")
        return [] if full * 50 < half else [f"{half} pixels half way, {full} at the end"]


def scrollbars(binary):
    """The engine paints scrollbars outside the page's styles. They must follow the
    shader from the first frame of a new profile, and when it is switched."""
    html = """<!doctype html><style>body { margin: 0; background: #0f0 }
        div { width: 200px; height: 200px; overflow: scroll; background: #fff }
        p { height: 5000px }</style><div><p></div>"""
    dark = (0, 5, 15)
    with launch(binary, url="data:text/html," + urllib.parse.quote(html),
                switches=["--vimbrowser-shader=off"]) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "!!document.querySelector('p')"), "the page")

        def track():
            data = base64.b64decode(browser.json("screenshot", tab)["data"])
            image = Image.open(io.BytesIO(data)).convert("RGB")
            # The page's green, also as a P3 display of macOS gives it: (117, 251, 76).
            r, g, b = image.getpixel((400, 400))
            shown = g > 240 and r < 140 and b < 100
            return shown, [image.getpixel((192, y)) for y in range(60, 180)]

        def is_dark(colors):
            return colors.count(dark) > len(colors) // 2

        _, first = until(lambda: next((t for t in [track()] if t[0]), None), "the first picture")
        # Not an exact match: P3 displays shift it a little.
        darkened = any(all(abs(x - y) < 8 for x, y in zip(c, dark)) for c in first)
        errors = [f"dark with the shader off: {first[-1]}"] if darkened else []
        # macOS draws its own scrollbars.
        if not MAC and not errors:
            browser.ipc("shader", "on")
            until(lambda: is_dark(track()[1]), "dark scrollbars")
            browser.ipc("shader", "off")
            until(lambda: dark not in track()[1], "light scrollbars")
        return errors


def compare_builds(control, evaluate):
    """Compare every computed style of the shared copies with another build."""
    errors = []
    names = evaluate("styleTable()")
    assert control("styleTable()") == names
    for name in names:
        key = json.dumps(name)
        for index in range(evaluate(f"table[{key}].length")):
            actual, expected = (run(f"table[{key}][{index}]") for run in (evaluate, control))
            for part, (new, old) in enumerate(zip(actual, expected)):
                errors += [f"{name}, element {index}, style {part}, {field}: "
                           f"{new.get(field)} != {old.get(field)}"
                           for field in sorted(new.keys() | old.keys())
                           if new.get(field) != old.get(field)]
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--control", help="an earlier build that must give the same styles")
    parser.add_argument("--no-sharing", action="store_true",
                        help="run the same checks with sharing off, to tell engine quirks apart")
    args = parser.parse_args()
    switches = ["--disable-features=VimbrowserStyleSharing"] if args.no_sharing else []

    def layout(evaluate):
        return {"layout": evaluate("layoutChecks()"),
                "resizing": sum((evaluate(f"resizeChecks({count})") for count in range(3, 9)), [])}

    def check(shader):
        if shader == "accessibility":
            # Accessibility objects refer to the lines of the current layout.
            with page(args.binary, "off",
                      [*switches, "--force-renderer-accessibility"]) as evaluate:
                return layout(evaluate)
        on = json.dumps(shader == "on")
        with page(args.binary, shader, switches) as evaluate:
            results = {"shader colours": evaluate(f"shaderChecks({on})")}
            if args.control:
                with page(args.control, shader) as control:
                    results["control colours"] = control(f"shaderChecks({on})")
                    results["control styles"] = compare_builds(control, evaluate)
            results |= layout(evaluate)
            # These add ::first-line rules, which end sharing, so they come last.
            while (errors := evaluate("styleChecks()")) is None:
                pass
            results["styles"] = errors
            results["first line"] = evaluate("firstLineChecks()")
        return results

    modes = ("off", "on", "accessibility")
    with ThreadPoolExecutor(3) as pool:
        outcomes = list(pool.map(check, modes))
    outcomes[0]["first line animation"] = first_line_animation(args.binary)
    outcomes[0]["scrollbars"] = scrollbars(args.binary)
    for shader, results in zip(modes, outcomes):
        errors = [f"{name}: {error}" for name, found in results.items() for error in found]
        mode = f"shader {shader}" if shader in ("off", "on") else shader
        assert not errors, f"{mode}, {len(errors)} errors:\n" + "\n".join(errors[:20])
        print(f"{mode}: {', '.join(results)} match", flush=True)


if __name__ == "__main__":
    main()
