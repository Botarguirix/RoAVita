"""Genera las tablas del Direct3D 11 / DXGI "nulo" de la Vita (tools/vita_run/com.c) a partir de las
cabeceras de MinGW (MSYS2): interfaces, IID, metodos con su numero de argumentos (stdcall: cuantos
bytes limpia de la pila), argumentos de salida que son objetos y descripciones de entrada.
Los tamanos de las estructuras de descripcion en 32 bits se miden compilando un programa con el gcc
i686 de MSYS2 (son los que ve el juego).
Uso (Windows, con MSYS2 instalado): python tools/vita_run/gen_com.py work/vita_com
Sale work/vita_com/com_tables.c (deriva de las cabeceras publicas, no del juego)."""
import os
import re
import subprocess
import sys

INC = "C:/msys64/mingw32/include"
HEADERS = ["dxgi.h", "dxgi1_2.h", "d3d11.h", "d3d11_1.h"]
WANT = re.compile(r"^(ID3D11|IDXGI)")
SKIP = {"ID3D11Debug", "ID3D11InfoQueue", "ID3D11SwitchToRef", "ID3D11TracingDevice", "ID3D11RefTrackingOptions",
        "ID3D11RefDefaultTrackingOptions", "ID3D11ShaderReflection", "ID3D11ShaderTrace", "ID3D11ShaderTraceFactory",
        "ID3D11FunctionReflection", "ID3D11LibraryReflection", "ID3D11Module", "ID3D11ModuleInstance", "ID3D11Linker",
        "ID3D11FunctionLinkingGraph", "ID3D11LinkingNode"}
EIGHT = {"UINT64", "INT64", "LARGE_INTEGER", "DOUBLE", "double", "ULONGLONG", "LONGLONG"}


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    text = "\n".join(open(os.path.join(INC, h), encoding="latin-1").read() for h in HEADERS)
    # IID: __CRT_UUID_DECL(IFoo, 0x..., ...) o DEFINE_GUID(IID_IFoo, ...)
    iids = {}
    for m in re.finditer(r"__CRT_UUID_DECL\((\w+),\s*([^)]*)\)", text):
        iids[m.group(1)] = [int(x, 0) for x in m.group(2).replace("\n", " ").split(",")]
    for m in re.finditer(r"DEFINE_GUID\(IID_(\w+),\s*([^)]*)\)", text):
        iids.setdefault(m.group(1), [int(x, 0) for x in m.group(2).replace("\n", " ").split(",")])
    ifaces = {}
    for m in re.finditer(r"typedef struct (\w+)Vtbl \{(.*?)\} \1Vtbl;", text, re.S):
        name, body = m.group(1), m.group(2)
        if not WANT.match(name) or name in SKIP or name in ifaces: continue
        meths = []
        for mm in re.finditer(r"([\w ]+?)\s*\(STDMETHODCALLTYPE \*(\w+)\)\(\s*(.*?)\);", body, re.S):
            ret, mname, params = mm.group(1).strip(), mm.group(2), mm.group(3)
            ps = [p.strip() for p in re.sub(r"\s+", " ", params).split(",") if p.strip()]
            args = []
            for p in ps:
                arr = "[" in p
                p0 = re.sub(r"\[.*?\]", "", p).strip()
                toks = p0.replace("*", " * ").split()
                pname = toks[-1]
                ptrs = toks.count("*") + (1 if arr else 0)
                base = [t for t in toks[:-1] if t not in ("const", "*", "struct", "enum")]
                btype = base[-1] if base else ""
                size = 8 if ptrs == 0 and btype in EIGHT else 4
                args.append((btype, ptrs, pname, "const" in toks, size))
            meths.append((ret, mname, args))
        ifaces[name] = meths
    names = sorted(ifaces, key=lambda n: (not n.startswith("IDXGI"), n))
    idx = {n: i for i, n in enumerate(names)}
    # tamanos de las descripciones (en 32 bits, con el gcc i686 de MSYS2)
    desc_types = set()
    for n in names:
        for ret, mname, args in ifaces[n]:
            for t, ptrs, pn, c, sz in args[1:]:
                if ptrs == 1 and re.search(r"_DESC1?$|_DESC\d?$", t): desc_types.add(t)
    desc_types = sorted(desc_types)
    src = os.path.join(out, "sizes.c")
    with open(src, "w") as f:
        f.write("#define COBJMACROS\n#include <stdio.h>\n#include <d3d11_1.h>\n#include <dxgi1_2.h>\nint main(void){\n")
        for t in desc_types: f.write(f'printf("{t} %u\\n", (unsigned)sizeof({t}));\n')
        f.write("return 0;}\n")
    exe = os.path.join(out, "sizes.exe")
    env = dict(os.environ, MSYSTEM="MINGW32", CHERE_INVOKING="1")
    cmd = f"gcc -o '{exe}' '{src}' && '{exe}'".replace("\\", "/")
    r = subprocess.run(["C:/msys64/usr/bin/bash", "-lc", cmd], capture_output=True, text=True, env=env)
    if r.returncode: sys.exit("no se pudieron medir los tamanos:\n" + r.stderr)
    sizes = {l.split()[0]: int(l.split()[1]) for l in r.stdout.splitlines() if l.strip()}
    W = ["/* Generado por tools/vita_run/gen_com.py a partir de las cabeceras de MinGW: no editar. */",
         '#include "com.h"']
    W.append(f"const int com_niface = {len(names)};")
    slots = []
    for n in names:
        for k, (ret, mname, args) in enumerate(ifaces[n]): slots.append((n, k))
    W.append(f"const int com_nslot = {len(slots)};")
    # metodos
    mrows = []
    for n in names:
        for k, (ret, mname, args) in enumerate(ifaces[n]):
            nb = sum(a[4] for a in args)
            out_if = out_arg = riid_arg = desc_arg = desc_size = in_obj = -1
            for ai, (t, ptrs, pn, c, sz) in enumerate(args):
                if ai == 0: continue
                if ptrs == 2 and t in idx and out_arg < 0: out_if, out_arg = idx[t], ai
                if ptrs == 2 and t == "void" and out_arg < 0: out_arg = ai
                if t in ("REFIID", "REFGUID") and riid_arg < 0: riid_arg = ai
                if ptrs == 1 and t in sizes and desc_arg < 0: desc_arg, desc_size = ai, sizes[t]
                if ptrs == 1 and t in idx and in_obj < 0: in_obj = ai
            rk = 0 if ret == "HRESULT" else 1 if ret == "ULONG" else 2 if ret == "void" else 3
            mrows.append(f'  {{"{mname}", {nb}, {rk}, {out_if}, {out_arg}, {riid_arg}, {desc_arg}, {desc_size}, {in_obj}, {1 if desc_arg >= 0 and not args[desc_arg][3] else 0}}}')
    W.append("const com_method com_methods[] = {\n" + ",\n".join(mrows) + "\n};")
    first = 0
    irows = []
    for n in names:
        g = iids.get(n)
        gs = "{0x%08x, 0x%04x, 0x%04x, {%s}}" % (g[0], g[1], g[2], ", ".join("0x%02x" % b for b in g[3:])) if g else "{0, 0, 0, {0}}"
        irows.append(f'  {{"{n}", {first}, {len(ifaces[n])}, {gs}}}')
        first += len(ifaces[n])
    W.append("const com_iface com_ifaces[] = {\n" + ",\n".join(irows) + "\n};")
    open(os.path.join(out, "com_tables.c"), "w").write("\n".join(W) + "\n")
    print(f"interfaces {len(names)}, metodos {len(slots)}, descripciones con tamano {len(sizes)} -> {out}/com_tables.c")


if __name__ == "__main__":
    main()
