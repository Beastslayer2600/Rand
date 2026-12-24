# Refits the Rocketbox characters (fetch_people.py) onto Unreal's mannequin skeleton, so every
# animation, the ragdoll and the gun hand work on them unchanged. Writes SourceArt/People/NAME.glb
# and 1K textures for make_people.py to import. Needs numpy and pillow; no Unreal.
#
#   py C:\RAND\Scripts\fit_people.py [NAME ...]
import concurrent.futures
import glob
import json
import os
import struct
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fbx_read

ART = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "SourceArt")
SWAP = np.array([[1, 0, 0], [0, 0, 1], [0, 1, 0]], dtype=float)  # FBX and glTF are Y up, Unreal is Z up: swap the two
SIDES = (("L", "l"), ("R", "r"))
DIGITS = {"0": "thumb", "1": "index", "2": "middle", "3": "ring", "4": "pinky"}


def quat_matrix(q):
    x, y, z, w = np.array(q) / np.linalg.norm(q)
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def matrix_quat(m):
    k = np.array([[m[0, 0] - m[1, 1] - m[2, 2], 0, 0, 0], [m[0, 1] + m[1, 0], m[1, 1] - m[0, 0] - m[2, 2], 0, 0],
                  [m[0, 2] + m[2, 0], m[1, 2] + m[2, 1], m[2, 2] - m[0, 0] - m[1, 1], 0], [m[2, 1] - m[1, 2], m[0, 2] - m[2, 0], m[1, 0] - m[0, 1], np.trace(m)]]) / 3
    return np.linalg.eigh(k)[1][:, -1]


def unit(v):
    return v / np.linalg.norm(v)


def turn(a, b):
    """The smallest rotation that takes direction a to direction b."""
    a, b = unit(a), unit(b)
    v, c = np.cross(a, b), a @ b
    k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + k + k @ k / (1 + c)


def frame(a, b):
    x = unit(a)
    z = unit(np.cross(x, b))
    return np.stack([x, np.cross(z, x), z], 1)


class Body:
    """A skinned character out of an FBX, in Unreal's axes and centimetres."""

    def __init__(self, path):
        s = fbx_read.Scene(path)
        mesh = max((i for i in s.models if s.under(i, "Geometry") and "hipoly" in s.name[i]), key=lambda i: len(s.by_id[s.under(i, "Geometry")[0]].val("Vertices")))
        g = s.by_id[s.under(mesh, "Geometry")[0]]
        self.mats = [s.name[m] for m in s.under(mesh, "Material")]
        v = g.val("Vertices").reshape(-1, 3)
        self.weights = {}
        self.joint = {s.name[i][6:]: s.world(i)[:3, 3] @ SWAP for i, n in s.models.items() if n.props[2] == "LimbNode"}
        to_world = None
        skin = s.by_id[s.under(s.under(mesh, "Geometry")[0], "Deformer")[0]]
        for c in s.under(skin.props[0], "Deformer"):
            n = s.by_id[c]
            bone = s.name[s.under(c, "Model")[0]][6:]          # "Bip01 L Hand" or "Bip02 L Hand"
            link = n.val("TransformLink").reshape(4, 4).T
            self.joint[bone] = link[:3, 3] @ SWAP
            if n.get("Indexes") is not None:
                self.weights[bone] = (n.val("Indexes"), n.val("Weights"))
                to_world = link @ n.val("Transform").reshape(4, 4).T
        self.v = (v @ to_world[:3, :3].T + to_world[:3, 3]) @ SWAP
        # Corners to triangles.
        idx = g.val("PolygonVertexIndex")
        ends = np.nonzero(idx < 0)[0]
        starts = np.concatenate([[0], ends[:-1] + 1])
        corner, poly = [], []
        for p, (a, b) in enumerate(zip(starts, ends)):
            for k in range(a + 1, b):
                corner.append((a, k, k + 1))
                poly.append(p)
        self.corner, poly = np.array(corner), np.array(poly)
        self.point = np.where(idx < 0, ~idx, idx)
        n = g.get("LayerElementNormal")
        nr = n.val("Normals").reshape(-1, 3)
        if n.get("NormalsIndex") is not None:
            nr = nr[n.val("NormalsIndex")]
        if n.val("MappingInformationType") == "ByVertice":
            nr = nr[self.point]
        self.n = nr @ to_world[:3, :3].T @ SWAP
        u = g.get("LayerElementUV")
        uv = u.val("UV").reshape(-1, 2)
        self.uv = uv[u.val("UVIndex")] if u.get("UVIndex") is not None else uv
        m = g.get("LayerElementMaterial")
        ids = m.val("Materials")
        self.mat = np.full(len(poly), ids[0]) if m.val("MappingInformationType") == "AllSame" else ids[poly]


def manny():
    """name -> (parent, rotation, position) of the mannequin at rest, in component space."""
    out = {}
    for name, parent, p, q, _ in json.load(open(os.path.join(ART, "manny.json"))):
        r, t = quat_matrix(q), np.array(p)
        if parent in out:
            _, pr, pt = out[parent]
            r, t = pr @ r, pt + pr @ t
        out[name] = (parent, r, t)
    return out


# Raised badges to leave off: the part they are on, and their box in pixels of its 1K picture.
BADGES = {"Pilot_Female_02": ("hat", (50, 125, 163, 356))}


def fit(name):
    b, M = Body(glob.glob(os.path.join(ART, "Rocketbox", name, "*.fbx"))[0]), manny()
    if name in BADGES:
        part, (x0, y0, x1, y1) = BADGES[name]
        u = b.uv[b.corner] * (1024, -1024) + (0, 1024)
        gone = ((u > (x0, y0)) & (u < (x1, y1))).all((1, 2)) & (b.mat == next(i for i, m in enumerate(b.mats) if m.endswith(part)))
        b.corner, b.mat = b.corner[~gone], b.mat[~gone]
    J = b.joint
    at = lambda bone: M[bone][2]
    R, P = {}, {}
    for k in ("Pelvis", "Spine", "Spine1", "Spine2", "Neck", "Head"):
        R[k], P[k] = np.eye(3), J[k]

    def chain(bone, parent, rot):
        P[bone] = P[parent] + R[parent] @ (J[bone] - J[parent])
        R[bone] = rot

    for S, s in SIDES:
        chain(S + " Clavicle", "Neck", np.eye(3))
        for bone, parent, tip, a, z in ((S + " UpperArm", S + " Clavicle", S + " Forearm", "upperarm_" + s, "lowerarm_" + s),
                                        (S + " Forearm", S + " UpperArm", S + " Hand", "lowerarm_" + s, "hand_" + s),
                                        (S + " Thigh", "Pelvis", S + " Calf", "thigh_" + s, "calf_" + s), (S + " Calf", S + " Thigh", S + " Foot", "calf_" + s, "foot_" + s)):
            chain(bone, parent, turn(R[parent] @ (J[tip] - J[bone]), at(z) - at(a)) @ R[parent])
        f = lambda d: J[S + " Finger" + d]
        hand = frame(at("middle_01_" + s) - at("hand_" + s), at("pinky_01_" + s) - at("index_01_" + s)) @ frame(f("2") - J[S + " Hand"], f("4") - f("1")).T
        chain(S + " Hand", S + " Forearm", hand)
        for d, digit in DIGITS.items():
            up = S + " Hand"
            for k in range(3):
                bone, nxt = S + " Finger" + d + ("" if k == 0 else str(k)), S + " Finger" + d + str(k + 1)
                if bone not in J:
                    break
                if nxt in J and k < 2:
                    rot = turn(R[up] @ (J[nxt] - J[bone]), at("%s_0%d_%s" % (digit, k + 2, s)) - at("%s_0%d_%s" % (digit, k + 1, s))) @ R[up]
                else:
                    rot = R[up]
                chain(bone, up, rot)
                up = bone
        # Feet stay flat on the ground: turn them out like the mannequin's, no more.
        a, z = J[S + " Toe0"] - J[S + " Foot"], at("ball_" + s) - at("foot_" + s)
        rot = turn(np.array([a[0], a[1], 0]), np.array([z[0], z[1], 0]))
        chain(S + " Foot", S + " Calf", rot)
        chain(S + " Toe0", S + " Foot", rot)

    # Move the skin along. Anything without its own rule (the face) follows the head.
    count = len(b.v)
    W = {}
    for bone, (i, w) in b.weights.items():
        k = bone if bone in R else ("Head" if " " not in bone or bone.split()[0] not in ("L", "R") else None)
        if k is None:   # finger nubs, toe nubs
            k = next(p for p in (bone[:-3], bone[:-2], bone[:-1]) if p in R)
        W.setdefault(k, np.zeros(count))
        np.add.at(W[k], i, w)
    total = sum(W.values())
    loose = total == 0        # a few stray points no face uses
    assert not np.isin(np.nonzero(loose)[0], b.point).any(), "part of the surface hangs on no bone"
    W["Head"][loose] = total[loose] = 1
    V, turned = np.zeros((count, 3)), np.zeros((count, 3, 3))
    for k, w in W.items():
        w = w / total
        V += w[:, None] * ((b.v - J[k]) @ R[k].T + P[k])
        turned += w[:, None, None] * R[k]
        W[k] = w
    N = np.einsum("nij,nj->ni", turned[b.point], b.n)
    N /= np.linalg.norm(N, axis=1, keepdims=True)
    lift = -V[:, 2].min()
    V[:, 2] += lift
    P = {k: p + (0, 0, lift) for k, p in P.items()}

    # Where the mannequin's bones go in this body. Their rotations stay the mannequin's own.
    pos = {k: t for k, (_, _, t) in M.items()}
    spine = ["pelvis", "spine_01", "spine_02", "spine_03", "spine_04", "spine_05", "neck_01"]
    line = np.array([P[k] for k in ("Pelvis", "Spine", "Spine1", "Spine2", "Neck")])
    for k in spine:
        f = (at(k)[2] - at("pelvis")[2]) / (at("neck_01")[2] - at("pelvis")[2])
        z = line[0, 2] + f * (line[-1, 2] - line[0, 2])
        pos[k] = np.array([np.interp(z, line[:, 2], line[:, c]) for c in range(3)])
    pos["head"], pos["neck_02"] = P["Head"], (P["Neck"] + P["Head"]) / 2
    for S, s in SIDES:
        for bip, bone in (("Clavicle", "clavicle"), ("UpperArm", "upperarm"), ("Forearm", "lowerarm"), ("Hand", "hand"), ("Thigh", "thigh"), ("Calf", "calf"), ("Foot", "foot"), ("Toe0", "ball")):
            pos[bone + "_" + s] = P[S + " " + bip]
        for d, digit in DIGITS.items():
            for k in range(3):
                pos["%s_0%d_%s" % (digit, k + 1, s)] = P[S + " Finger" + d + ("" if k == 0 else str(k))]
            if d != "0":
                pos["%s_metacarpal_%s" % (digit, s)] = pos["hand_" + s] + 0.36 * (pos["%s_01_%s" % (digit, s)] - pos["hand_" + s])
        for limb, tip in (("upperarm", "lowerarm"), ("lowerarm", "hand"), ("thigh", "calf"), ("calf", "foot")):
            a, z = limb + "_" + s, tip + "_" + s
            for t in ("01", "02"):
                k = "%s_twist_%s_%s" % (limb, t, s)
                f = np.linalg.norm(at(k) - at(a)) / np.linalg.norm(at(z) - at(a))
                pos[k] = pos[a] + f * (pos[z] - pos[a])
        pos["ik_foot_" + s], pos["ik_hand_" + s] = pos["foot_" + s], pos["hand_" + s]
    pos["ik_hand_gun"] = pos["hand_r"]

    # Weights by mannequin bone.
    names = list(M)
    out = np.zeros((count, len(names)))

    def spread(w, along, bones, knots):
        """Share w between bones by where each point lies along them."""
        for k, bone in enumerate(bones):
            hat = np.interp(along, knots, np.eye(len(bones))[k])
            out[:, names.index(bone)] += w * hat

    mid = lambda ks: [(pos[a][2] + pos[z][2]) / 2 for a, z in zip(ks, ks[1:])]
    back = spine[1:-1]
    for k, w in W.items():
        side = k[0].lower() if k[:2] in ("L ", "R ") else ""
        part = k[2:] if side else k
        if part in ("Spine", "Spine1", "Spine2"):
            spread(w, V[:, 2], back, mid(back + ["neck_01"]))
        elif part == "Neck":
            spread(w, V[:, 2], ["neck_01", "neck_02"], mid(["neck_01", "neck_02", "head"]))
        elif part == "Forearm":   # so the wrist can turn without wringing the sleeve
            a, z = pos["lowerarm_" + side], pos["hand_" + side]
            spread(w, (V - a) @ (z - a) / ((z - a) @ (z - a)), ["lowerarm_" + side, "lowerarm_twist_02_" + side, "lowerarm_twist_01_" + side], [0.1, 0.45, 0.85])
        elif part.startswith("Finger"):
            out[:, names.index("%s_0%d_%s" % (DIGITS[part[6]], int(part[7:] or 0) + 1, side))] += w
        else:
            bone = {"Pelvis": "pelvis", "Head": "head", "Clavicle": "clavicle", "UpperArm": "upperarm", "Hand": "hand", "Thigh": "thigh", "Calf": "calf", "Foot": "foot", "Toe0": "ball"}[part]
            out[:, names.index(bone + ("_" + side if side else ""))] += w
    order = np.argsort(-out, 1)[:, :4]
    w4 = np.take_along_axis(out, order, 1)
    w4 /= w4.sum(1, keepdims=True)
    return b, V, N, M, pos, names, order, w4


def write_glb(path, b, V, N, M, pos, names, joints, weights):
    blob, views, accessors = bytearray(), [], []

    def put(a, kind, target=None, bounds=False):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": a.nbytes, **({"target": target} if target else {})})
        blob.extend(a.tobytes())
        acc = {"bufferView": len(views) - 1, "componentType": {"f4": 5126, "u4": 5125, "u2": 5123}[a.dtype.str[1:]], "count": len(a), "type": kind}
        if bounds:
            acc.update(min=a.min(0).tolist(), max=a.max(0).tolist())
        accessors.append(acc)
        return len(accessors) - 1

    prims, mats = [], []
    for m, label in enumerate(b.mats):
        tri = b.corner[b.mat == m]
        if not len(tri):
            continue
        c = tri[:, ::-1].reshape(-1) if FLIP else tri.reshape(-1)
        key = np.concatenate([b.point[c][:, None], np.round(N[c], 4), np.round(b.uv[c], 6)], 1)
        _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        k = c[first]
        uv = b.uv[k].copy()
        uv[:, 1] = 1 - uv[:, 1]
        prims.append({"material": len(mats), "indices": put(inv.reshape(-1).astype("u4"), "SCALAR", 34963), "attributes": {
            "POSITION": put((V[b.point[k]] @ SWAP / 100).astype("f4"), "VEC3", 34962, True), "NORMAL": put((N[k] @ SWAP).astype("f4"), "VEC3", 34962),
            "TEXCOORD_0": put(uv.astype("f4"), "VEC2", 34962), "JOINTS_0": put(joints[b.point[k]].astype("u2"), "VEC4", 34962), "WEIGHTS_0": put(weights[b.point[k]].astype("f4"), "VEC4", 34962)}})
        mats.append({"name": label.split("_", 1)[1]})
    nodes, inverse = [], []
    for name in names:
        parent, rot, _ = M[name]
        t = pos[name]
        g = np.eye(4)
        g[:3, :3], g[:3, 3] = SWAP @ rot @ SWAP, SWAP @ t / 100
        inverse.append(np.linalg.inv(g).T)
        if parent in M:
            pr = M[parent][1]
            rot, t = pr.T @ rot, pr.T @ (t - pos[parent])
        q = matrix_quat(SWAP @ rot @ SWAP)
        nodes.append({"name": name, "translation": (SWAP @ t / 100).tolist(), "rotation": q.tolist()})
    for i, name in enumerate(names):
        kids = [j for j, k in enumerate(names) if M[k][0] == name]
        if kids:
            nodes[i]["children"] = kids
    label = os.path.splitext(os.path.basename(path))[0]
    nodes.append({"name": label, "mesh": 0, "skin": 0})
    doc = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0, len(nodes) - 1]}], "nodes": nodes, "meshes": [{"name": label, "primitives": prims}], "materials": mats,
           "skins": [{"joints": list(range(len(names))), "skeleton": 0, "inverseBindMatrices": put(np.array(inverse).astype("f4"), "MAT4")}]}
    doc.update(accessors=accessors, bufferViews=views, buffers=[{"byteLength": len(blob)}])
    head = json.dumps(doc).encode()
    head += b" " * (-len(head) % 4)
    blob.extend(b"\0" * (-len(blob) % 4))
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(head) + len(blob)) + struct.pack("<I4s", len(head), b"JSON") + head + struct.pack("<I4s", len(blob), b"BIN\0") + blob)


FLIP = False


# Second looks: the same body with other skin or other clothes, so a few bodies fill a street.
# skin: the tone to aim for (sRGB). cloth: a list of (box in 0..1, tint, how much), painted over whatever is not skin.
DEEP, BROWN = (94, 59, 39), (138, 90, 61)
ALL, VIVID = (0, 0, 1, 1), -1    # VIVID: only what is strongly coloured
LOOKS = {
    "Female_Adult_11": {"b": {"skin": DEEP}},
    "Female_Party_02": {"b": {"skin": BROWN}},
    "Business_Female_01": {"b": {"skin": DEEP}},
    "Business_Male_05": {"b": {"skin": DEEP, "cloth": [(ALL, (170, 184, 205), VIVID)], "vivid": (0.32, 0.45), "bright": 2.4}},
    "Construction_Male_03": {"b": {"dark": 40, "cloth": [(ALL, (205, 92, 30), VIVID)], "bright": 2.2}},
    "Police_Male_01": {"b": {"skin": DEEP, "cloth": [(ALL, (62, 84, 128), 0.9)], "bright": 0.6, "cap": (30, 40, 66)}, "": {"cloth": [(ALL, (62, 84, 128), 0.9)], "bright": 0.6, "cap": (30, 40, 66)}},
    "Pilot_Female_02": {"b": {"skin": DEEP, "cloth": [(ALL, (62, 84, 128), 1)], "bright": 0.16, "white": (2, 3), "hat": 0.035}},
    "Male_Adult_18": {"b": {"dark": 40, "cloth": [((0, 0, 0.3, 0.42), (150, 128, 92), 1), (ALL, (64, 88, 128), 0.85)], "white": (0.5, 0.8), "bright": 0.6}},
    "Male_Adult_17": {"b": {"skin": DEEP, "cloth": [((0, 0.4, 1, 1), (120, 40, 34), VIVID), ((0.32, 0, 0.68, 0.4), (120, 40, 34), VIVID)], "bright": 1.6}},
    "Male_Adult_12": {"b": {"dark": 40, "cloth": [(ALL, (96, 88, 70), 0.85)]}},
    "Male_Adult_04": {"b": {"skin": DEEP, "cloth": [(ALL, (92, 64, 50), 0.6)]}},
}


# Real brands and badges to paint over: box in pixels of the 1K picture, and the cloth colour under them.
# None: stretch the cloth from either side over the whole box.
MARKS = {("Male_Adult_17", "body"): [((533, 508, 576, 531), (21, 21, 19))],
         ("Police_Male_01", "body"): [((112, 508, 186, 562), None), ((834, 498, 912, 578), None)],
         ("Pilot_Female_02", "hat"): [((318, 235, 560, 395), (19, 19, 17))],
         ("Pilot_Female_02", "body"): [((300, 717, 366, 836), (19, 19, 17)), ((660, 717, 724, 836), (19, 19, 17))]}


def unbrand(im, name, part):
    """Fill whatever is not cloth inside each box: a white logo beside coloured cloth, or a coloured crest beside white."""
    marks = MARKS.get((name, part), [])
    px = np.array(im)
    for (x0, y0, x1, y1), cloth in marks:
        if cloth is None:
            f = np.linspace(0, 1, x1 - x0)[None, :, None]
            a, z = px[y0:y1, x0 - 6:x0, :3].mean(1, keepdims=True), px[y0:y1, x1:x1 + 6, :3].mean(1, keepdims=True)
            px[y0:y1, x0:x1, :3] = a + (z - a) * f
            continue
        a = px[y0:y1, x0:x1, :3].astype(int)
        mark = (np.abs(a - cloth).max(2) > 14) & ((a.min(2) < 190) if name == "Pilot_Female_02" else (a.max(2) - a.min(2) < 60))
        mark = np.asarray(Image.fromarray(mark.astype("u1") * 255).filter(ImageFilter.MaxFilter(3))) > 0
        px[y0:y1, x0:x1, :3][mark] = cloth
    return Image.fromarray(px)


def ramp(x, a, z):
    return np.clip((x - a) / (z - a), 0, 1)


def soft(m, blur=2.5):
    return np.asarray(Image.fromarray((m * 255).astype("u1")).filter(ImageFilter.MedianFilter(7)).filter(ImageFilter.GaussianBlur(blur)), dtype=float) / 255


def skin_mask(rgb, dark):
    """How much of each pixel of a body picture is skin, 0..1, by colour. dark: the lowest brightness that counts."""
    top, low = rgb.max(2), rgb.min(2)
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    sat, hue = (top - low) / np.maximum(top, 1), 60 * (g - b) / np.maximum(top - low, 1)
    return soft(ramp(top, dark, dark + 30) * ramp(hue, 4, 10) * ramp(-hue, -44, -36) * ramp(sat, 0.16, 0.26) * (r >= g) * (g >= b))


def relook(im, part, look):
    px = np.asarray(im.convert("RGB"), dtype=float)
    h, w = px.shape[:2]
    y, x = np.mgrid[0:h, 0:w] / h
    linear = (px / 255) ** 2.2
    weigh = np.array((0.21, 0.72, 0.07))
    grey = (linear @ weigh)[..., None]
    skin = skin_mask(px, look.get("dark", 100))[..., None]
    if look.get("cloth") and part not in ("head", "opacity"):
        gold = ramp(px[..., 0] - px[..., 2], 60, 100)[..., None]     # braid and buttons keep their colour
        bright = look.get(part, look.get("bright", 1))
        for (x0, y0, x1, y1), tint, much in look["cloth"]:
            box = ((x >= x0) & (x < x1) & (y >= y0) & (y < y1))[..., None]
            if much == VIVID:
                box = box * ramp((px.max(2) - px.min(2)) / np.maximum(px.max(2), 1), *look.get("vivid", (0.4, 0.65)))[..., None]
            else:
                box = box * much * (1 - 0.8 * ramp(grey, *look.get("white", (0.2, 0.45))))
            t = (np.array(tint) / 255) ** 2.2
            linear += (grey * t / (t @ weigh) * bright - linear) * box * (1 - skin) * (1 - gold)
    if look.get("skin"):
        want = (np.array(look["skin"]) / 255) ** 2.2
        now = np.median(linear[skin[..., 0] > 0.9], axis=0) if (skin > 0.9).sum() > 500 else np.array((0.6, 0.33, 0.2))
        # Tone it as a whole face, so brows, lips and stubble stay darker than the skin around them.
        toned = 0.65 * want * (grey / (now @ weigh)) ** 1.15 + 0.35 * linear * want / now
        if part == "head":
            # The eyes and mouth sit in the bottom left corner: spare whatever there is not joined to the face.
            sure = (skin_mask(px, 45) > 0.5) & (px.min(2) > 0.2 * px.max(2))
            face = Image.fromarray(sure.astype("u1") * 255).copy()
            for spot in ((0.5, 0.25), (0.4, 0.38), (0.5, 0.52), (0.5, 0.6), (0.2, 0.52)):
                at = int(spot[0] * w), int(spot[1] * h)
                if face.getpixel(at) == 255:
                    ImageDraw.floodfill(face, at, 128)
            face = np.asarray(face.filter(ImageFilter.MaxFilter(5))) == 128
            corner = ((x < 0.12) & (y > 0.6)) | ((x < 0.37) & (y > 0.72)) | ((x < 0.3) & (y > 0.6))
            keep = soft(corner & ~face, 1.5)
            cap = soft(ramp(px[..., 2] - px[..., 0], 0, 10) * ((y < 0.9) | (x > 0.33)), 1.5)[..., None] if look.get("cap") else 0
            # The collar at the top of the picture: a red tie is not skin.
            tie = soft((y < 0.11) * (px.max(2) > 120) * ((px.max(2) - px.min(2)) > 0.6 * px.max(2)), 1.5)[..., None]
            linear += (toned - linear) * (1 - keep[..., None]) * (1 - cap) * (1 - tie)
        elif part == "opacity":
            linear *= 0.5
        else:
            linear += (toned - linear) * skin
    if look.get("cap") and part == "head":
        cap = soft(ramp(px[..., 2] - px[..., 0], 0, 10) * ((y < 0.9) | (x > 0.33)), 1.5)[..., None]
        linear += (grey * 4 * (np.array(look["cap"]) / 255) ** 2.2 - linear) * cap
    out = Image.fromarray((np.clip(linear, 0, 1) ** (1 / 2.2) * 255).astype("u1"))
    if im.mode == "RGBA":
        out.putalpha(im.getchannel("A"))
    return out


def box_blur(z, k):
    for axis in (0, 1):
        c = np.cumsum(np.pad(z, [(k + 1, k) if d == axis else (0, 0) for d in range(3)]), axis)
        n = z.shape[axis]
        z = (np.take(c, range(2 * k + 1, 2 * k + 1 + n), axis) - np.take(c, range(n), axis)) / (2 * k + 1)
    return z


def fill_gaps(im):
    """Give the see-through part of a hair picture the colour of the hair next to it, or its edges blur to black."""
    px = np.asarray(im, dtype=float)
    a = px[..., 3:] / 255
    rgb = px[..., :3] * a
    out, sure = rgb.copy(), a.copy()
    for k in (3, 9, 27, 81):
        near, much = box_blur(rgb, k), box_blur(a, k)
        out += (1 - sure) * near / np.maximum(much, 1e-3) * (much > 1e-3)
        sure = np.maximum(sure, much > 1e-3)
    return Image.fromarray(np.concatenate([np.clip(out, 0, 255), px[..., 3:]], 2).astype("u1"))


def textures(name):
    for tga in glob.glob(os.path.join(ART, "Rocketbox", name, "*.tga")):
        part, kind = os.path.splitext(os.path.basename(tga))[0].split("_")[1:]
        im = Image.open(tga).resize((1024, 1024), Image.LANCZOS)
        out = lambda k: os.path.join(ART, "People", "T_%s_%s_%s.png" % (name, part, k))
        if kind != "normal":
            im = unbrand(im, name, part)
        if part == "opacity":
            im = fill_gaps(im)
        if kind == "normal":
            im.save(out("N"))
            continue
        for k, look in {"": None, **LOOKS.get(name, {})}.items():
            (relook(im, part, look) if look else im).save(out("D" + k))


def make(name):
    os.makedirs(os.path.join(ART, "People"), exist_ok=True)
    got = fit(name)
    write_glb(os.path.join(ART, "People", name + ".glb"), *got)
    textures(name)
    b, V = got[0], got[1]
    return "%-22s %5d triangles, %.0f cm tall, %s" % (name, len(b.corner), V[:, 2].max(), b.mats)


if __name__ == "__main__":
    todo = sys.argv[1:] or sorted(os.listdir(os.path.join(ART, "Rocketbox")))
    with concurrent.futures.ProcessPoolExecutor(3) as pool:
        for line in pool.map(make, todo):
            print(line)
