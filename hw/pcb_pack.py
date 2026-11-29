"""Greedy placer for the small parts: each part goes to the free spot nearest its anchor.
Works on plain rectangles in millimetres (x0, y0, x1, y1) and knows nothing about KiCad."""
import math

GRID, REACH = 0.25, 40.0
_n = int(REACH / GRID)
OFFSETS = sorted((math.hypot(i, j), i * GRID, j * GRID) for i in range(-_n, _n + 1) for j in range(-_n, _n + 1))

def hit(a, b): return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]
def grow(r, m): return (r[0] - m, r[1] - m, r[2] + m, r[3] + m)
def gap(a, b):
    """Distance between two rectangles, negative when they overlap."""
    dx, dy = max(a[0] - b[2], b[0] - a[2]), max(a[1] - b[3], b[1] - a[3])
    return math.hypot(max(dx, 0), max(dy, 0)) if max(dx, dy) > 0 else max(dx, dy)

class Packer:
    def __init__(self, inside, blocked, spacing=0.05):
        self.inside, self.blocked, self.spacing, self.placed = inside, list(blocked), spacing, {}

    def free(self, r):
        b = self.inside
        if r[0] < b[0] or r[1] < b[1] or r[2] > b[2] or r[3] > b[3]: return False
        for i, o in enumerate(self.blocked):
            if hit(r, o):
                self.blocked.insert(0, self.blocked.pop(i))     # the same obstacle usually blocks the next try too
                return False
        return True

    def place(self, ref, w, h, anchor, turns=(0, 90)):
        """Put a w x h rectangle as near to anchor as it fits; returns centre x, y and rotation."""
        ax, ay = (round(v / GRID) * GRID for v in anchor)
        for _, dx, dy in OFFSETS:
            for rot in turns:
                hw, hh = (w / 2, h / 2) if rot % 180 == 0 else (h / 2, w / 2)
                x, y = ax + dx, ay + dy
                r = (x - hw, y - hh, x + hw, y + hh)
                if self.free(r):
                    self.blocked.append(grow(r, self.spacing))
                    self.placed[ref] = (x, y, rot, r)
                    return x, y, rot
        raise SystemExit(f"no room for {ref} within {REACH} mm of {anchor}")
