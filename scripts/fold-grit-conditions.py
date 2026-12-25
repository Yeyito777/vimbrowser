#!/usr/bin/env python3
"""Fold <if expr="..."> on platforms this browser is not built for, in .grd, HTML, CSS and scripts.

  fold-grit-conditions.py [--write] FILE...      (in backend/chromium)

Linux and macOS are the only targets, and the browser has no Google branding.
Terms such as lang or enable_pdf stay.
"""
import ast
import re
import sys

FALSE = {"is_win", "is_ios", "is_chromeos", "is_android", "is_fuchsia", "is_bsd", "reven",
         "_google_chrome", "_is_chrome_for_testing_branded"}
TRUE = {"is_posix", "toolkit_views"}
MAC = {"is_macosx", "use_titlecase"}
TAG = re.compile(r"""<if\s[^>]*?expr=("[^">]*"|'[^'>]*')[^>]*?>|<else>|</else>|<then>|</then>|<elseif\b[^>]*>|</if>""")


def value(node):
    """True, False or the rest of the condition."""
    if isinstance(node, ast.Constant):
        return node.value if isinstance(node.value, bool) else node
    if isinstance(node, ast.Name):
        return True if node.id in TRUE else False if node.id in FALSE else node
    if isinstance(node, ast.Call) and ast.unparse(node) == "pp_ifdef('use_third_party_translations')":
        return False                            # nothing defines it
    if isinstance(node, ast.UnaryOp) and isinstance(node.op, ast.Not):
        v = value(node.operand)
        return not v if isinstance(v, bool) else ast.UnaryOp(ast.Not(), v)
    if isinstance(node, ast.BoolOp):
        stop = isinstance(node.op, ast.Or)
        rest = []
        for v in map(value, node.values):
            if v is stop:
                return stop
            if not isinstance(v, bool):
                rest.append(v)
        if not rest:
            return not stop
        return rest[0] if len(rest) == 1 else ast.BoolOp(node.op, rest)
    return node


def names(node):
    return {n.id for n in ast.walk(node) if isinstance(n, ast.Name)}


def fold(text):
    """The condition's value, or its shortest text."""
    node = value(ast.parse(text, mode="eval").body)
    if isinstance(node, bool):
        return node
    if names(node) <= MAC | {"is_linux"}:      # one of the two is always the platform
        on = {}
        for mac in (False, True):
            env = {"is_linux": not mac, "is_macosx": mac, "use_titlecase": mac}
            on[mac] = eval(compile(ast.fix_missing_locations(ast.Expression(node)), "", "eval"), {}, env)
        if on[False] == on[True]:
            return on[True]
    if ast.dump(node) == ast.dump(ast.parse(text, mode="eval").body):
        return text
    return ast.unparse(ast.fix_missing_locations(node))


def lines_of(s, a, b):
    """The span of the lines a tag has for itself, with its comment signs, or None."""
    ls, le = s.rfind("\n", 0, a) + 1, s.find("\n", b)
    le = len(s) if le < 0 else le
    if s[ls:a].strip() in ("", "//", "/*", "<!--") and re.fullmatch(r"\s*(\*/|-->|<!--(?!.*-->.*\S).*-->)?\s*", s[b:le]):
        return ls, min(le + 1, len(s))
    return None


def process(s, grd):
    tags = [(m.start(), m.end(), m[0], m[1]) for m in TAG.finditer(s)]
    tree = []
    stack = [(None, tree)]
    for t in tags:
        if t[2].startswith("<if"):
            item = {"open": t, "else": [], "kids": []}
            stack[-1][1].append(item)
            stack.append((item, item["kids"]))
        elif t[2] == "</if>":
            stack.pop()[0]["close"] = t
        else:
            stack[-1][0]["else"].append(t)
    assert len(stack) == 1
    cuts, texts, moves = [], [], []
    count = [0, 0]

    def tag_cut(t):
        a = lines_of(s, t[0], t[1])
        cuts.append(a or (t[0], t[1]))

    def visit(items):
        for i in items:
            expr = i["open"][3][1:-1]
            v = fold(expr)
            if i["else"] and isinstance(v, bool):       # <then>...</then><else>...</else>
                assert [t[2] for t in i["else"]] == ["<then>", "</then>", "<else>", "</else>"], expr
                keep = i["else"][:2] if v else i["else"][2:]
                first, last = (lines_of(s, *t[:2]) for t in (i["open"], i["close"]))
                start, end = (lines_of(s, *t[:2]) for t in keep)
                cuts.extend([(first[0], start[1]), (end[0], last[1])])
                moves.append((start[1] - 1, end[0] + 1, 4))
                count[0] += 1
                visit([k for k in i["kids"] if start[1] <= k["open"][0] < end[0]])
                continue
            if v is False:
                whole = lines_of(s, i["open"][0], i["open"][1]), lines_of(s, i["close"][0], i["close"][1])
                cuts.append((whole[0][0], whole[1][1]) if all(whole) else (i["open"][0], i["close"][1]))
                count[0] += 1
                continue
            if v is True:
                tag_cut(i["open"])
                tag_cut(i["close"])
                if grd:
                    moves.append((i["open"][1], i["close"][0], 2))
                count[0] += 1
            elif v != expr:
                q = i["open"][3][0]
                assert q not in v
                a = s.index(i["open"][3], i["open"][0])
                texts.append((a, a + len(i["open"][3]), q + v + q))
                count[1] += 1
            visit(i["kids"])

    visit(tree)
    edits = [(a, b, "") for a, b in cuts] + texts
    for a, b, k in moves:                       # what was inside moves to the left
        inner = s[a:b]
        ls = [m.start() + 1 for m in re.finditer("\n(?=[^\n])", inner)]
        rows = [inner[p:p + k] for p in ls[:-1] if inner[p:].split("\n", 1)[0].strip()]
        if rows and all(r == " " * k for r in rows):
            # grit finds the translations of a message by its text, with the spaces inside it
            text = [m.span(1) for m in re.finditer(r"<message\b[^>]*>[ ]*\n(.*?\S.*?\n.*?\S.*?\n)[ ]*</message>",
                                                   inner, re.S)]
            edits += [(a + p, a + p + k, "") for p in ls[:-1] if inner[p:p + k] == " " * k
                      and not any(x <= p < y for x, y in text)]
    out, at = [], 0
    for a, b, t in sorted(edits):
        if a < at:
            if b <= at:
                continue                        # inside something removed
            a = at
        out += [s[at:a], t]
        at = b
    out.append(s[at:])
    out = "".join(out)
    if grd:                                     # conditions that hold nothing
        none = r"(?:\s|<!--(?:(?!-->).)*-->)*"
        out = re.sub(r"\n[ ]*<if [^>]*>\s*(?:<then>%s</then>\s*<else>%s</else>\s*)?</if>[^\n]*" % (none, none), "",
                     out, flags=re.S)
    return out, count


def main():
    write = "--write" in sys.argv
    done = [0, 0, 0]
    for f in [a for a in sys.argv[1:] if a != "--write"]:
        with open(f, encoding="utf-8", newline="") as file:
            s = file.read()
        n, c = process(s, f.endswith((".grd", ".grdp")))
        if n == s:
            continue
        done = [done[0] + 1, done[1] + c[0], done[2] + c[1]]
        if write:
            with open(f, "w", encoding="utf-8", newline="") as file:
                file.write(n)
    print("%d files, %d conditions folded, %d shortened" % tuple(done))


if __name__ == "__main__":
    main()
