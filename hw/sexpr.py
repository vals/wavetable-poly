"""Minimal S-expression reader/writer for KiCad files. Atoms stay as raw token text
(quoted strings keep their quotes), so a parse/dump round trip loses nothing."""
import re
from pathlib import Path

KICAD = Path("/Applications/KiCad/KiCad.app/Contents")
CLI = KICAD / "MacOS" / "kicad-cli"
SYMDIR = KICAD / "SharedSupport" / "symbols"
FPDIR = KICAD / "SharedSupport" / "footprints"
TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|[()]|[^\s()"]+')

def q(s): return '"' + str(s).replace("\\", "\\\\").replace('"', '\\"') + '"'
def unq(tok): return tok[1:-1].replace('\\"', '"').replace("\\\\", "\\") if tok.startswith('"') else tok

def parse(text):
    stack, cur = [], []
    for tok in TOKEN.findall(text):
        if tok == "(":
            stack.append(cur); cur = []
        elif tok == ")":
            done, cur = cur, stack.pop(); cur.append(done)
        else:
            cur.append(tok)
    return cur[0]

def dump(n, ind=0):
    if isinstance(n, str): return n
    if all(isinstance(c, str) for c in n) or (len(n) <= 4 and all(isinstance(c, str) or all(isinstance(g, str) for g in c) for c in n)):
        return "(" + " ".join(c if isinstance(c, str) else dump(c) for c in n) + ")"
    k = next(i for i, c in enumerate(n) if not isinstance(c, str))
    pad = "\n" + "\t" * (ind + 1)
    return "(" + " ".join(n[:k]) + "".join(pad + dump(c, ind + 1) for c in n[k:]) + "\n" + "\t" * ind + ")"

def find(n, key): return next((c for c in n if isinstance(c, list) and c and c[0] == key), None)
def find_all(n, key): return [c for c in n if isinstance(c, list) and c and c[0] == key]

def block(text, start):
    """The balanced (...) text that starts at index `start`."""
    depth = 0
    for m in TOKEN.finditer(text, start):
        depth += (m.group() == "(") - (m.group() == ")")
        if depth == 0: return text[start:m.end()]
    raise ValueError("unbalanced")

_cache = {}
def lib_symbol(lib, name):
    """A symbol from an installed library, parsed, with any `extends` parent merged in."""
    text = _cache.setdefault(lib, (SYMDIR / f"{lib}.kicad_sym").read_text())
    m = re.search(r'\n\s*\(symbol ' + re.escape(q(name)) + r'\s', text)
    if not m: raise KeyError(f"{lib}:{name}")
    sym = parse(block(text, text.index("(", m.start())))
    ext = find(sym, "extends")
    if ext:
        parent, pname = lib_symbol(lib, unq(ext[1])), unq(ext[1])
        own = {c[1]: c for c in find_all(sym, "property")}
        out = [parent[0], q(name)]
        for c in parent[2:]:
            if isinstance(c, list) and c[0] == "property":
                out.append(own.pop(c[1], c))
            elif isinstance(c, list) and c[0] == "symbol":
                out.append([c[0], q(name + unq(c[1])[len(pname):])] + c[2:])
            else:
                out.append(c)
        sym = out[:2] + [c for c in out[2:] if not (isinstance(c, list) and c[0] == "symbol")] \
            + list(own.values()) + [c for c in out[2:] if isinstance(c, list) and c[0] == "symbol"]
    return sym

def pins(sym):
    """[(unit, number, name, type, x, y, angle, hidden)] for every pin of a parsed symbol."""
    out = []
    for sub in find_all(sym, "symbol"):
        unit, style = map(int, unq(sub[1]).rsplit("_", 2)[-2:])
        if style > 1: continue
        for p in find_all(sub, "pin"):
            at = find(p, "at")
            hide = find(p, "hide")
            out.append((unit, unq(find(p, "number")[1]), unq(find(p, "name")[1]), p[1],
                        float(at[1]), float(at[2]), int(float(at[3])) if len(at) > 3 else 0, bool(hide and hide[1] == "yes")))
    return out
