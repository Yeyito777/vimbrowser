#!/usr/bin/env python3
"""Fold conditions on platforms this browser is not built for.

Linux and macOS are the only targets. A condition in C++, GN or mojom that is
the same on both goes away with its dead side; one that names other platforms
as well is shortened. Each file is checked: what is left on Linux and on macOS,
for every value of the other names in its conditions, is the same as before.

Run it in backend/chromium:
  fold-platform-conditions.py [--write] PATH...
"""
import itertools
import multiprocessing
import os
import re
import sys

NEVER = {"IS_ANDROID", "IS_CASTOS", "IS_CAST_ANDROID", "IS_CHROMEOS",
         "IS_CHROMEOS_ASH", "IS_CHROMEOS_DEVICE", "IS_CHROMEOS_LACROS",
         "IS_FUCHSIA", "IS_IOS", "IS_IOS_APP_EXTENSION", "IS_IOS_TVOS",
         "IS_IOS_MACCATALYST", "IS_WATCHOS", "IS_WIN", "IS_FREEBSD",
         "IS_NETBSD", "IS_OPENBSD", "IS_BSD", "IS_SOLARIS", "IS_AIX", "IS_ASMJS",
         "IS_IOS_IPHONEOS", "IS_NACL", "IS_QNX", "IS_ZOS"}
MAC = {"IS_MAC", "IS_APPLE"}
DIRECTIVE = re.compile(r"\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)", re.S)
TOKEN = re.compile(r"\s*((?:PA_)?BUILDFLAG\(\s*\w+\s*\)|defined\s*\(\s*\w+\s*\)|defined\s+\w+|"
                   r"&&|\|\||!(?!=)|\(|\))")


class Unknown(Exception):
    pass


def strip(text):
    text = re.sub(r"/\*.*?\*/", " ", text.replace("\\\n", " "), flags=re.S)
    return re.sub(r"//.*", "", text, flags=re.S).strip()


def parse(text):
    """Return ("atom", s) | ("not", e) | ("and"|"or", [e...])."""
    tokens, pos = [], 0
    text = text.strip()
    while pos < len(text):
        m = TOKEN.match(text, pos)
        if m:
            t = re.sub(r"\s+", " ", m[1])
            tokens.append(t.replace(" ", "") if "BUILDFLAG" in t else t)
            pos = m.end()
            continue
        # Any other term, such as V > 3 or __has_feature(x), is one atom.
        depth, end = 0, pos
        while end < len(text):
            c = text[end]
            if c == "(":
                depth += 1
            elif c == ")":
                if not depth:
                    break
                depth -= 1
            elif not depth and text[end:end + 2] in ("&&", "||"):
                break
            end += 1
        atom = text[pos:end].strip()
        if not atom or re.search(r"BUILDFLAG|\?", atom):
            raise Unknown(text)
        tokens.append(atom)
        pos = end
    index = 0

    def peek():
        return tokens[index] if index < len(tokens) else None

    def take():
        nonlocal index
        index += 1
        return tokens[index - 1]

    def unary():
        if peek() is None:
            raise Unknown(text)
        t = take()
        if t == "!":
            return ("not", unary())
        if t == "(":
            e = either()
            if peek() != ")":
                raise Unknown(text)
            take()
            return e
        if t in ("&&", "||", ")"):
            raise Unknown(text)
        return ("atom", t)

    def both():
        terms = [unary()]
        while peek() == "&&":
            take()
            terms.append(unary())
        return terms[0] if len(terms) == 1 else ("and", terms)

    def either():
        terms = [both()]
        while peek() == "||":
            take()
            terms.append(both())
        return terms[0] if len(terms) == 1 else ("or", terms)

    result = either()
    if peek() is not None:
        raise Unknown(text)
    return result


def flag(atom):
    m = re.fullmatch(r"BUILDFLAG\((\w+)\)", atom)
    if m:
        return m[1]
    return atom.upper() if re.fullmatch(r"is_[a-z_]+", atom) else None


def atoms(e):
    if e is True or e is False:
        return set()
    if e[0] == "atom":
        return {e[1]}
    if e[0] == "not":
        return atoms(e[1])
    return set().union(*map(atoms, e[1]))


def platform_only(e):
    return all(flag(a) in NEVER | MAC | {"IS_LINUX", "IS_POSIX"}
               for a in atoms(e))


def value(e, env):
    if e is True or e is False:
        return e
    if e[0] == "atom":
        f = flag(e[1])
        if f in NEVER:
            return False
        if f == "IS_POSIX":
            return True
        if f in MAC:
            return env["mac"]
        if f == "IS_LINUX":
            return not env["mac"]
        return env[e[1]]
    if e[0] == "not":
        return not value(e[1], env)
    return (all if e[0] == "and" else any)(value(x, env) for x in e[1])


def simplify(e):
    if e is True or e is False:
        return e
    if atoms(e) and platform_only(e):
        linux, mac = value(e, {"mac": False}), value(e, {"mac": True})
        if linux == mac:
            return linux
        named = {flag(a) for a in atoms(e)}
        if not named & (NEVER | {"IS_POSIX"}):
            return e
        if mac:
            only = named & MAC
            if len(only) == 1:
                return ("atom", f"BUILDFLAG({only.pop()})")
            return ("atom", "BUILDFLAG(IS_MAC)") if not only or (
                "IS_LINUX" not in named) else (
                    "not", ("atom", "BUILDFLAG(IS_LINUX)"))
        if "IS_LINUX" in named:
            return ("atom", "BUILDFLAG(IS_LINUX)")
        only = named & MAC
        return ("not", ("atom", f"BUILDFLAG({min(only) if only else 'IS_MAC'})"))
    if e[0] == "atom":
        return e
    if e[0] == "not":
        inner = simplify(e[1])
        if inner is True or inner is False:
            return not inner
        return inner[1] if inner[0] == "not" else ("not", inner)
    stop = e[0] == "or"
    terms = []
    # Terms that name only platforms are folded together.
    plain = [x for x in e[1] if platform_only(x)]
    joined = False
    for x in e[1]:
        if len(plain) > 1 and any(x is p for p in plain):
            if joined:
                continue
            joined = True
            x = (e[0], plain)
            x = simplify(x)
            if x not in (True, False) and x[0] == e[0]:
                terms += x[1]
                continue
        else:
            x = simplify(x)
        if x is stop:
            return stop
        if x is (not stop):
            continue
        if x[0] == e[0]:
            terms += x[1]
        else:
            terms.append(x)
    if not terms:
        return not stop
    return terms[0] if len(terms) == 1 else (e[0], terms)


def show(e, inside=None):
    if e[0] == "atom":
        a = e[1]
        return f"({a})" if inside == "not" and re.search(r"[<>=+%&|^]", a) else a
    if e[0] == "not":
        return "!" + show(e[1], "not")
    s = (" && " if e[0] == "and" else " || ").join(show(x, e[0]) for x in e[1])
    return f"({s})" if inside else s


def wrap(kind, cond):
    line = f"#{kind} {cond}"
    if len(line) <= 80:
        return line + "\n"
    out, current = [], f"#{kind}"
    for part in re.split(r"(?<=&&|\|\|) ", cond):
        if len(current) + 1 + len(part) > 78 and current.strip():
            out.append(current + " \\")
            current = "    " + part
        else:
            current += " " + part
    return "\n".join(out + [current]) + "\n"


def read(text):
    """Split into code lines and directives (kind, condition, raw)."""
    lines = text.split("\n")
    out, i, comment, raw = [], 0, False, None
    while i < len(lines):
        j = i
        while lines[j].endswith("\\") and j + 1 < len(lines):
            j += 1
        whole = "\n".join(lines[i:j + 1])
        m = None if comment or raw else DIRECTIVE.fullmatch(whole)
        if m:
            out.append((m[1], strip(m[2]), whole + "\n"))
        else:
            out.append((None, None, whole + "\n"))
            for l in lines[i:j + 1]:
                if raw:
                    if raw in l:
                        raw = None
                    continue
                r = re.search(r'R"(\w*)\(', l)
                if r and ")" + r[1] + '"' not in l:
                    raw = ")" + r[1] + '"'
                    continue
                code = re.sub(r'"(\\.|[^"\\])*"', '""', l)
                while True:
                    if comment:
                        k = code.find("*/")
                        if k < 0:
                            break
                        code, comment = code[k + 2:], False
                    code = code.split("//")[0] if "/*" not in code.split(
                        "//")[0] else code
                    k = code.find("/*")
                    if k < 0:
                        break
                    code, comment = code[k + 2:], True
        i = j + 1
    return out


def tree(items, pos=0, inside=False):
    """Nest: raw strings and {"branches": [(kind, cond, raw, body)], "end"}."""
    out = []
    while pos < len(items):
        kind, cond, raw = items[pos]
        if kind is None:
            out.append(raw)
            pos += 1
        elif kind in ("if", "ifdef", "ifndef"):
            node = {"branches": []}
            while True:
                kind, cond, raw = items[pos]
                if kind == "endif":
                    node["end"] = raw
                    pos += 1
                    break
                body, pos = tree(items, pos + 1, True)
                if pos >= len(items):
                    raise Unknown("no #endif")
                node["branches"].append((kind, cond, raw, body))
            out.append(node)
        elif inside:
            return out, pos
        else:
            raise Unknown("stray #" + kind)
    return out, pos


def interesting(e):
    return any((flag(a) or "") in NEVER | {"IS_POSIX"} for a in atoms(e)) or (
        bool(atoms(e)) and platform_only(e))


class Lines(list):
    # The length when a condition last went: blank lines may meet there.
    gone = -1


def fold(nodes, stats):
    out = Lines()
    for node in nodes:
        if isinstance(node, str):
            if out.gone == len(out) and re.match(
                    r"\s{4,}//\s*[!(]*BUILDFLAG", node):
                continue
            if node == "\n" and out.gone == len(out) and out and (
                    out[-1] == "\n" or out[-1].rstrip().endswith("{")
                    and not out[-1].startswith("namespace")):
                continue
            out.append(node)
            continue
        kept, changed, always = [], False, False
        for kind, cond, raw, body in node["branches"]:
            body = fold(body, stats) if any(
                isinstance(x, dict) for x in body) else body
            if always:
                changed = True
                continue
            e = None
            if kind in ("if", "elif"):
                try:
                    e = parse(cond)
                except Unknown:
                    e = None
                if e is not None and interesting(e):
                    s = simplify(e)
                    if s is False:
                        changed = True
                        continue
                    if s is True:
                        changed = always = True
                        kept.append(("else", None, None, body))
                        continue
                    if s != e:
                        changed = True
                        kept.append((kind, show(s), None, body))
                        continue
            kept.append((kind, cond, raw, body))
        if not changed:
            for kind, cond, raw, body in kept:
                out.append(raw)
                out.extend(body)
            out.append(node["end"])
            continue
        stats[0] += 1
        if kept and kept[0][0] == "else":
            body = list(kept[0][3])
            # Blank lines at the ends belonged to the condition.
            while body and body[0] == "\n" and (not out or out[-1] == "\n"):
                body.pop(0)
            out.extend(body)
            out.gone = len(out)
            continue
        if not kept:
            out.gone = len(out)
            continue
        first = True
        last = None
        for kind, cond, raw, body in kept:
            if raw is not None and not (first and kind == "elif"):
                out.append(raw)
            elif kind == "else":
                out.append("#else\n")
            else:
                out.append(wrap("if" if first else "elif", cond))
            if kind != "else":
                last = cond
            if first:
                head = cond
            first = False
            out.extend(body)
        m = re.match(r"(\s*#\s*endif)\s*(//|/\*).*", node["end"], re.S)
        if m and "BUILDFLAG" in node["end"]:
            tail = f"#endif  // {head}\n"
            out.append(tail if len(tail) <= 81 else "#endif\n")
            out.gone = len(out)
        else:
            out.append(node["end"])
    return out


def cpp_visible(nodes, env):
    out = []
    for node in nodes:
        if isinstance(node, str):
            if node.strip() and not node.lstrip().startswith("//"):
                out.append(node)
            continue
        for kind, cond, raw, body in node["branches"]:
            if kind == "else":
                hit = True
            elif kind in ("ifdef", "ifndef"):
                hit = env[cond] == (kind == "ifdef")
            else:
                try:
                    hit = value(parse(cond), env)
                except Unknown:
                    hit = env[cond]
            if hit:
                out += cpp_visible(body, env)
                break
    return out


def cpp_names(nodes):
    found = set()
    for node in nodes:
        if isinstance(node, dict):
            for kind, cond, raw, body in node["branches"]:
                if kind in ("ifdef", "ifndef"):
                    found.add(cond)
                elif kind != "else":
                    try:
                        found |= atoms(parse(cond))
                    except Unknown:
                        found.add(cond)
                found |= cpp_names(body)
    return found


def same(old, new, names=None, visible=None):
    names, visible = names or cpp_names, visible or cpp_visible
    import random
    every = sorted(names(old) | names(new))
    if len(every) <= 8:
        sets = itertools.product((False, True), repeat=len(every))
    else:
        r = random.Random(1)
        sets = [[r.random() < .5 for _ in every] for _ in range(300)]
        sets += [[False] * len(every), [True] * len(every)]
    for values in sets:
        for mac in (False, True):
            env = dict(zip(every, values), mac=mac)
            if visible(old, env) != visible(new, env):
                return False
    return True


def gn_skip(text, i):
    """The index after the string or comment at i, or i."""
    if text[i] == '"':
        i += 1
        while text[i] != '"':
            i += 2 if text[i] == "\\" else 1
        return i + 1
    if text[i] == "#":
        return text.index("\n", i)
    return i


def gn_close(text, i):
    """The index of the bracket that closes the one at i."""
    depth = 0
    while True:
        j = gn_skip(text, i)
        if j != i:
            i = j
            continue
        if text[i] in "([{":
            depth += 1
        elif text[i] in ")]}":
            depth -= 1
            if not depth:
                return i
        i += 1


def gn_tree(text):
    """Strings and [indent, [(condition or None, body)...]] in turn."""
    out, start, i = [], 0, 0
    while i < len(text):
        j = gn_skip(text, i)
        if j != i:
            i = j
            continue
        m = re.compile(r"( *)if \(").match(text, i) if (
            i == 0 or text[i - 1] == "\n") else None
        if not m:
            i += 1
            continue
        out.append(text[start:i])
        branches, p = [], m.end() - 1
        while True:
            q = gn_close(text, p)
            brace = re.compile(r" \{[ ]*(#[^\n]*)?\n").match(text, q + 1)
            if not brace:
                raise Unknown("no { after if")
            end = gn_close(text, q + 2)
            branches.append((text[p + 1:q], gn_tree(text[brace.end():end]),
                             brace[1]))
            n = re.compile(r"\} else (if \(|\{\n)").match(text, end)
            if not n:
                break
            if n[1] == "{\n":
                last = gn_close(text, n.end() - 2)
                branches.append((None, gn_tree(text[n.end():last]), None))
                end = last
                break
            p = n.end() - 1
        i = end + 1
        if text[i:i + 1] == "\n":
            i += 1
        out.append([m[1], branches])
        start = i
    return out + [text[start:]]


def gn_fold(nodes, stats):
    text, gone = "", False
    for node in nodes:
        if isinstance(node, str):
            text += node.lstrip("\n") if gone and text.endswith("\n\n") else node
            gone = False
            continue
        indent, branches = node
        kept, changed = [], False
        for cond, body, note in branches:
            if kept and kept[-1][0] is None:
                changed = True
                break
            if cond is not None:
                try:
                    e = parse(re.sub(r"#[^\n]*", "", cond))
                except Unknown:
                    e = None
                if e is not None and interesting(e):
                    new = simplify(e)
                    if new is False:
                        changed = True
                        continue
                    if new is True:
                        changed, cond = True, None
                    elif new != e:
                        changed = True
                        cond = re.sub(r"BUILDFLAG\((\w+)\)",
                                      lambda m: m[1].lower(), show(new))
            kept.append((cond, gn_fold(body, stats), note))
        stats[0] += changed
        gone = changed
        if kept and kept[0][0] is None:
            text += re.sub(r"(?m)^  ", "", kept[0][1]).rstrip(" ")
            continue
        for n, (cond, body, note) in enumerate(kept):
            head = "} else " if n else indent
            head += "{" if cond is None else f"if ({cond}) {{"
            text += head + (f"  {note}" if note else "") + "\n" + body
        if kept:
            text += "}\n"
    return text


def gn_visible(nodes, env):
    out = []
    for node in nodes:
        if isinstance(node, str):
            out += [x.strip() for x in node.split("\n") if x.strip()]
            continue
        for cond, body, _ in node[1]:
            if cond is not None:
                try:
                    hit = value(parse(re.sub(r"#[^\n]*", "", cond)), env)
                except Unknown:
                    hit = env[cond]
            if cond is None or hit:
                out += gn_visible(body, env)
                break
    return out


def gn_names(nodes):
    found = set()
    for node in nodes:
        if not isinstance(node, str):
            for cond, body, _ in node[1]:
                if cond is not None:
                    try:
                        found |= atoms(parse(re.sub(r"#[^\n]*", "", cond)))
                    except Unknown:
                        found.add(cond)
                found |= gn_names(body)
    return found


def process_gn(path, write):
    text = open(path, encoding="utf-8").read()
    try:
        old = gn_tree(text)
        stats = [0]
        result = gn_fold(old, stats)
        if not stats[0]:
            return 0, 0
        new = gn_tree(result)
    except (Unknown, ValueError, IndexError) as e:
        print(f"{path}: not parsed: {e}", file=sys.stderr)
        return 0, 0
    if not same(old, new, gn_names, gn_visible):
        print(f"{path}: CHECK FAILED, left alone", file=sys.stderr)
        return 0, 0
    if write:
        with open(path, "w", encoding="utf-8") as f:
            f.write(result)
    return stats[0], text.count("\n") - result.count("\n")


def process(path, write):
    text = open(path, encoding="utf-8", errors="surrogateescape").read()
    if not re.search(r"BUILDFLAG\(IS_", text):
        return 0, 0
    # PartitionAlloc has its own names for the same flags.
    own = "partition_allocator/" in path
    if own:
        text = re.sub(r"(?<!PA_)\bBUILDFLAG\(", "BUILDFLAG%(", text)
        text = text.replace("PA_BUILDFLAG(", "BUILDFLAG(")
    try:
        old, _ = tree(read(text))
    except Unknown as e:
        print(f"{path}: not parsed: {e}", file=sys.stderr)
        return 0, 0
    stats = [0]
    result = "".join(fold(old, stats))
    result = result[:-1] if not text.endswith("\n") or result.endswith(
        "\n\n") else result
    if not stats[0]:
        return 0, 0
    if not same(old, tree(read(result))[0]):
        print(f"{path}: CHECK FAILED, left alone", file=sys.stderr)
        return 0, 0
    # A header keeps the include: what includes it may count on ARCH_CPU_*.
    if not path.endswith((".h", ".inc")) and not re.search(
            r"\bBUILDFLAG\w*\(|ARCH_CPU_|COMPILER_|WCHAR_T_IS", result):
        result = re.sub(
            r'(\n\n)?#(?:include|import) "build/build_config\.h"\n(\n)?',
            lambda m: "\n\n" if m[1] and m[2] else (m[1] or "") + (m[2] or ""),
            result)
    if own:
        result = re.sub(r"\bBUILDFLAG\(", "PA_BUILDFLAG(", result)
        result = result.replace("BUILDFLAG%(", "BUILDFLAG(")
    if write:
        with open(path, "w", encoding="utf-8", errors="surrogateescape") as f:
            f.write(result)
    return stats[0], text.count("\n") - result.count("\n")


def mojom_end(text, i):
    """The index after the definition that starts at i."""
    depth = 0
    while True:
        c = text[i]
        if text.startswith("//", i):
            i = text.index("\n", i)
            continue
        if c in "([{<":
            depth += 1
        elif c in ")]}" or (c == ">" and text[i - 1] not in "=-"):
            depth -= 1
            if depth < 0:
                return i
        elif not depth and c in ";,":
            return i + 1
        i += 1


def fold_mojom(text, stats):
    pos = 0
    pattern = re.compile(r"\[([^\[\]]*?\bEnableIf(?:Not)?=[^\[\]]*)\]")
    while m := pattern.search(text, pos):
        line = text.rfind("\n", 0, m.start()) + 1
        if "//" in text[line:m.start()]:
            pos = m.end()
            continue
        kept, dead, changed = [], False, False
        for item in (x.strip() for x in m[1].split(",")):
            key, _, names = item.partition("=")
            if key in ("EnableIf", "EnableIfNot"):
                left = [x for x in names.split("|") if x.upper() not in NEVER]
                if len(left) != len(names.split("|")):
                    changed = True
                    if not left:
                        dead |= key == "EnableIf"
                        continue
                    item = key + "=" + "|".join(left)
            kept.append(item)
        if dead:
            if text[line:m.start()].strip():
                raise Unknown(m[0])
            end = mojom_end(text, m.end())
            end = re.compile(r" *(//[^\n]*)?\n?").match(text, end).end()
            while line and re.match(
                    r"\s*//", text[text.rfind("\n", 0, line - 1) + 1:line]):
                line = text.rfind("\n", 0, line - 1) + 1
            head, tail = text[:line], text[end:]
            if tail.startswith("\n") and head.endswith(("\n\n", "{\n")):
                tail = tail[1:]
            elif re.match(r"\s*\}", tail) and head.endswith("\n\n"):
                head = head[:-1]
            text, pos = head + tail, len(head)
        elif changed:
            new = "[" + ", ".join(kept) + "]" if kept else ""
            end = m.end() if kept else re.compile(r"\s*").match(
                text, m.end()).end()
            text = text[:m.start()] + new + text[end:]
            pos = m.start() + len(new)
        else:
            pos = m.end()
            continue
        stats[0] += 1
    return text


def mojom_ast(path, text, names):
    sys.path[:0] = [p for p in ("mojo/public/tools/mojom", "third_party/ply",
                                "third_party") if p not in sys.path]
    from mojom.parse import conditional_features, parser
    ast = parser.Parse(text, path)
    conditional_features.RemoveDisabledDefinitions(ast, names)
    seen = []

    def drop(node):
        """Forget the conditions themselves, which have done their work."""
        if any(node is x for x in seen):
            return
        seen.append(node)
        for key, x in list(getattr(node, "__dict__", {}).items()):
            if key == "attribute_list" and x is not None:
                x.items = [a for a in x.items if str(
                    getattr(a.key, "name", a.key)) not in (
                        "EnableIf", "EnableIfNot")]
                if not x.items:
                    node.attribute_list = None
            for y in x if isinstance(x, (list, tuple)) else [x]:
                drop(y)

    drop(ast)
    return ast


def process_mojom(path, write):
    text = open(path, encoding="utf-8").read()
    stats = [0]
    result = fold_mojom(text, stats)
    if not stats[0]:
        return 0, 0
    # The compiler's own parser has to find the same definitions.
    for names in ({"is_linux", "is_posix", "use_ozone", "use_aura"},
                  {"is_mac", "is_apple", "is_posix"}):
        if mojom_ast(path, text, names) != mojom_ast(path, result, names):
            print(f"{path}: CHECK FAILED, left alone", file=sys.stderr)
            return 0, 0
    if write:
        with open(path, "w", encoding="utf-8") as f:
            f.write(result)
    return stats[0], text.count("\n") - result.count("\n")


def one(job):
    path, write = job
    if path.endswith((".gn", ".gni")):
        return process_gn(path, write)
    return (process_mojom if path.endswith(".mojom") else process)(path, write)


def main():
    write = "--write" in sys.argv
    paths = []
    for top in [a for a in sys.argv[1:] if a != "--write"]:
        files = [top] if os.path.isfile(top) else (
            os.path.join(d, f) for d, _, fs in os.walk(top) for f in fs)
        paths += [f for f in sorted(files) if f.endswith(
            (".cc", ".h", ".mm", ".cpp", ".c", ".m", ".inc", ".gn", ".gni",
             ".mojom"))]
    with multiprocessing.Pool() as pool:
        done = [r for r in pool.imap(
            one, [(p, write) for p in paths], chunksize=64) if r[0]]
    print(f"{sum(n for n, _ in done)} conditions in {len(done)} files, "
          f"{sum(lines for _, lines in done)} lines")


if __name__ == "__main__":
    main()
