"""A small kit for exploded-view line drawings, as in assembly instructions: boxes and upright
cylinders in an angled view from above, drawn back to front, with arrows, guide lines and
labels, written out as SVG. Coordinates are millimetres: x to the right, y towards the viewer,
z up. The viewer stands at the near left corner, so of each box the top, the left side and the
near side are seen. Used by hw/assembly_views.py."""
import math

INK, MUTED, ACCENT, RED, JOINT = "#27323d", "#6b7884", "#1d4ed8", "#b91c1c", "#c2410c"
FONT = 'font-family="Helvetica, Arial, sans-serif"'

class Style:
    def __init__(self, top, side, near, stroke=INK, width=1.0):
        self.top, self.side, self.near, self.stroke, self.width = top, side, near, stroke, width

BOARD = Style("#e4eee6", "#bccdc0", "#cfdcd2")
PART = Style("#ffffff", "#dfe4ea", "#eef1f4", "#4a5763")
DARK = Style("#c9d0d8", "#a3adb8", "#b6bfc9", "#4a5763")
NEW = Style("#dbe6ff", "#a9c0f5", "#c3d4fb", ACCENT, 1.4)
PLATE = Style("#eceff3", "#c2c9d1", "#d5dae1", "#4a5763")
NEWPLATE = Style("#e3ebff", "#a9c0f5", "#c3d4fb", ACCENT, 1.4)
HOLE = "#8b96a1"

class Scene:
    def __init__(self, scale=4.0, a=25.0, b=50.0, rise=0.8):
        self.rise = rise                        # how tall a millimetre of height is drawn: below 1 looks down from higher up
        self.s, self.ca, self.sa = scale, math.cos(math.radians(a)), math.sin(math.radians(a))
        self.cb, self.sb = math.cos(math.radians(b)), math.sin(math.radians(b))
        self.objs, self.over, self.ext = [], [], [1e9, 1e9, -1e9, -1e9]

    def p(self, x, y, z):
        sx, sy = (x * self.ca + y * self.cb) * self.s, (-x * self.sa + y * self.sb - z * self.rise) * self.s
        self.grow(sx, sy)
        return sx, sy
    def grow(self, sx, sy):
        e = self.ext
        e[0], e[1], e[2], e[3] = min(e[0], sx), min(e[1], sy), max(e[2], sx), max(e[3], sy)

    def poly(self, pts, fill, stroke, width, dash=""):
        return (f'<polygon points="{" ".join(f"{x:.1f},{y:.1f}" for x, y in pts)}" fill="{fill}" stroke="{stroke}" stroke-width="{width}" '
                f'stroke-linejoin="round"' + (f' stroke-dasharray="{dash}"' if dash else "") + "/>")
    def ring(self, cx, cy, r, z, n=28, turn=0.0):
        return [self.p(cx + r * math.cos(turn + 2 * math.pi * i / n), cy + r * math.sin(turn + 2 * math.pi * i / n), z) for i in range(n)]
    def decals(self, items, z):
        """Flat marks on a top face: ("dot", x, y, r, fill, stroke), ("rect", x0, y0, x1, y1, fill, stroke),
        or ("seat", x0, y0, x1, y1, colour): a dashed outline where a part will sit."""
        out = []
        for d in items:
            if d[0] == "dot": out.append(self.poly(self.ring(d[1], d[2], d[3], z, 16), d[4], d[5], 0.8))
            elif d[0] == "seat": out.append(self.poly([self.p(d[1], d[2], z), self.p(d[3], d[2], z), self.p(d[3], d[4], z), self.p(d[1], d[4], z)], "none", d[5], 1.1, "4 3"))
            else: out.append(self.poly([self.p(d[1], d[2], z), self.p(d[3], d[2], z), self.p(d[3], d[4], z), self.p(d[1], d[4], z)], d[5], d[6], 0.8))
        return out
    def add(self, aabb, svg):
        pts = [self.p(x, y, z) for x in aabb[0::3] for y in aabb[1::3] for z in aabb[2::3]]
        box2 = (min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts))
        self.objs.append((aabb, box2, svg))

    def box(self, x0, y0, z0, x1, y1, z1, st=PART, decals=()):
        P = self.p
        svg = [self.poly([P(x0, y0, z0), P(x0, y1, z0), P(x0, y1, z1), P(x0, y0, z1)], st.side, st.stroke, st.width),
               self.poly([P(x0, y1, z0), P(x1, y1, z0), P(x1, y1, z1), P(x0, y1, z1)], st.near, st.stroke, st.width),
               self.poly([P(x0, y0, z1), P(x1, y0, z1), P(x1, y1, z1), P(x0, y1, z1)], st.top, st.stroke, st.width)]
        self.add((x0, y0, z0, x1, y1, z1), svg + self.decals(decals, z1))
    def cyl(self, cx, cy, r, z0, z1, st=PART, n=28, decals=(), turn=0.0):
        pts = self.ring(cx, cy, r, z0, n, turn) + self.ring(cx, cy, r, z1, n, turn)
        svg = [self.poly(hull(pts), st.near, st.stroke, st.width), self.poly(self.ring(cx, cy, r, z1, n, turn), st.top, st.stroke, st.width)]
        self.add((cx - r, cy - r, z0, cx + r, cy + r, z1), svg + self.decals(decals, z1))

    # ---- drawn over everything: arrows, guide lines, labels ----
    def arrow(self, x, y, z_from, z_to, colour=ACCENT):
        (ax, ay), (bx, by) = self.p(x, y, z_from), self.p(x, y, z_to)
        self.over.append(f'<line x1="{ax:.1f}" y1="{ay:.1f}" x2="{bx:.1f}" y2="{by - 8:.1f}" stroke="{colour}" stroke-width="2.6" stroke-linecap="round"/>'
                         f'<polygon points="{bx:.1f},{by:.1f} {bx - 5.5:.1f},{by - 10:.1f} {bx + 5.5:.1f},{by - 10:.1f}" fill="{colour}"/>')
    def drop(self, x, y, z_from, z_to, colour=ACCENT, head=False):
        (ax, ay), (bx, by) = self.p(x, y, z_from), self.p(x, y, z_to)
        self.over.append(f'<line x1="{ax:.1f}" y1="{ay:.1f}" x2="{bx:.1f}" y2="{by - (5 if head else 0):.1f}" stroke="{colour}" stroke-width="1.1" stroke-dasharray="3 3"/>')
        if head: self.over.append(f'<polygon points="{bx:.1f},{by:.1f} {bx - 3.4:.1f},{by - 6.5:.1f} {bx + 3.4:.1f},{by - 6.5:.1f}" fill="{colour}"/>')
    def mark(self, x, y, z, r=3.2, colour=RED):
        sx, sy = self.p(x, y, z)
        self.over.append(f'<circle cx="{sx:.1f}" cy="{sy:.1f}" r="{r}" fill="{colour}"/>')
    def line(self, a, b, colour=INK, width=2.2, dash=""):
        (ax, ay), (bx, by) = self.p(*a), self.p(*b)
        self.over.append(f'<line x1="{ax:.1f}" y1="{ay:.1f}" x2="{bx:.1f}" y2="{by:.1f}" stroke="{colour}" stroke-width="{width}" stroke-linecap="round"'
                         + (f' stroke-dasharray="{dash}"' if dash else "") + "/>")
    def label(self, text, at, dx, dy, colour=INK, size=16, bold=False):
        """Text at a screen offset from a point, joined to it by a thin line. Lines of text are split at '|'."""
        px, py = self.p(*at)
        tx, ty, lines = px + dx, py + dy, text.split("|")
        anchor = "start" if dx >= 0 else "end"
        width = max(len(l) for l in lines) * size * 0.56
        self.grow(tx + (width if dx >= 0 else -width), ty - size); self.grow(tx, ty + size * 1.25 * (len(lines) - 1) + 4)
        gap = 4 if dx >= 0 else -4
        self.over.append(f'<line x1="{px:.1f}" y1="{py:.1f}" x2="{tx - gap:.1f}" y2="{ty - size * 0.35:.1f}" stroke="{colour}" stroke-width="0.9"/>'
                         f'<circle cx="{px:.1f}" cy="{py:.1f}" r="1.8" fill="{colour}"/>')
        spans = "".join(f'<tspan x="{tx:.1f}" dy="{0 if i == 0 else size * 1.25:.1f}">{l}</tspan>' for i, l in enumerate(lines))
        self.over.append(f'<text x="{tx:.1f}" y="{ty:.1f}" {FONT} font-size="{size}" fill="{colour}" text-anchor="{anchor}" paint-order="stroke" stroke="#ffffff" '
                         f'stroke-width="3" stroke-linejoin="round"' + (' font-weight="bold"' if bold else "") + f'>{spans}</text>')

    def svg(self, title=""):
        e, n = 1e-6, len(self.objs)
        def behind(a, b): return a[0] >= b[3] - e or a[4] <= b[1] + e or a[5] <= b[2] + e
        def far(i): a = self.objs[i][0]; return a[0] * self.ca - a[4] * self.cb - a[5] * self.rise
        after, need = [[] for _ in range(n)], [0] * n
        for i in range(n):
            for j in range(n):
                A, B = self.objs[i], self.objs[j]
                if i != j and A[1][0] < B[1][2] and B[1][0] < A[1][2] and A[1][1] < B[1][3] and B[1][1] < A[1][3] and behind(A[0], B[0]) and not behind(B[0], A[0]):
                    after[i].append(j); need[j] += 1
        ready, out, done = [i for i in range(n) if not need[i]], [], set()
        while len(out) < n:
            if not ready: ready = [max((i for i in range(n) if i not in done), key=far)]      # a ring of parts each behind the next: break it
            i = max(ready, key=far); ready.remove(i)
            if i in done: continue
            done.add(i); out.append(i)
            for j in after[i]:
                need[j] -= 1
                if need[j] == 0 and j not in done: ready.append(j)
        x0, y0, x1, y1 = self.ext[0] - 14, self.ext[1] - 14, self.ext[2] + 14, self.ext[3] + 14
        head = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{x0:.0f} {y0:.0f} {x1 - x0:.0f} {y1 - y0:.0f}" width="{x1 - x0:.0f}" height="{y1 - y0:.0f}">'
                + (f"<title>{title}</title>" if title else "") + f'<rect x="{x0:.0f}" y="{y0:.0f}" width="{x1 - x0:.0f}" height="{y1 - y0:.0f}" fill="#ffffff"/>')
        return head + "\n" + "\n".join(s for i in out for s in self.objs[i][2]) + "\n" + "\n".join(self.over) + "\n</svg>\n"

def hull(pts):
    """Outline of a set of screen points (Andrew's monotone chain)."""
    pts = sorted(set((round(x, 2), round(y, 2)) for x, y in pts))
    def half(seq):
        h = []
        for p in seq:
            while len(h) >= 2 and (h[-1][0] - h[-2][0]) * (p[1] - h[-2][1]) - (h[-1][1] - h[-2][1]) * (p[0] - h[-2][0]) <= 0: h.pop()
            h.append(p)
        return h
    lower, upper = half(pts), half(reversed(pts))
    return lower[:-1] + upper[:-1]
