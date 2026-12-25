"""Genera los dos archivos del arnes de PC que dependen del juego (van en work/, no al repo):
  h2_imports.c: imp_<DLL>_<funcion> para las 247 importaciones, como puentes a la DLL real
                (h2_real: LoadLibrary + GetProcAddress la primera vez, llamada sobre la pila emulada).
  h2_entries.c: las entradas de las funciones traducidas (gml + rt), ordenadas, para los saltos
                de entrada que h2.c escribe en la copia de .text.
Uso: python3 gen_h2.py roa.exe funciones.tsv carpeta_salida
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from dispatch import pe_imports  # noqa: E402

OVERRIDE = {"KERNEL32_GetModuleFileNameW", "KERNEL32_GetModuleFileNameA", "KERNEL32_GetProcAddress", "KERNEL32_WriteFile",
            "USER32_GetKeyState", "USER32_GetAsyncKeyState", "KERNEL32_LoadLibraryW", "KERNEL32_CreateFileW",
            "KERNEL32_HeapAlloc", "KERNEL32_HeapFree", "KERNEL32_HeapSize", "KERNEL32_HeapReAlloc",
            "KERNEL32_GetSystemTimeAsFileTime", "SHELL32_SHGetFolderPathW", "KERNEL32_GetEnvironmentVariableW",
            "d3d11_D3D11CreateDevice", "USER32_GetActiveWindow"}  # en h2.c


def main():
    exe, tsv, out = sys.argv[1:4]
    os.makedirs(out, exist_ok=True)
    _, imps = pe_imports(exe)
    W = ["/* Generado por tools/h2/gen_h2.py */", "#include <stdint.h>",
         "uint64_t h2_real(uint32_t, uint32_t, uint32_t, void **, const char *, const char *, int);"]
    for i, (_, dll, fn) in enumerate(imps):
        name = f"{dll}_{fn}"
        if name in OVERRIDE: continue
        sym = f"#{fn[3:]}" if fn.startswith("ord") and fn[3:].isdigit() else fn
        W.append(f"uint64_t imp_{name}(uint32_t esp, uint32_t ecx, uint32_t edx) {{ static void *p; "
                 f"return h2_real(esp, ecx, edx, &p, \"{dll}.dll\", \"{sym}\", {i}); }}")
    open(os.path.join(out, "h2_imports.c"), "w").write("\n".join(W) + "\n")
    ents = sorted(int(l.split("\t")[0], 16) for l in open(tsv)
                  if not l.startswith("inicio") and l.split("\t")[3] in ("gml", "rt"))
    E = ["/* Generado por tools/h2/gen_h2.py */", "#include <stdint.h>",
         f"const uint32_t h2_nentries = {len(ents)};",
         "const uint32_t h2_entries[] = {" + ",".join(f"0x{a:x}" for a in ents) + "};"]
    open(os.path.join(out, "h2_entries.c"), "w").write("\n".join(E) + "\n")
    print(f"importaciones {len(imps)} ({len(OVERRIDE)} sustituidas en h2.c), entradas {len(ents)}")


if __name__ == "__main__":
    main()
