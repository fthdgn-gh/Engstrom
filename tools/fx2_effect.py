"""Reader for compiled Direct3D 9 effects (fx_2_0 / .fxo) as used by Juiced.

  python -I tools/fx2_effect.py <file.fxo> [...]
  python -I tools/fx2_effect.py --archive GAME/effects.dat --names FileNames.list [--match name] [--check]

Prints parameters (type, name, semantic, annotations, default value),
techniques, passes and their states, resolving state values that refer to
parameters or embedded shaders. --check only validates that every effect
parses to the last byte. Format notes: docs/formats/effects.md. The layout
follows Wine's D3DX implementation (dlls/d3dx9_36/effect.c).
"""
import argparse
import os
import struct
import sys

# D3DXPARAMETER_CLASS / D3DXPARAMETER_TYPE
CLASSES = {0: "scalar", 1: "vector", 2: "matrix_rows", 3: "matrix_columns", 4: "object", 5: "struct"}
TYPES = {0: "void", 1: "bool", 2: "int", 3: "float", 4: "string", 5: "texture", 6: "texture1d", 7: "texture2d",
         8: "texture3d", 9: "texturecube", 10: "sampler", 11: "sampler1d", 12: "sampler2d", 13: "sampler3d",
         14: "samplercube", 15: "pixelshader", 16: "vertexshader", 17: "pixelfragment", 18: "vertexfragment",
         19: "unsupported"}
SAMPLER_TYPES = {TYPES[t] for t in (10, 11, 12, 13, 14)}  # the parser stores type names

# D3DX effect state table (operation index -> name), as in Wine's state_table.
RENDER_STATES = [
    "ZENABLE", "FILLMODE", "SHADEMODE", "ZWRITEENABLE", "ALPHATESTENABLE", "LASTPIXEL", "SRCBLEND", "DESTBLEND",
    "CULLMODE", "ZFUNC", "ALPHAREF", "ALPHAFUNC", "DITHERENABLE", "ALPHABLENDENABLE", "FOGENABLE",
    "SPECULARENABLE", "FOGCOLOR", "FOGTABLEMODE", "FOGSTART", "FOGEND", "FOGDENSITY", "RANGEFOGENABLE",
    "STENCILENABLE", "STENCILFAIL", "STENCILZFAIL", "STENCILPASS", "STENCILFUNC", "STENCILREF", "STENCILMASK",
    "STENCILWRITEMASK", "TEXTUREFACTOR"] + [f"WRAP{i}" for i in range(16)] + [
    "CLIPPING", "LIGHTING", "AMBIENT", "FOGVERTEXMODE", "COLORVERTEX", "LOCALVIEWER", "NORMALIZENORMALS",
    "DIFFUSEMATERIALSOURCE", "SPECULARMATERIALSOURCE", "AMBIENTMATERIALSOURCE", "EMISSIVEMATERIALSOURCE",
    "VERTEXBLEND", "CLIPPLANEENABLE", "POINTSIZE", "POINTSIZE_MIN", "POINTSIZE_MAX", "POINTSPRITEENABLE",
    "POINTSCALEENABLE", "POINTSCALE_A", "POINTSCALE_B", "POINTSCALE_C", "MULTISAMPLEANTIALIAS",
    "MULTISAMPLEMASK", "PATCHEDGESTYLE", "DEBUGMONITORTOKEN", "INDEXEDVERTEXBLENDENABLE", "COLORWRITEENABLE",
    "TWEENFACTOR", "BLENDOP", "POSITIONDEGREE", "NORMALDEGREE", "SCISSORTESTENABLE", "SLOPESCALEDEPTHBIAS",
    "ANTIALIASEDLINEENABLE", "MINTESSELLATIONLEVEL", "MAXTESSELLATIONLEVEL", "ADAPTIVETESS_X",
    "ADAPTIVETESS_Y", "ADAPTIVETESS_Z", "ADAPTIVETESS_W", "ENABLEADAPTIVETESSELLATION", "TWOSIDEDSTENCILMODE",
    "CCW_STENCILFAIL", "CCW_STENCILZFAIL", "CCW_STENCILPASS", "CCW_STENCILFUNC", "COLORWRITEENABLE1",
    "COLORWRITEENABLE2", "COLORWRITEENABLE3", "BLENDFACTOR", "SRGBWRITEENABLE", "DEPTHBIAS",
    "SEPARATEALPHABLENDENABLE", "SRCBLENDALPHA", "DESTBLENDALPHA", "BLENDOPALPHA"]
STAGE_STATES = ["COLOROP", "COLORARG0", "COLORARG1", "COLORARG2", "ALPHAOP", "ALPHAARG0", "ALPHAARG1",
                "ALPHAARG2", "RESULTARG", "BUMPENVMAT00", "BUMPENVMAT01", "BUMPENVMAT10", "BUMPENVMAT11",
                "TEXCOORDINDEX", "BUMPENVLSCALE", "BUMPENVLOFFSET", "TEXTURETRANSFORMFLAGS", "CONSTANT"]
OTHER_STATES = (["NPATCHMODE", "FVF", "PROJECTIONTRANSFORM", "VIEWTRANSFORM", "WORLDTRANSFORM",
                 "TEXTURETRANSFORM", "MATERIALDIFFUSE", "MATERIALAMBIENT", "MATERIALSPECULAR", "MATERIALEMISSIVE",
                 "MATERIALPOWER", "LIGHTTYPE", "LIGHTDIFFUSE", "LIGHTSPECULAR", "LIGHTAMBIENT", "LIGHTPOSITION",
                 "LIGHTDIRECTION", "LIGHTRANGE", "LIGHTFALLOFF", "LIGHTATTENUATION0", "LIGHTATTENUATION1",
                 "LIGHTATTENUATION2", "LIGHTTHETA", "LIGHTPHI", "LIGHTENABLE", "VERTEXSHADER", "PIXELSHADER",
                 "VERTEXSHADERCONSTANTF", "VERTEXSHADERCONSTANTB", "VERTEXSHADERCONSTANTI",
                 "VERTEXSHADERCONSTANT", "VERTEXSHADERCONSTANT1", "VERTEXSHADERCONSTANT2",
                 "VERTEXSHADERCONSTANT3", "VERTEXSHADERCONSTANT4", "PIXELSHADERCONSTANTF",
                 "PIXELSHADERCONSTANTB", "PIXELSHADERCONSTANTI", "PIXELSHADERCONSTANT", "PIXELSHADERCONSTANT1",
                 "PIXELSHADERCONSTANT2", "PIXELSHADERCONSTANT3", "PIXELSHADERCONSTANT4", "TEXTURE"])
SAMPLER_STATES = ["ADDRESSU", "ADDRESSV", "ADDRESSW", "BORDERCOLOR", "MAGFILTER", "MINFILTER", "MIPFILTER",
                  "MIPMAPLODBIAS", "MAXMIPLEVEL", "MAXANISOTROPY", "SRGBTEXTURE", "ELEMENTINDEX", "DMAPOFFSET"]
STATE_NAMES = RENDER_STATES + STAGE_STATES + OTHER_STATES + SAMPLER_STATES + ["SAMPLER"]

RESOURCE_USAGE = {0: "data", 1: "parameter", 2: "expression", 3: "shader-expression"}


class Reader:
    def __init__(self, data, base):
        self.data, self.base = data, base

    def u32(self, off):
        return struct.unpack_from("<I", self.data, self.base + off)[0]

    def string(self, off):
        """Length-prefixed string at a structure offset (0 = none)."""
        if off == 0:
            return ""
        n = self.u32(off)
        return self.data[self.base + off + 4:self.base + off + 4 + n].split(b"\0", 1)[0].decode("latin-1")


class Effect:
    def __init__(self, data):
        if len(data) < 8 or struct.unpack_from("<I", data, 0)[0] != 0xFEFF0901:
            raise ValueError("not an fx_2_0 effect")
        (struct_offset,) = struct.unpack_from("<I", data, 4)
        self.r = Reader(data, 8)
        self.data = data
        self.objects = {}        # object id -> description, filled from resources/strings
        pos = 8 + struct_offset  # absolute position of the structure part

        def u32():
            nonlocal pos
            v = struct.unpack_from("<I", data, pos)[0]
            pos += 4
            return v

        self.parameter_count = u32()
        self.technique_count = u32()
        self.unknown = u32()
        self.object_count = u32()

        self.parameters = []
        for _ in range(self.parameter_count):
            type_off, value_off, flags, ann_count = u32(), u32(), u32(), u32()
            param = self._typedef(type_off)
            param["flags"] = flags
            param["value"] = self._value(param, value_off)
            param["annotations"] = []
            for _ in range(ann_count):
                t, v = u32(), u32()
                ann = self._typedef(t)
                ann["value"] = self._value(ann, v)
                param["annotations"].append(ann)
            self.parameters.append(param)

        self.techniques = []
        for _ in range(self.technique_count):
            tech = {"name": self.r.string(u32()), "annotations": [], "passes": []}
            ann_count, pass_count = u32(), u32()
            for _ in range(ann_count):
                t, v = u32(), u32()
                ann = self._typedef(t)
                ann["value"] = self._value(ann, v)
                tech["annotations"].append(ann)
            for _ in range(pass_count):
                p = {"name": self.r.string(u32()), "annotations": [], "states": []}
                pann, state_count = u32(), u32()
                for _ in range(pann):
                    t, v = u32(), u32()
                    ann = self._typedef(t)
                    ann["value"] = self._value(ann, v)
                    p["annotations"].append(ann)
                for _ in range(state_count):
                    op, index, t, v = u32(), u32(), u32(), u32()
                    st = self._typedef(t)
                    st["value"] = self._value(st, v)
                    st["operation"] = STATE_NAMES[op] if op < len(STATE_NAMES) else f"op{op}"
                    st["index"] = index
                    p["states"].append(st)
                tech["passes"].append(p)
            self.techniques.append(tech)

        string_count, resource_count = u32(), u32()
        self.strings = {}
        for _ in range(string_count):
            obj_id, size = u32(), u32()
            self.strings[obj_id] = data[pos:pos + size].split(b"\0", 1)[0].decode("latin-1")
            pos += (size + 3) & ~3
        self.resources = []
        for _ in range(resource_count):
            tech, index, element, state, usage, size = u32(), u32(), u32(), u32(), u32(), u32()
            blob = data[pos:pos + size]
            pos += (size + 3) & ~3
            self.resources.append({"technique": tech, "pass": index, "element": element, "state": state,
                                   "usage": RESOURCE_USAGE.get(usage, usage), "data": blob})
        self.trailing = len(data) - pos

    def _typedef(self, off):
        """Type description at a structure offset (recursive for structs)."""
        r = self.r
        t = {"type": TYPES.get(r.u32(off), r.u32(off)), "class": CLASSES.get(r.u32(off + 4), r.u32(off + 4)),
             "name": r.string(r.u32(off + 8)), "semantic": r.string(r.u32(off + 12)), "elements": r.u32(off + 16)}
        cls = r.u32(off + 4)
        if cls in (0, 1, 2, 3):
            t["columns"], t["rows"] = r.u32(off + 20), r.u32(off + 24)
        elif cls == 5:
            n = r.u32(off + 20)
            t["members"], o = [], off + 24
            for _ in range(n):
                m = self._typedef(o)
                t["members"].append(m)
                o = m.pop("_end")
            t["_end"] = o
            return t
        t["_end"] = off + 20 + (8 if cls in (0, 1, 2, 3) else 0)
        return t

    def _size(self, t):
        if t["class"] == "struct":
            return sum(self._size(m) for m in t["members"]) * max(1, t["elements"])
        if t["class"] == "object":
            return 4 * max(1, t["elements"])
        return 4 * t["columns"] * t["rows"] * max(1, t["elements"])

    def _value(self, t, off):
        t.pop("_end", None)
        r = self.r
        if t["class"] == "object":
            if t["type"] in SAMPLER_TYPES:
                # Sampler: state count, then (op, index, typedef, value) per state.
                n = r.u32(off)
                states = []
                for i in range(n):
                    op, index, tt, vv = (r.u32(off + 4 + 16 * i + 4 * k) for k in range(4))
                    st = self._typedef(tt)
                    st["value"] = self._value(st, vv)
                    st["operation"] = STATE_NAMES[op] if op < len(STATE_NAMES) else f"op{op}"
                    states.append(st)
                return {"sampler_states": states}
            return {"object_ids": [r.u32(off + 4 * i) for i in range(max(1, t["elements"]))]}
        raw = self.data[r.base + off:r.base + off + self._size(t)]
        if t["type"] == "float":
            return list(struct.unpack(f"<{len(raw) // 4}f", raw))
        return list(struct.unpack(f"<{len(raw) // 4}I", raw))


def describe(name, fx):
    print(f"=== {name}: {len(fx.parameters)} parameters, {len(fx.techniques)} techniques, "
          f"{fx.object_count} objects, {len(fx.resources)} resources, {fx.trailing} bytes left")

    def fmt_value(t):
        v = t.get("value")
        if isinstance(v, dict) and "object_ids" in v:
            return "objects " + ", ".join(f"{i}" + (f" '{fx.strings[i]}'" if i in fx.strings else "")
                                          for i in v["object_ids"])
        if isinstance(v, dict) and "sampler_states" in v:
            return "{" + "; ".join(f"{s['operation']}={fmt_value(s)}" for s in v["sampler_states"]) + "}"
        if isinstance(v, list):
            return "[" + ", ".join(f"{x:g}" if isinstance(x, float) else str(x) for x in v[:16]) + \
                   (" ..." if len(v) > 16 else "") + "]"
        return str(v)

    for p in fx.parameters:
        shape = f"{p['type']} {p['class']}" + (f"[{p['elements']}]" if p["elements"] else "")
        sem = f" : {p['semantic']}" if p["semantic"] else ""
        anns = "; ".join(f"{a['name']}={fmt_value(a)}" for a in p["annotations"])
        print(f"  param {p['name']}{sem}  ({shape}) = {fmt_value(p)}" + (f"  <{anns}>" if anns else ""))
    for ti, t in enumerate(fx.techniques):
        anns = "; ".join(f"{a['name']}={fmt_value(a)}" for a in t["annotations"])
        print(f"  technique {ti} {t['name']}" + (f"  <{anns}>" if anns else ""))
        for pi, p in enumerate(t["passes"]):
            print(f"    pass {pi} {p['name']}")
            for si, s in enumerate(p["states"]):
                res = [r for r in fx.resources if r["technique"] == ti and r["pass"] == pi and r["state"] == si]
                extra = ""
                for r in res:
                    if r["usage"] == "parameter":
                        extra += f" <- parameter '{r['data'].split(bytes(1))[0].decode('latin-1')}'"
                    elif r["data"][:4] and struct.unpack_from("<I", r["data"], 0)[0] >> 16 in (0xFFFE, 0xFFFF):
                        tok = struct.unpack_from("<I", r["data"], 0)[0]
                        extra += f" <- {'vs' if tok >> 16 == 0xFFFE else 'ps'}_{(tok >> 8) & 0xFF}_{tok & 0xFF} " \
                                 f"({len(r['data'])} bytes)"
                    else:
                        extra += f" <- {r['usage']} ({len(r['data'])} bytes)"
                idx = f"[{s['index']}]" if s["index"] else ""
                print(f"      {s['operation']}{idx} = {fmt_value(s)}{extra}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("files", nargs="*")
    ap.add_argument("--archive")
    ap.add_argument("--names")
    ap.add_argument("--match", default="")
    ap.add_argument("--check", action="store_true", help="only report effects that do not parse cleanly")
    a = ap.parse_args()
    items = []
    for f in a.files:
        with open(f, "rb") as fh:
            items.append((os.path.basename(f), fh.read()))
    if a.archive:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        from dat import DatArchive, name_hash
        arc = DatArchive(a.archive)
        by_hash = {e[0]: e for e in arc.entries}
        with open(a.names, encoding="latin-1") as fh:
            for line in fh:
                n = line.strip()
                if n.lower().endswith(".fxo") and a.match.lower() in n.lower() and name_hash(n) in by_hash:
                    items.append((n, arc.read(by_hash[name_hash(n)])))
    bad = 0
    for name, data in items:
        try:
            fx = Effect(data)
        except Exception as e:  # report and continue
            print(f"{name}: FAILED {e}")
            bad += 1
            continue
        if a.check:
            if fx.trailing != 0:
                print(f"{name}: {fx.trailing} bytes left over")
                bad += 1
        else:
            describe(name, fx)
    if a.check:
        print(f"{len(items)} effects, {bad} problem(s)")


if __name__ == "__main__":
    sys.exit(main())
