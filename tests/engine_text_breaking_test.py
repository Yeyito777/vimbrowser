#!/usr/bin/env python3
"""Check where text wraps, for many scripts, font features and spacings.

Linux: python3 tests/engine_text_breaking_test.py build-ci/Release/vimbrowser

Give an earlier build with --control to also compare the position of every
character with it at every width.

Each text wraps at several widths. Lines must fit, and must not leave out a word
that fits when the same words are measured on one line. Justified lines must fill
the width and widen every space by the same amount. The narrowest width must be
that of the longest word. A paragraph that was resized or edited must end up
exactly like a new one.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import json
from pathlib import Path
import tempfile

from engine_harness import launch, until

PAGE = r"""<!doctype html><meta charset="utf-8"><style>
body { margin: 0 }
p, span { margin: 0; font: 16px/40px sans-serif }
span { position: absolute; top: 0; left: 0; white-space: nowrap }
.serif { font-family: serif }
.ligatures { font-family: serif; font-variant-ligatures: common-ligatures discretionary-ligatures }
.plain { font-variant-ligatures: none; font-kerning: none }
.kerning { font: 27px/40px serif; font-kerning: normal }
.wide { letter-spacing: 1.37px; word-spacing: 5.3px }
.tight { letter-spacing: -.41px; word-spacing: -1.1px }
.backwards { letter-spacing: -9px }
.caps { font-variant-caps: small-caps }
.rtl { direction: rtl }
.justify { text-align: justify }
.anywhere { overflow-wrap: anywhere }
.pre { white-space: pre-wrap; tab-size: 4 }
.japanese { text-autospace: normal; text-spacing-trim: normal }
</style><main></main><script>
const main = document.querySelector('main');
const latin = 'An AVATAR in the official office filed five different waffle recipes. ' +
    'To Yvonne, Ty. Wrote "WAVE" for Tom; LTA Yo fjord affluent stiff flight. ';
const hebrew = 'שלום עולם זהו טקסט ארוך שנשבר לשורות רבות כדי לבדוק מיקום ';
const points = 'שָׁלוֹם לְכֻלָּם בְּרֵאשִׁית בָּרָא אֱלֹהִים אֵת הַשָּׁמַיִם ';
const arabic = 'مرحبا بالعالم هذا نص طويل يلتف على عدة أسطر لاختبار المواضع والسلام ';
const vowels = 'فِهْرِسٌ مُحَدَّثٌ لِلمُسْتَنَدَاتِ الجَدِيدَةِ وَالقَدِيمَةِ ';
const accents = 'Résumé café naïve coöperation Zürich Ångström Đặng Việt Nam façade ';
// words: only spaces allow a break, so that the longest word is the narrowest width.
const CASES = {
  'latin': {text: latin.repeat(3), words: true},
  'short': {text: 'office fig', words: true},
  'one letter words': {text: 'i a f i '.repeat(20).trim(), words: true},
  'long': {text: latin.repeat(24), style: 'serif', words: true},
  'ligatures': {text: 'office affluent fi ffi ffl waffle stiff fjord '.repeat(6),
                style: 'ligatures', words: true},
  'no ligatures or kerning': {text: latin.repeat(3), style: 'plain', words: true},
  'kerning': {text: 'AVATAR To Ty Wave LTA PA. Yo VA WAVE Tomato '.repeat(5),
              style: 'kerning', words: true},
  'wide spacing': {text: latin.repeat(3), style: 'wide', words: true},
  'tight spacing': {text: latin.repeat(3), style: 'tight', words: true},
  // Characters move backwards here, so lines have no simple rule.
  'overlapping letters': {text: latin.repeat(3), style: 'backwards', free: true},
  'small capitals': {text: latin.repeat(3), style: 'caps', words: true},
  'accents': {text: accents.repeat(4), words: true},
  'combining accents': {text: accents.normalize('NFD').repeat(4), words: true},
  'stacked accents': {text: 'a\u0323\u0304\u0301 que\u0301bec o\u0308\u0332 x\u0336y '.repeat(12)},
  'hebrew': {text: hebrew.repeat(4), style: 'rtl', words: true},
  'hebrew points': {text: points.repeat(4), style: 'rtl'},
  'arabic': {text: arabic.repeat(4), style: 'rtl', words: true},
  'arabic vowels': {text: vowels.repeat(4), style: 'rtl'},
  'hebrew in a left-to-right block': {text: hebrew.repeat(4)},
  'latin in a right-to-left block': {text: latin.repeat(3), style: 'rtl'},
  'mixed directions': {text: ('The word שלום means peace and مرحبا means hello, ' +
                              'see page 12 of 34. ').repeat(4)},
  'emoji': {text: 'plan 🌱 done 👍🏽 family 👨‍👩‍👦 flag 🇨🇦 heart ❤️ keys 1️⃣ end '.repeat(5)},
  'emoji only': {text: '🌱🙂👨‍👩‍👦🇨🇦👍🏽'.repeat(12)},
  'japanese': {text: '東京2日office界「海景」A1。こんにちは、世界（テスト）です。'.repeat(5),
               style: 'japanese'},
  'devanagari': {text: 'नमस्ते भारत क्षत्रिय विद्यार्थी हिन्दी में लिखा हुआ पाठ '.repeat(4)},
  'cyrillic and greek': {text: 'Текущие согласования Ελληνικά κείμενα μαζί '.repeat(5),
                         words: true},
  'soft hyphens': {text: 'co\u00adop\u00ader\u00ada\u00adtion of\u00adfice '.repeat(9), free: true},
  'tabs': {text: 'foo\tbar\tffi\n  two  spaces\toffice '.repeat(7), style: 'pre', free: true},
  'justified': {text: latin.repeat(3), style: 'justify', words: true},
  'break anywhere': {text: 'officeAVATARwaffle'.repeat(14), style: 'anywhere'},
};
const INSERTED = 'fi שׁ e\u0301 ';
const WIDTHS = [43, 71, 104, 157.5, 233, 341, 512.25];

function paragraph(name, width) {
  const p = document.createElement('p');
  p.className = CASES[name].style || '';
  p.style.width = typeof width === 'number' ? width + 'px' : width;
  p.textContent = CASES[name].text.trim();
  return p;
}
// The left, right and line of each character that has a box, by offset.
function characters(p) {
  const text = p.firstChild, range = new Range(), box = p.getBoundingClientRect();
  const result = [];
  for (let i = 0; i < text.length; ++i) {
    range.setStart(text, i);
    range.setEnd(text, i + 1);
    const r = range.getClientRects()[0];
    result.push(r ? [r.left - box.left, r.right - box.left,
                     Math.floor((r.top + r.height / 2 - box.top) / 40)] : null);
  }
  return result;
}
// The widths that pieces of text have on one line.
function measure(name, pieces) {
  const spans = pieces.map(piece => {
    const span = document.createElement('span');
    span.className = CASES[name].style || '';
    span.textContent = piece;
    return span;
  });
  const box = document.createElement('div');
  box.append(...spans);
  main.append(box);
  const widths = spans.map(span => span.getBoundingClientRect().width);
  box.remove();
  return widths;
}
function lines(text, positions) {
  const result = [];
  positions.forEach((position, i) => {
    if (!position || /\s/.test(text[i])) return;
    const [left, right, index] = position;
    const line = result[index] ||= {start: i, end: i, left, right};
    line.start = Math.min(line.start, i);
    line.end = Math.max(line.end, i);
    line.left = Math.min(line.left, left);
    line.right = Math.max(line.right, right);
  });
  return result.filter(Boolean);
}
function checkLines(name, width, text, positions, ragged) {
  const errors = [], pieces = [];
  const found = lines(text, positions);
  found.forEach((line, i) => {
    const content = text.slice(line.start, line.end + 1);
    if ((content.includes(' ') || CASES[name].style === 'anywhere') &&
        line.right - line.left > width + .5)
      errors.push(`${width}px: line ${i} is ${line.right - line.left}px wide: ${content}`);
    const next = found[i + 1];
    if (CASES[name].style === 'justify' && next && content.includes(' ')) {
      // Kerning gives the spaces different widths of their own.
      const added = [];
      for (let k = line.start; k < line.end; ++k) {
        if (text[k] === ' ')
          added.push(positions[k][1] - positions[k][0] - (ragged[k][1] - ragged[k][0]));
      }
      if (line.right - line.left < width - .5 || Math.max(...added) - Math.min(...added) > .5)
        errors.push(`${width}px: justified line ${i} is ${line.right - line.left}px wide ` +
                    `with ${added}px added to its spaces`);
    }
    // Pieces from inside a word may have other shapes.
    if (next && (!line.start || text[line.start - 1] === ' ')) {
      const end = text.indexOf(' ', next.start);
      pieces.push([i, text.slice(line.start, end < 0 ? text.length : end)]);
    }
  });
  const widths = measure(name, pieces.map(([, piece]) => piece));
  pieces.forEach(([i, piece], j) => {
    // Kerning with the spaces at the ends may differ slightly.
    if (widths[j] < width - 1.5)
      errors.push(`${width}px: line ${i} has room for ${widths[j]}px: ${piece}`);
  });
  return errors;
}
function check(name) {
  const errors = [], {free, words} = CASES[name];
  const resized = paragraph(name, WIDTHS[0]);
  const same = (actual, expected, what) => {
    const index = expected.findIndex((e, i) => JSON.stringify(e) !== JSON.stringify(actual[i]));
    if (index >= 0)
      errors.push(`${what}: offset ${index} at ${actual[index]}, not ${expected[index]}`);
  };
  main.replaceChildren(resized);
  for (const width of WIDTHS) {
    const fresh = paragraph(name, width);
    main.append(fresh);
    const expected = characters(fresh), text = fresh.firstChild;
    if (!expected.some(Boolean)) errors.push(`${width}px: no characters`);
    fresh.style.textAlign = 'start';
    const ragged = characters(fresh);
    fresh.style.textAlign = '';
    if (!free) errors.push(...checkLines(name, width, text.data, expected, ragged));
    for (const other of [...WIDTHS, width]) {
      resized.style.width = other + 'px';
      resized.offsetHeight;
    }
    same(characters(resized), expected, `${width}px, resized`);
    const middle = text.data.indexOf(' ', text.length / 2) + 1;
    text.insertData(middle, INSERTED);
    fresh.offsetHeight;
    text.deleteData(middle, INSERTED.length);
    same(characters(fresh), expected, `${width}px, edited`);
    fresh.remove();
  }
  if (words) {
    const p = paragraph(name, 'min-content');
    main.append(p);
    const longest = Math.max(...measure(name, p.textContent.split(' ')));
    const width = p.getBoundingClientRect().width;
    if (Math.abs(width - longest) > 1.5)
      errors.push(`narrowest width is ${width}px, the longest word has ${longest}px`);
  }
  main.replaceChildren();
  return errors;
}
function geometry(name) {
  return WIDTHS.concat('min-content', 'max-content').map(width => {
    const p = paragraph(name, width);
    main.replaceChildren(p);
    return JSON.stringify([p.getBoundingClientRect(), characters(p)]);
  });
}
</script>"""


@contextmanager
def page(binary, url):
    with launch(binary, url=url) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(
            tab, "document.readyState==='complete' && typeof geometry==='function'"),
            "the test page")
        # A JSON string is not subject to the reply's array limits.
        yield lambda code: json.loads(browser.js(tab, f"JSON.stringify({code})"))


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--control", help="an earlier build that must place text the same way")
    args = parser.parse_args()

    def run(binary):
        with page(binary, url) as evaluate:
            names = evaluate("Object.keys(CASES)")
            checks = {} if binary == args.control else {
                name: evaluate(f"check({json.dumps(name)})") for name in names}
            places = {name: evaluate(f"geometry({json.dumps(name)})")
                      for name in names} if args.control else {}
            return checks, places

    with tempfile.TemporaryDirectory(prefix="vb-text-") as tmp, ThreadPoolExecutor(2) as pool:
        path = Path(tmp) / "text.html"
        path.write_text(PAGE, encoding="utf-8")
        url = path.as_uri()
        # The two builds have separate profiles and displays.
        results = list(pool.map(run, [args.binary] + ([args.control] if args.control else [])))
    checks, places = results[0]
    errors = [f"{name}: {error}" for name, found in checks.items() for error in found]
    if args.control:
        errors += [f"{name}, width {index}: differs from the control"
                   for name, expected in results[1][1].items()
                   for index, value in enumerate(expected) if places[name][index] != value]
    assert not errors, f"{len(errors)} errors:\n" + "\n".join(errors[:30])
    print(f"{len(checks)} texts wrap correctly" + (", same as the control" if args.control else ""))


if __name__ == "__main__":
    main()
