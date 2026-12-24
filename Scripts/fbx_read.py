# Just enough of a binary FBX reader to get skinned meshes out of it: geometry, materials,
# bones and weights. Needs numpy. Used by make_people.py.
import struct
import zlib
import numpy as np

TYPES = {b"f": "f4", b"d": "f8", b"l": "i8", b"i": "i4", b"b": "i1", b"c": "i1"}


class Node:
    def __init__(self, name, props, kids):
        self.name, self.props, self.kids = name, props, kids

    def all(self, name):
        return [k for k in self.kids if k.name == name]

    def get(self, name):
        return next((k for k in self.kids if k.name == name), None)

    def val(self, name, default=None):
        k = self.get(name)
        return k.props[0] if k and k.props else default


def read(path):
    data = open(path, "rb").read()
    assert data[:18] == b"Kaydara FBX Binary", path + " is not a binary FBX"
    wide = struct.unpack_from("<I", data, 23)[0] >= 7500
    head, size = ("<QQQB", 25) if wide else ("<IIIB", 13)

    def node(at):
        end, n, _, ln = struct.unpack_from(head, data, at)
        if not end:
            return None, at + size
        at += size
        name = data[at:at + ln].decode()
        at += ln
        props = []
        for _ in range(n):
            t = data[at:at + 1]
            at += 1
            if t in b"YCIFDL":
                f = {b"Y": "<h", b"C": "<b", b"I": "<i", b"F": "<f", b"D": "<d", b"L": "<q"}[t]
                props.append(struct.unpack_from(f, data, at)[0])
                at += struct.calcsize(f)
            elif t in b"SR":
                k = struct.unpack_from("<I", data, at)[0]
                raw = data[at + 4:at + 4 + k]
                props.append(raw.split(b"\0\1")[0].decode("latin1") if t == b"S" else raw)
                at += 4 + k
            else:
                count, packed, k = struct.unpack_from("<III", data, at)
                raw = data[at + 12:at + 12 + k]
                props.append(np.frombuffer(zlib.decompress(raw) if packed else raw, dtype=TYPES[t], count=count))
                at += 12 + k
        kids = []
        while at < end:
            kid, at = node(at)
            if kid is None:
                break
            kids.append(kid)
        return Node(name, props, kids), end

    top, at = [], 27
    while True:
        n, at = node(at)
        if n is None:
            return Node("", [], top)
        top.append(n)


def euler(deg):
    x, y, z = np.radians(deg)
    cx, sx, cy, sy, cz, sz = np.cos(x), np.sin(x), np.cos(y), np.sin(y), np.cos(z), np.sin(z)
    return np.array([[cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx], [sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx], [-sy, cy * sx, cy * cx]])


def props70(n):
    p = n.get("Properties70")
    return {k.props[0]: k.props[4:] for k in p.kids} if p else {}


class Scene:
    def __init__(self, path):
        root = read(path)
        objects = root.get("Objects")
        self.by_id = {k.props[0]: k for k in objects.kids}
        self.kids, self.parents = {}, {}
        for c in root.get("Connections").kids:
            self.kids.setdefault(c.props[2], []).append(c.props[1])
            self.parents.setdefault(c.props[1], []).append(c.props[2])
        self.settings = {k: v[0] for k, v in props70(root.get("GlobalSettings")).items() if v}
        self.models = {i: n for i, n in self.by_id.items() if n.name == "Model"}
        self.name = {i: n.props[1] for i, n in self.by_id.items() if len(n.props) > 1}

    def under(self, i, kind):
        return [k for k in self.kids.get(i, []) if k in self.by_id and self.by_id[k].name == kind]

    def parent(self, i):
        return next((p for p in self.parents.get(i, []) if p in self.models), None)

    def local(self, i):
        p = props70(self.models[i])
        g = lambda k, d: np.array(p.get(k, d), dtype=float)[:3]
        m = np.eye(4)
        m[:3, :3] = euler(g("PreRotation", (0, 0, 0))) @ euler(g("Lcl Rotation", (0, 0, 0))) @ np.diag(g("Lcl Scaling", (1, 1, 1)))
        m[:3, 3] = g("Lcl Translation", (0, 0, 0))
        return m

    def world(self, i):
        p = self.parent(i)
        return self.world(p) @ self.local(i) if p else self.local(i)
