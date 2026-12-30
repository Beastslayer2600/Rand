# From OpenStreetMap's ways to a road network a game can drive on. Real shapes and names; the two
# halves of a dual road become one line with a width, and the four corners of a crossing one point.
#
#   py Scripts/roads.py            writes Saved/OSM/<town>.graph.json and a picture of each
#
# Data: (c) OpenStreetMap contributors, ODbL 1.0. What comes out is derived from it and stays under
# the same licence (Licenses/OpenStreetMap.txt). Fetched once by .claude/skills/rand/scripts/osm_streets.py.
import collections
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OSM = os.path.join(ROOT, "Saved", "OSM")
# name: the point that becomes 0, 0 and the box that is built (south, west, north, east)
TOWNS = {"sandton": ((-26.1075, 28.0545), (-26.1135, 28.0480, -26.1015, 28.0620)), "centurion": ((-25.8570, 28.1890), (-25.8640, 28.1810, -25.8490, 28.1960))}
RANK = {"motorway": 5, "trunk": 4, "primary": 4, "secondary": 3, "tertiary": 2, "unclassified": 1, "residential": 1}
REACH = 11            # metres either side of a line: what is closer together than twice this becomes one road
SPUR, NEAR = 32.0, 27.0   # a dead end shorter than this is noise; junctions closer than this are one


def thin(a):
    """Zhang and Suen: down to a line one pixel wide."""
    while True:
        changed = False
        for step in (0, 1):
            p = np.pad(a, 1)
            n = [p[:-2, 1:-1], p[:-2, 2:], p[1:-1, 2:], p[2:, 2:], p[2:, 1:-1], p[2:, :-2], p[1:-1, :-2], p[:-2, :-2]]
            b = sum(x.astype(np.uint8) for x in n)
            t = sum((~n[i] & n[(i + 1) % 8]).astype(np.uint8) for i in range(8))
            c = (~(n[0] & n[2] & n[4]) & ~(n[2] & n[4] & n[6])) if step == 0 else (~(n[0] & n[2] & n[6]) & ~(n[0] & n[4] & n[6]))
            gone = a & (b >= 2) & (b <= 6) & (t == 1) & c
            if gone.any():
                a = a & ~gone
                changed = True
        if not changed:
            return a


def fill_holes(a, small):
    """Background patches smaller than this many pixels (traffic islands) belong to the road."""
    h, w = a.shape
    seen = a.copy()
    for y, x in zip(*np.nonzero(~a)):
        if seen[y, x]:
            continue
        patch, stack = [], [(y, x)]
        seen[y, x] = True
        while stack:
            v, u = stack.pop()
            patch.append((v, u))
            for q, r in ((v + 1, u), (v - 1, u), (v, u + 1), (v, u - 1)):
                if 0 <= q < h and 0 <= r < w and not seen[q, r]:
                    seen[q, r] = True
                    stack.append((q, r))
        if len(patch) < small:
            for v, u in patch:
                a[v, u] = True
    return a


def length(line):
    return sum(math.dist(a, b) for a, b in zip(line, line[1:]))


def simple(line, tol):
    """Douglas and Peucker."""
    if len(line) < 3:
        return line
    (x0, y0), (x1, y1) = line[0], line[-1]
    d = math.dist(line[0], line[-1])
    off = [abs((x1 - x0) * (y0 - y) - (x0 - x) * (y1 - y0)) / d if d > 1e-6 else math.dist((x, y), line[0]) for x, y in line[1:-1]]
    k = max(range(len(off)), key=off.__getitem__)
    return [line[0], line[-1]] if off[k] < tol else simple(line[:k + 2], tol)[:-1] + simple(line[k + 1:], tol)


def smooth(line, r=6):
    p = np.asarray(line, float)
    out = [tuple(p[0])]
    for i in range(1, len(p) - 1):
        k = min(r, i, len(p) - 1 - i)
        out.append(tuple(p[i - k:i + k + 1].mean(0)))
    return out + [tuple(p[-1])]


def town(name):
    (lat0, lon0), (south, west, north, east) = TOWNS[name]
    data = json.load(open(os.path.join(OSM, name + ".osm.json"), encoding="utf-8"))["elements"]
    where = {e["id"]: (e["lat"], e["lon"]) for e in data if e["type"] == "node"}
    kx = math.cos(math.radians(lat0)) * 111320.0
    pos = lambda la, lo: ((lo - lon0) * kx, (lat0 - la) * 110574.0)          # metres, x east, y south
    (x0, y0), (x1, y1) = pos(north, west), pos(south, east)
    ways = []
    for e in data:
        t = e.get("tags", {})
        kind = t.get("highway", "").replace("_link", "")
        if e["type"] != "way" or kind not in RANK or t.get("access") in ("private", "no"):
            continue
        p = [pos(g["lat"], g["lon"]) for g in e["geometry"]] if "geometry" in e else [pos(*where[i]) for i in e["nodes"] if i in where]
        if len(p) > 1:
            ways.append((p, kind, t.get("name", ""), t.get("oneway") == "yes" or t.get("junction") == "roundabout", t.get("junction") == "roundabout"))
    pad = 40
    w, h = int(x1 - x0) + 2 * pad, int(y1 - y0) + 2 * pad
    im = Image.new("1", (w, h))
    d = ImageDraw.Draw(im)
    to = lambda q: (q[0] - x0 + pad, q[1] - y0 + pad)
    for p, *_ in ways:
        q = [to(a) for a in p]
        d.line(q, fill=1, width=2 * REACH)
        for u, v in q:
            d.ellipse((u - REACH, v - REACH, u + REACH, v + REACH), fill=1)
    bone = thin(fill_holes(np.array(im, bool), 1500))

    # pixels to nodes and edges
    ys, xs = np.nonzero(bone)
    on = set(zip(xs.tolist(), ys.tolist()))
    round_ = lambda p: [(p[0] + i, p[1] + j) for i, j in ((1, 0), (0, 1), (-1, 0), (0, -1), (1, 1), (-1, 1), (-1, -1), (1, -1)) if (p[0] + i, p[1] + j) in on]
    special = {p for p in on if len(round_(p)) != 2}
    group, middle = {}, []
    for p in special:
        if p in group:
            continue
        stack, members = [p], []
        group[p] = len(middle)
        while stack:
            q = stack.pop()
            members.append(q)
            for r in round_(q):
                if r in special and r not in group:
                    group[r] = len(middle)
                    stack.append(r)
        middle.append(tuple(np.mean(members, 0)))
    edges, used = [], set()
    for p in special:
        for q in round_(p):
            if q in special or (p, q) in used:
                continue
            line, last, now = [p], p, q
            while now not in special:
                line.append(now)
                nexts = [r for r in round_(now) if r != last and r not in line[-3:]]
                if not nexts:
                    break
                nexts.sort(key=lambda r: (r not in special, abs(r[0] - now[0]) + abs(r[1] - now[1])))
                last, now = now, nexts[0]
            if now in special:
                used.add((now, line[-1]))
                edges.append([group[p], group[now], [middle[group[p]]] + line[1:] + [middle[group[now]]]])
    alive = [True] * len(middle)

    def degree():
        c = collections.Counter()
        for a, b, _ in edges:
            c[a] += 1
            c[b] += 1
        return c
    inside = lambda p: pad + 3 < p[0] < w - pad - 3 and pad + 3 < p[1] < h - pad - 3

    for _ in range(12):                                  # spurs off, near junctions together, chains into one
        c, before = degree(), (len(edges), sum(alive))
        edges = [e for e in edges if not (length(e[2]) < SPUR and (c[e[0]] == 1 or c[e[1]] == 1) and inside(middle[e[0]]) and inside(middle[e[1]]))]
        c = degree()
        for e in list(edges):
            a, b, line = e
            if a != b and length(line) < NEAR and c[a] > 1 and c[b] > 1:
                middle[a] = ((middle[a][0] + middle[b][0]) / 2, (middle[a][1] + middle[b][1]) / 2)
                alive[b] = False
                edges.remove(e)
                for o in edges:
                    for k, end in ((0, 0), (1, -1)):
                        if o[k] == b:
                            o[k] = a
                        if o[k] == a:
                            o[2][end] = middle[a]
                edges = [o for o in edges if not (o[0] == o[1] and length(o[2]) < 90)]
                break
        c = degree()
        for n, k in c.items():
            if k != 2:
                continue
            two = [e for e in edges if n in (e[0], e[1])]
            if len(two) != 2 or two[0][0] == two[0][1] or two[1][0] == two[1][1]:
                continue
            p, q = two
            first = p[2] if p[1] == n else p[2][::-1]
            second = q[2] if q[0] == n else q[2][::-1]
            edges.remove(p)
            edges.remove(q)
            edges.append([p[0] if p[1] == n else p[1], q[1] if q[0] == n else q[0], first + second[1:]])
            alive[n] = False
            break
        else:
            if before == (len(edges), sum(alive)) and _ > 3:
                break
    while True:                                          # the loop above does one join a round: finish them
        c = degree()
        hit = next((n for n, k in c.items() if k == 2 and len([e for e in edges if n in (e[0], e[1])]) == 2 and not any(e[0] == e[1] for e in edges if n in (e[0], e[1]))), None)
        close = next((e for e in edges if e[0] != e[1] and length(e[2]) < NEAR and c[e[0]] > 1 and c[e[1]] > 1), None)
        if hit is None and close is None:
            break
        if hit is not None:
            p, q = [e for e in edges if hit in (e[0], e[1])]
            first = p[2] if p[1] == hit else p[2][::-1]
            second = q[2] if q[0] == hit else q[2][::-1]
            edges.remove(p)
            edges.remove(q)
            edges.append([p[0] if p[1] == hit else p[1], q[1] if q[0] == hit else q[0], first + second[1:]])
        else:
            a, b, _l = close
            middle[a] = ((middle[a][0] + middle[b][0]) / 2, (middle[a][1] + middle[b][1]) / 2)
            edges.remove(close)
            for o in edges:
                for k, end in ((0, 0), (1, -1)):
                    if o[k] == b:
                        o[k] = a
                    if o[k] == a:
                        o[2][end] = middle[a]
            edges = [o for o in edges if not (o[0] == o[1] and length(o[2]) < 90)]

    # what each one is called, how big it is and which way it runs: ask the ways that lie along it
    feelers = []
    for p, kind, label, oneway, ring in ways:
        for a, b in zip(p, p[1:]):
            m = math.dist(a, b)
            for k in range(max(1, int(m // 8))):
                t = (k + 0.5) / max(1, int(m // 8))
                feelers.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, (b[0] - a[0]) / max(m, 1e-6), (b[1] - a[1]) / max(m, 1e-6), kind, label, oneway))
    F = np.array([f[:4] for f in feelers])
    out = []
    for a, b, line in edges:
        line = simple(smooth([(q[0] - pad + x0, q[1] - pad + y0) for q in line]), 1.1)
        names, kinds, forth, back, both = collections.Counter(), collections.Counter(), 0, 0, 0
        for u, v in zip(line, line[1:]):
            m = math.dist(u, v)
            if m < 1:
                continue
            dx, dy = (v[0] - u[0]) / m, (v[1] - u[1]) / m
            for k in range(max(1, int(m // 10))):
                t = (k + 0.5) / max(1, int(m // 10))
                px, py = u[0] + (v[0] - u[0]) * t, u[1] + (v[1] - u[1]) * t
                close = np.nonzero((np.hypot(F[:, 0] - px, F[:, 1] - py) < 19) & (abs(F[:, 2] * dx + F[:, 3] * dy) > 0.86))[0]
                for i in close:
                    f = feelers[i]
                    names[f[5]] += 1 if f[5] else 0.2
                    kinds[f[4]] += 1
                    if not f[6]:
                        both += 1
                    elif f[2] * dx + f[3] * dy > 0:
                        forth += 1
                    else:
                        back += 1
        if not kinds:
            continue
        kind = max(kinds, key=lambda k: (kinds[k] > 0.25 * sum(kinds.values()), RANK[k]))
        total = forth + back + both
        way = 1 if forth > 0.85 * total else -1 if back > 0.85 * total else 0
        if way < 0:
            a, b, line, way = b, a, line[::-1], 1
        out.append(dict(a=a, b=b, line=[(round(q[0], 2), round(q[1], 2)) for q in line], name=names.most_common(1)[0][0], kind=kind, oneway=bool(way), dual=forth > 0.2 * total and back > 0.2 * total))
    ids = {n: i for i, n in enumerate(sorted({e["a"] for e in out} | {e["b"] for e in out}))}
    nodes = [None] * len(ids)
    for e in out:
        e["a"], e["b"] = ids[e["a"]], ids[e["b"]]
        nodes[e["a"]], nodes[e["b"]] = e["line"][0], e["line"][-1]
    for e in out:
        e["line"][0], e["line"][-1] = nodes[e["a"]], nodes[e["b"]]
    edge_of = lambda p: not (x0 + 6 < p[0] < x1 - 6 and y0 + 6 < p[1] < y1 - 6)
    return dict(town=name, box=(x0, y0, x1, y1), nodes=nodes, border=[bool(edge_of(p)) for p in nodes], edges=out)


def draw(g, path, scale=0.68):
    x0, y0, x1, y1 = g["box"]
    im = Image.new("RGB", (int((x1 - x0) * scale), int((y1 - y0) * scale)), (28, 34, 30))
    d, f = ImageDraw.Draw(im), ImageFont.truetype("arial.ttf", 11)
    to = lambda q: ((q[0] - x0) * scale, (q[1] - y0) * scale)
    for e in g["edges"]:
        colour = {4: (220, 170, 60), 3: (230, 210, 90), 2: (200, 200, 200), 1: (130, 130, 135)}.get(RANK[e["kind"]], (230, 120, 60))
        d.line([to(q) for q in e["line"]], fill=colour, width=7 if e["dual"] else 3)
        m = e["line"][len(e["line"]) // 2]
        if length(e["line"]) > 110:
            d.text((to(m)[0] + 4, to(m)[1] - 6), e["name"] + (" >" if e["oneway"] else ""), font=f, fill=(255, 255, 255))
    deg = collections.Counter(n for e in g["edges"] for n in (e["a"], e["b"]))
    for i, n in enumerate(g["nodes"]):
        u, v = to(n)
        d.ellipse((u - 4, v - 4, u + 4, v + 4), fill=(230, 70, 60) if g["border"][i] else (90, 200, 120) if deg[i] > 2 else (90, 140, 230))
    im.save(path)
    return im


SPELLING = {"Hendrik Verwoed Drive North": "Hendrik Verwoerd Drive North"}      # slips in the source
MIDDLE = {"sandton": (300.0, -2720.0), "centurion": (1200.0, -6120.0)}     # metres, in the world of the game
NORTH = (108.0, -460.0)                 # where the old town lets the highway out: the crossing of X[7] and Y[0] in RANDCity.h


def highway(towns):
    """Shorter than life: out of town in the north, past Sandton, on to Centurion. It leaves and enters a town the way the street there runs."""
    def gate(town_, street, side):
        # The end of that street that lies furthest out on that side, and the way out of town there.
        ends = []
        for e in towns[town_]["edges"]:
            if e["name"] == street and not e["oneway"]:     # a one-way street would let traffic out and never in
                ends += [(e["line"][0], e["line"][1]), (e["line"][-1], e["line"][-2])]
        end, before = max(ends, key=lambda p: p[0][0] * side[0] + p[0][1] * side[1])
        m = math.dist(end, before)
        mx, my = MIDDLE[town_]
        return (end[0] + mx, end[1] + my), ((end[0] - before[0]) / m, (end[1] - before[1]) / m)

    def bend(points, radii, step=14.0):
        # Straights, and an arc of the given radius at every corner between them.
        out = [points[0]]
        for a, v, b, r in zip(points, points[1:], points[2:], radii):
            m, n = math.dist(a, v), math.dist(v, b)
            i, o = ((v[0] - a[0]) / m, (v[1] - a[1]) / m), ((b[0] - v[0]) / n, (b[1] - v[1]) / n)
            turn = math.atan2(i[0] * o[1] - i[1] * o[0], i[0] * o[0] + i[1] * o[1])
            cut = r * math.tan(abs(turn) / 2)
            assert cut < m and cut < n, ("no room for the bend at", v, round(cut), round(m), round(n))
            side = 1 if turn > 0 else -1
            at = (v[0] - i[0] * cut, v[1] - i[1] * cut)
            mid = (at[0] - i[1] * side * r, at[1] + i[0] * side * r)
            k = max(2, round(abs(turn) * r / step))
            for q in range(k + 1):
                f = turn * q / k
                x, y = at[0] - mid[0], at[1] - mid[1]
                out.append((mid[0] + x * math.cos(f) - y * math.sin(f), mid[1] + x * math.sin(f) + y * math.cos(f)))
        return out + [points[-1]]

    def out_of(end, way, m):
        return (end[0] + way[0] * m, end[1] + way[1] * m)
    slip = (NORTH[0], NORTH[1] - 90.0)
    lines = [("M1 North", 2, [NORTH, slip])]            # as wide as the crossing it leaves from
    (e0, d0), (s1, d1), (e1, d2) = gate("sandton", "Katherine Street", (1, 0)), gate("sandton", "Rivonia Road", (0, -1)), gate("centurion", "West Avenue", (0.4, 1))
    lines.append(("M1 North", 4, bend([slip, (slip[0], -1000), (1400, -2080), (1400, e0[1] + d0[1] / d0[0] * (1400 - e0[0])), e0], (700, 700, 120))))
    lines.append(("N1 North", 4, bend([s1, out_of(s1, d1, 330), (1900, -4500), out_of(e1, d2, 340), e1], (300, 500, 150))))
    for label, _, line in lines[1:]:
        worst = min(((math.dist(a, b) + math.dist(b, c)) / 2 / max(1e-6, abs(math.remainder(math.atan2(c[1] - b[1], c[0] - b[0]) - math.atan2(b[1] - a[1], b[0] - a[0]), math.tau))), b)
                    for a, b, c in zip(line, line[1:], line[2:]))
        print("ROADS %s %.0f m, tightest bend %.0f m radius at (%.0f, %.0f)" % (label, length(line), worst[0], *worst[1]))
    return lines


def joined(g):
    """Only what can be driven to: bits that are cut off by the edge of the map lead nowhere and go."""
    group = list(range(len(g["nodes"])))

    def root(n):
        while group[n] != n:
            n = group[n]
        return n
    for e in g["edges"]:
        group[root(e["a"])] = root(e["b"])
    size = collections.Counter()
    for e in g["edges"]:
        size[root(e["a"])] += length(e["line"])
    main = size.most_common(1)[0][0]
    gone = [e for e in g["edges"] if root(e["a"]) != main]
    print("ROADS", g["town"], "not joined to the rest and left out:", sorted({e["name"] or "unnamed" for e in gone}), "%.1f km" % (sum(length(e["line"]) for e in gone) / 1000))
    g["edges"] = [e for e in g["edges"] if root(e["a"]) == main]
    return tidy(g)


def table(towns):
    """RANDRoadsData.inl: what FRANDRoads reads. Centimetres, x east, y south, round the middle of each town."""
    towns = {name: joined(g) for name, g in towns.items()}
    for g in towns.values():
        for e in g["edges"]:
            e["name"] = SPELLING.get(e["name"], e["name"])
    names = sorted({e["name"] or "Unnamed road" for g in towns.values() for e in g["edges"]})
    out = ["// Written by Scripts/roads.py. Do not edit.", "//", "// Street data (c) OpenStreetMap contributors, Open Database License 1.0 (Licenses/OpenStreetMap.txt).",
           "// This table is derived from it and may be used and shared under the same licence.", "", "const TCHAR* const RoadNames[] = {"]
    out += ["\tTEXT(\"%s\")," % n.replace('"', "") for n in names] + ["};"]
    for town_, g in towns.items():
        n = town_.capitalize()
        out += ["", "const FTownPoint %sPoints[] = {" % n] + ["\t{ %.1ff, %.1ff }," % (x * 100, y * 100) for x, y in g["nodes"]] + ["};", "const FTownPoint %sBends[] = {" % n]
        first, rows = 0, []
        for e in g["edges"]:
            out.append("\t" + " ".join("{ %.1ff, %.1ff }," % (x * 100, y * 100) for x, y in e["line"]))
            kind = 3 if e["dual"] or RANK[e["kind"]] >= 4 else 2 if RANK[e["kind"]] >= 2 else 1
            rows.append("\t{ %d, %d, %d, %d, %d, %s, %d }," % (e["a"], e["b"], first, len(e["line"]), kind, "true" if e["oneway"] else "false", names.index(e["name"] or "Unnamed road")))
            first += len(e["line"])
        out += ["};", "const FTownRoad %sRoads[] = {" % n] + rows + ["};"]
    road = highway(towns)
    out += ["", "// The road between the towns, in the world and not round any middle. Not from OpenStreetMap: it is much shorter than life.", "const FTownPoint HighwayBends[] = {"]
    out += ["\t" + " ".join("{ %.1ff, %.1ff }," % (x * 100, y * 100) for x, y in line) for _, _, line in road]
    out += ["};", "struct FHighwayBit { const TCHAR* Name; uint8 Kind; int16 First, Num; };", "const FHighwayBit HighwayRoads[] = {"]
    first = 0
    for label, kind, line in road:
        out.append("\t{ TEXT(\"%s\"), %d, %d, %d }," % (label, kind, first, len(line)))
        first += len(line)
    out += ["};"]
    open(os.path.join(ROOT, "Source", "RAND", "RANDRoadsData.inl"), "w", encoding="utf-8", newline="\n").write("\n".join(out) + "\n")
    print("ROADS table:", len(names), "names,", sum(len(g["edges"]) for g in towns.values()), "roads")


def tidy(g):
    """Stubs of a few metres that only lead off the map go, and what they leave behind."""
    for _ in range(3):
        deg = collections.Counter(n for e in g["edges"] for n in (e["a"], e["b"]))
        g["edges"] = [e for e in g["edges"] if e["a"] != e["b"] and not (length(e["line"]) < 34 and 1 in (deg[e["a"]], deg[e["b"]]))]
    used = sorted({n for e in g["edges"] for n in (e["a"], e["b"])})
    new = {n: i for i, n in enumerate(used)}
    for e in g["edges"]:
        e["a"], e["b"] = new[e["a"]], new[e["b"]]
    g["nodes"], g["border"] = [g["nodes"][n] for n in used], [g["border"][n] for n in used]
    return g


if __name__ == "__main__":
    if sys.argv[1:] == ["table"]:       # only the highway and the table, from the graphs of the last full run
        table({name: json.load(open(os.path.join(OSM, name + ".graph.json"), encoding="utf-8")) for name in TOWNS})
        sys.exit()
    pics, towns = [], {}
    for name in sys.argv[1:] or TOWNS:
        g = towns[name] = tidy(town(name))
        json.dump(g, open(os.path.join(OSM, name + ".graph.json"), "w", encoding="utf-8"), indent=0)
        deg = collections.Counter(n for e in g["edges"] for n in (e["a"], e["b"]))
        print("ROADS", name, len(g["nodes"]), "points,", len(g["edges"]), "roads,", round(sum(length(e["line"]) for e in g["edges"]) / 1000, 1), "km;", sum(k > 2 for k in deg.values()), "junctions,",
              sum(g["border"]), "leave the map,", sum(k == 1 and not g["border"][i] for i, k in deg.items()), "dead ends;", sum(e["dual"] for e in g["edges"]), "dual,", sum(e["oneway"] for e in g["edges"]), "one-way; shortest", round(min(length(e["line"]) for e in g["edges"])), "m")
        pics.append(draw(g, os.path.join(OSM, name + ".graph.png")))
    if len(pics) == 2:
        both = Image.new("RGB", (pics[0].width + pics[1].width + 8, max(p.height for p in pics)))
        both.paste(pics[0], (0, 0))
        both.paste(pics[1], (pics[0].width + 8, 0))
        both.save(os.path.join(OSM, "both.graph.png"))
    if len(towns) == len(TOWNS):
        table(towns)
