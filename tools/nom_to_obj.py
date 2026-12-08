#!/usr/bin/env python3
"""Convert a Nomad Sculpt .nom project to an OBJ plus a geometry summary.

Usage: nom_to_obj.py INPUT.nom OUTPUT.obj [OUTPUT.geometry.json]
Needs: numpy, scipy, lz4  (pip install numpy scipy lz4)

Layout used (read from the file, format version 7): a 48-byte header holds
the JSON offset (u64 at 24) and the binary-data base (u64 at 40). The JSON
lists scene nodes, each with a mesh and a column-major 4x4 matrix. Arrays are
stored as {offset,count,type,lz4}; lz4 blocks carry an 8-byte prefix.
Output is re-centered on the stator and rotated so the stator axis is +X.
"""
import json, struct, sys
import numpy as np
import lz4.block
from scipy.signal import find_peaks

SZ = {"f32vec3": 12, "i32vec4": 16}


def load(path):
    d = open(path, "rb").read()
    if d[:12] != b"Nomad Sculpt":
        sys.exit("not a Nomad Sculpt file")
    jo, base = struct.unpack("<Q", d[24:32])[0], struct.unpack("<Q", d[40:48])[0]
    obj, _ = json.JSONDecoder().raw_decode(d[jo:].decode("latin1"))

    def arr(a, dt):
        n = a["count"] * SZ[a["type"]]
        raw = d[base + a["offset"]: base + a["offset"] + a["length"]]
        if a.get("lz4"):
            raw = lz4.block.decompress(raw[8:], uncompressed_size=n)
        return np.frombuffer(raw, dtype=dt).copy()

    out = []
    for n in obj["scene"]:
        if "mesh" not in n or not n.get("visible", True):
            continue
        m = obj["meshes"][n["mesh"]]
        v = arr(m["vertices"], "<f4").reshape(-1, 3).astype(np.float64)
        f = arr(m["faces"], "<i4").reshape(-1, 4)
        M = np.array(n["matrix"], dtype=np.float64).reshape(4, 4)
        out.append((n["name"], (np.c_[v, np.ones(len(v))] @ M)[:, :3], f))
    return out


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    objs = load(sys.argv[1])
    stator = max(objs, key=lambda o: len(o[1]))          # largest mesh is the corrugated stator
    others = [o for o in objs if o is not stator]
    S = stator[1]
    c = S.mean(0)
    ax = np.linalg.svd(S - c, full_matrices=False)[2][0]  # long axis
    if ax[0] < 0:
        ax = -ax
    ref = np.array([0.0, 1.0, 0.0])
    e1 = ref - ax * (ref @ ax); e1 /= np.linalg.norm(e1)
    e2 = np.cross(ax, e1)
    R = np.array([ax, e1, e2])                            # world -> (axial, y, z)
    loc = lambda P: (P - c) @ R.T

    # ridges: crests of the outer radius along the axis
    Ls = loc(S); t = Ls[:, 0]; r = np.hypot(Ls[:, 1], Ls[:, 2])
    b = np.linspace(t.min(), t.max(), 70)
    env = np.array([r[(t >= b[i]) & (t < b[i + 1])].max() if ((t >= b[i]) & (t < b[i + 1])).any() else 0
                    for i in range(69)])
    pk, _ = find_peaks(env, prominence=0.3)
    mid = (b[:-1] + b[1:]) / 2

    # pistons: group tube centres by end and by angle (45 degree stations)
    ends = {"-x": [], "+x": []}
    for name, P, f in others:
        L = loc(P); m = L.mean(0)
        ends["+x" if m[0] > 0 else "-x"].append((name, m[0], np.degrees(np.arctan2(m[2], m[1])) % 360))
    stations = {}
    for k, lst in ends.items():
        ang = np.array(sorted(a for _, _, a in lst))
        gaps = np.diff(np.r_[ang, ang[0] + 360]); cut = np.argsort(gaps)[::-1][:8]
        edges = np.sort(ang[(cut + 1) % len(ang)])
        grp = [np.mean([a for a in ang if ((a - e0) % 360) < ((e1_ - e0) % 360 or 360)]) for e0, e1_ in
               zip(edges, np.r_[edges[1:], edges[0]])]
        stations[k] = {"tubes": len(lst), "axial_mean": float(np.mean([x for _, x, _ in lst])),
                       "angles_deg": sorted(round(float(g), 1) for g in grp)}

    # object names the live viewer reads: stator, piston_<m|p>_<station>_<tube>
    rename = {stator[0]: "stator"}
    for k, lst in ends.items():
        angs = stations[k]["angles_deg"]; count = {}
        for name, _, a in sorted(lst, key=lambda t: t[2]):
            st = min(range(len(angs)), key=lambda i: min((a - angs[i]) % 360, (angs[i] - a) % 360))
            count[st] = count.get(st, 0) + 1
            rename[name] = "piston_%s_%d_%d" % ("m" if k == "-x" else "p", st, count[st] - 1)

    geo = {"units": "nomad scene units (physical scale unknown)",
           "stator": {"length": float(t.max() - t.min()), "ridges": int(len(pk)),
                      "ridge_axial_positions": [round(float(mid[i]), 3) for i in pk],
                      "crest_radius": float(env[pk].mean()),
                      "trough_radius": float(np.percentile(env[env > 0], 5))},
           "piston_ends": stations}
    json.dump(geo, open(sys.argv[3] if len(sys.argv) > 3 else sys.argv[2] + ".geometry.json", "w"), indent=2)

    with open(sys.argv[2], "w") as fo:
        base = 1
        for name, P, f in [stator] + others:
            fo.write("o %s\n" % rename.get(name, name.replace(" ", "_")))
            for p in loc(P):
                fo.write("v %.5f %.5f %.5f\n" % tuple(p))
            for q in f:
                idx = [base + i for i in q if i >= 0]
                fo.write("f %s\n" % " ".join(map(str, idx)))
            base += len(P)
    print(json.dumps(geo, indent=2))
    print("wrote", sys.argv[2], len(objs), "objects")


main()
