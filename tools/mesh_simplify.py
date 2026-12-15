"""Reduce the triangles of a mesh by edge collapse with the quadric error metric (Garland and Heckbert, 1997).

The mesh has places and, for each triangle, the texture coordinates of its three corners. A place is shared by every triangle that
uses it. A place on the border of a texture island (a seam) holds more than one texture coordinate, one for each side.

A collapse removes one place R and moves its triangles to the place K at the other end of an edge. No place ever moves, so the shape
changes only by the triangles that disappear. A corner that moves from R to K takes the texture coordinate of K that is nearest to
its own, so a smooth surface keeps its texture and a seam keeps the island of the corner.

Rules:
  * A place on the border of the mesh is removed only along a border edge, so the outline stays closed. The border edges carry
    extra planes in the quadrics, so the outline resists.
  * A place on a seam is removed only when no other collapse is left (second pass), at a higher cost.
  * A collapse that turns a triangle over is refused.
  * The reduction stops when the surface has lost more than MAX_AREA_LOSS of its area, even if the target is not reached. A thin sheet
    (hair, cloth) loses area when the collapses eat it from the border, and that is a hole. A smooth bend loses much less.

The tool is slow for a mesh of 100000 triangles (Python), but it runs when a pack is built and not in the game.
"""
import heapq
import math

BORDER_WEIGHT = 10.0
SEAM_COST = 8.0
FLIP_LIMIT = 0.2
UV_SAME = 1.0e-6
MAX_AREA_LOSS = 0.01


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def length(a):
    return math.sqrt(dot(a, a))


def plane_quadric(normal, point, weight):
    """The quadric of a plane with a unit normal through point, times weight: 10 numbers of the symmetric matrix."""
    a, b, c = normal
    d = -dot(normal, point)
    w = weight
    return [w * a * a, w * a * b, w * a * c, w * a * d, w * b * b, w * b * c, w * b * d, w * c * c, w * c * d, w * d * d]


def quadric_error(q, p):
    x, y, z = p
    return (q[0] * x * x + 2 * q[1] * x * y + 2 * q[2] * x * z + 2 * q[3] * x + q[4] * y * y + 2 * q[5] * y * z + 2 * q[6] * y
            + q[7] * z * z + 2 * q[8] * z + q[9])


def weld_origin(positions, tris, step=1.0e-6):
    """Merge the places that are at the same point. Returns (places, triangles, first) with the new numbers. first[k] is the number, in
    positions, of the first place that became place k, so that a value tied to a place (a skin weight) can follow it."""
    ids = {}
    places = []
    remap = []
    first = []
    for n, p in enumerate(positions):
        key = (round(p[0] / step), round(p[1] / step), round(p[2] / step))
        if key not in ids:
            ids[key] = len(places)
            places.append(tuple(p))
            first.append(n)
        remap.append(ids[key])
    return places, [tuple(remap[i] for i in t) for t in tris], first


def weld(positions, tris, step=1.0e-6):
    """Merge the places that are at the same point. Returns (places, triangles) with the new numbers."""
    places, new_tris, _ = weld_origin(positions, tris, step)
    return places, new_tris


class Simplifier:
    def __init__(self, places, tris, uvs):
        self.pos = [tuple(p) for p in places]
        self.faces = []
        self.uvs = []
        for t, uv in zip(tris, uvs):
            if t[0] != t[1] and t[1] != t[2] and t[0] != t[2]:
                self.faces.append(list(t))
                self.uvs.append([tuple(c) for c in uv])
        self.alive_faces = len(self.faces)
        self.area = 0.0
        for f in range(len(self.faces)):
            self.area += self.face_area(f)
        self.first_area = self.area
        count = len(self.pos)
        self.vfaces = [set() for _ in range(count)]
        for f, t in enumerate(self.faces):
            for v in t:
                self.vfaces[v].add(f)
        self.alive = [True] * count
        self.stamp = [0] * count
        self.quadric = [[0.0] * 10 for _ in range(count)]
        self.border = [False] * count
        self.seam = [False] * count
        self.build_quadrics()
        self.find_flags()

    def face_area(self, f):
        return length(self.face_normal(f)) * 0.5

    def face_normal(self, f, replace=None, to=None):
        t = self.faces[f]
        pts = [self.pos[v] if v != replace else to for v in t]
        n = cross(sub(pts[1], pts[0]), sub(pts[2], pts[0]))
        return n

    def build_quadrics(self):
        for f, t in enumerate(self.faces):
            n = self.face_normal(f)
            area2 = length(n)
            if area2 == 0.0:
                continue
            unit = (n[0] / area2, n[1] / area2, n[2] / area2)
            q = plane_quadric(unit, self.pos[t[0]], area2 * 0.5)
            for v in t:
                self.add(self.quadric[v], q)
        # A border edge gets a plane that holds the outline: it contains the edge and stands on the triangle.
        edges = {}
        for f, t in enumerate(self.faces):
            for k in range(3):
                a, b = t[k], t[(k + 1) % 3]
                edges.setdefault((min(a, b), max(a, b)), []).append((f, a, b))
        self.edge_faces = edges
        for (a, b), users in edges.items():
            if len(users) != 1:
                continue
            f = users[0][0]
            n = self.face_normal(f)
            nl = length(n)
            if nl == 0.0:
                continue
            e = sub(self.pos[b], self.pos[a])
            side = cross(e, (n[0] / nl, n[1] / nl, n[2] / nl))
            sl = length(side)
            if sl == 0.0:
                continue
            q = plane_quadric((side[0] / sl, side[1] / sl, side[2] / sl), self.pos[a], BORDER_WEIGHT * sl * sl)
            self.add(self.quadric[a], q)
            self.add(self.quadric[b], q)

    @staticmethod
    def add(into, q):
        for i in range(10):
            into[i] += q[i]

    def find_flags(self):
        for (a, b), users in self.edge_faces.items():
            if len(users) == 1:
                self.border[a] = True
                self.border[b] = True
        for v in range(len(self.pos)):
            first = None
            for f in self.vfaces[v]:
                uv = self.uvs[f][self.faces[f].index(v)]
                if first is None:
                    first = uv
                elif abs(uv[0] - first[0]) > UV_SAME or abs(uv[1] - first[1]) > UV_SAME:
                    self.seam[v] = True
                    break

    def wedges(self, k):
        """The texture coordinates of the corners at place k, without repeats."""
        out = []
        for f in self.vfaces[k]:
            uv = self.uvs[f][self.faces[f].index(k)]
            for w in out:
                if abs(w[0] - uv[0]) <= UV_SAME and abs(w[1] - uv[1]) <= UV_SAME:
                    break
            else:
                out.append(uv)
        return out

    def neighbors(self, v):
        out = set()
        for f in self.vfaces[v]:
            out.update(self.faces[f])
        out.discard(v)
        return out

    def is_border_edge(self, a, b):
        """An edge with one triangle only. It is counted on the triangles that are left, so a new edge is right too."""
        return len(self.vfaces[a] & self.vfaces[b]) == 1

    def can_remove(self, r, k, seams_free):
        if self.border[r] and not self.is_border_edge(r, k):
            return False
        if self.seam[r] and not seams_free:
            return False
        for f in self.vfaces[r]:
            t = self.faces[f]
            if k in t:
                continue
            before = self.face_normal(f)
            after = self.face_normal(f, r, self.pos[k])
            lb, la = length(before), length(after)
            if lb == 0.0 or la == 0.0 or dot(before, after) / (lb * la) < FLIP_LIMIT:
                return False
        return True

    def cost(self, r, k, seams_free):
        q = [self.quadric[r][i] + self.quadric[k][i] for i in range(10)]
        cost = quadric_error(q, self.pos[k])
        if self.seam[r]:
            cost = cost * SEAM_COST + SEAM_COST * 1.0e-9
        return max(cost, 0.0)

    def push_edge(self, heap, a, b, seams_free):
        for r, k in ((a, b), (b, a)):
            if self.can_remove(r, k, seams_free):
                heapq.heappush(heap, (self.cost(r, k, seams_free), r, k, self.stamp[r], self.stamp[k]))

    def collapse(self, r, k):
        wedges = self.wedges(k)
        for f in list(self.vfaces[r]):
            t = self.faces[f]
            self.area -= self.face_area(f)
            if k in t:
                for v in t:
                    self.vfaces[v].discard(f)
                self.faces[f] = None
                self.alive_faces -= 1
                continue
            slot = t.index(r)
            uv = self.uvs[f][slot]
            if wedges:
                best = min(wedges, key=lambda w: (w[0] - uv[0]) ** 2 + (w[1] - uv[1]) ** 2)
                self.uvs[f][slot] = best
            t[slot] = k
            self.vfaces[k].add(f)
            self.area += self.face_area(f)
        self.vfaces[r] = set()
        self.alive[r] = False
        for i in range(10):
            self.quadric[k][i] += self.quadric[r][i]
        if self.seam[r]:
            self.seam[k] = True
        if self.border[r]:
            self.border[k] = True
        self.stamp[k] += 1

    def run(self, target):
        for seams_free in (False, True):
            heap = []
            for v in range(len(self.pos)):
                if self.alive[v]:
                    for w in self.neighbors(v):
                        if v < w:
                            self.push_edge(heap, v, w, seams_free)
            while heap and self.alive_faces > target and self.area >= self.first_area * (1.0 - MAX_AREA_LOSS):
                cost, r, k, sr, sk = heapq.heappop(heap)
                if not self.alive[r] or not self.alive[k] or self.stamp[r] != sr or self.stamp[k] != sk:
                    continue
                if k not in self.neighbors(r) or not self.can_remove(r, k, seams_free):
                    continue
                self.collapse(r, k)
                for w in self.neighbors(k):
                    self.push_edge(heap, k, w, seams_free)
            if self.alive_faces <= target or self.area < self.first_area * (1.0 - MAX_AREA_LOSS):
                break

    def result(self, with_origin=False):
        used = {}
        places = []
        tris = []
        uvs = []
        for f, t in enumerate(self.faces):
            if t is None:
                continue
            ids = []
            for v in t:
                if v not in used:
                    used[v] = len(places)
                    places.append(self.pos[v])
                ids.append(used[v])
            if ids[0] == ids[1] or ids[1] == ids[2] or ids[0] == ids[2]:
                continue
            tris.append(tuple(ids))
            uvs.append(tuple(self.uvs[f]))
        if with_origin:
            # A collapse moves a corner onto a place that stays, so each place of the result is a place of the input.
            origin = [0] * len(places)
            for old, new in used.items():
                origin[new] = old
            return places, tris, uvs, origin
        return places, tris, uvs


def simplify(places, tris, uvs, target):
    """Reduce the triangles to about target. places must be welded (see weld). Returns (places, triangles, texture corners)."""
    work = Simplifier(places, tris, uvs)
    if work.alive_faces > target:
        work.run(target)
    return work.result()


def simplify_origin(places, tris, uvs, target):
    """Like simplify, and a fourth result: for each place of the result, its number in places."""
    work = Simplifier(places, tris, uvs)
    if work.alive_faces > target:
        work.run(target)
    return work.result(with_origin=True)
