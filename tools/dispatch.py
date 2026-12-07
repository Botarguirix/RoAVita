"""Tabla de dispatch() y externas del juego traducido (roadmap 1.5).

Uso: python3 dispatch.py roa.exe funciones.tsv externas.txt salida.c
  funciones.tsv: de funcs.py (1.4); externas.txt: de x86all.py (las rt_XXXX que llama el C).
La salida deriva del juego (direcciones y nombres de sus funciones): va en work/ o ~/rv, nunca al repo.

Genera:
- dispatch(a): direccion x86 de codigo (reubicada: + g_delta, o sin reubicar) -> funcion traducida. Claves ordenadas de todas las
  funciones gml+rt y un indice por pagina de 4 KB del .text: cada busqueda recorre solo las
  entradas de su pagina. Una direccion desconocida guarda g_dispatch_miss y devuelve
  dispatch_miss(), que para con TRAP(direccion).
- Importaciones: imp_init() escribe en cada ranura de la IAT una direccion ficticia
  (IMP_BASE + 16*i) y dispatch() la convierte en imp_<DLL>_<funcion>. Por defecto son stubs
  debiles que paran con TRAP(IMP_BASE + 16*i) (ver imp_name()); la capa nativa (3.x) los
  sustituye con definiciones normales. Convenio: stdcall, esp apunta al hueco de vuelta, los
  argumentos en esp+4...; la funcion debe dejar g_esp = esp + 4 + 4*nargs.
- rt_XXXX: las que son entrada de una funcion traducida llaman a f_XXXX (las delegaciones
  de rt_native.c y llamadas a funciones que no se tradujeron en ese lote); el resto
  (funclets de excepcion, colas a mitad de otra funcion de la CRT) son stubs debiles con TRAP.
"""
import os
import struct
import sys

IMP_BASE = 0xFFF00000
PAGE = 12


def pe_imports(path):
    d = open(path, "rb").read()
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    nsec = struct.unpack_from("<H", d, pe + 6)[0]
    opt = struct.unpack_from("<H", d, pe + 20)[0]
    base = struct.unpack_from("<I", d, pe + 24 + 28)[0]
    imp_rva = struct.unpack_from("<I", d, pe + 24 + 96 + 8)[0]
    secs = []
    text = None
    for i in range(nsec):
        o = pe + 24 + opt + 40 * i
        name = d[o:o + 8].rstrip(b"\0").decode()
        vsz, va, rsz, roff = struct.unpack_from("<IIII", d, o + 8)
        secs.append((va, max(vsz, rsz), roff))
        if name == ".text": text = (base + va, base + va + vsz)

    def r2o(rva):
        for va, sz, roff in secs:
            if va <= rva < va + sz: return rva - va + roff
        raise ValueError(hex(rva))

    def cstr(o): return d[o:d.index(b"\0", o)].decode()
    out, o = [], r2o(imp_rva)
    while True:
        ilt, _, _, nm, iat = struct.unpack_from("<IIIII", d, o)
        if not nm: break
        dll = cstr(r2o(nm)).rsplit(".", 1)[0]
        k = 0
        while True:
            e = struct.unpack_from("<I", d, r2o(ilt or iat) + 4 * k)[0]
            if not e: break
            fn = f"ord{e & 0xFFFF}" if e & 0x80000000 else cstr(r2o(e & 0x7FFFFFFF) + 2)
            out.append((base + iat + 4 * k, dll, fn))
            k += 1
        o += 20
    return text, out


def main():
    exe, tsv, ext, outp = sys.argv[1:5]
    text, imps = pe_imports(exe)
    kinds = {}
    for l in open(tsv):
        p = l.rstrip("\n").split("\t")
        if p[0] != "inicio": kinds[int(p[0], 16)] = p[3]
    ents = sorted(a for a, k in kinds.items() if k in ("gml", "rt"))
    externs = [l.strip() for l in open(ext) if l.strip()]
    # delegaciones de rt_native.c (rtn_X_slow llama a rt_X): son funciones traducidas
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from x86c import NATIVE
    externs += [f"rt_{a:x}" for a in sorted(NATIVE) if f"rt_{a:x}" not in externs]
    lo, hi = text
    npg = ((hi - lo) >> PAGE) + 1
    pg, j = [], 0
    for p in range(npg + 1):
        a = lo + (p << PAGE)
        while j < len(ents) and ents[j] < a: j += 1
        pg.append(j)
    W = []
    w = W.append
    w("/* Generado por tools/dispatch.py: deriva del juego, no va al repo. */")
    w('#include "x86rt.h"')
    w("X86_TLS uint32_t g_dispatch_miss;")
    w("uint32_t g_mxcsr = 0x1F80u;")
    w("X86_TLS uint32_t g_ebp;")
    w("X86_TLS uint32_t g_r[11];")  # [10]: ecx que devuelven las auxiliares como __aulldvrm
    w("X86_TLS X128 g_xmm[2];")
    w("volatile int g_x86_lock;")
    w("__attribute__((weak)) uint64_t dispatch_miss(uint32_t esp, uint32_t ecx, uint32_t edx) "
      "{ (void)esp; (void)ecx; (void)edx; TRAP(g_dispatch_miss); return 0; }")
    for a in ents: w(f"uint64_t f_{a:x}(uint32_t, uint32_t, uint32_t);")
    # importaciones
    w(f"#define IMP_BASE 0x{IMP_BASE:08X}u")
    w(f"#define NIMP {len(imps)}u")
    # stubs que paran (la capa nativa los sustituye). El arnes de PC (tools/h2) compila con
    # -DH2_IMPORTS y define todos en h2_imports.c (puentes a las DLL reales).
    w("#ifndef H2_IMPORTS")
    for i, (_, dll, fn) in enumerate(imps):
        w(f"__attribute__((weak)) uint64_t imp_{dll}_{fn}(uint32_t esp, uint32_t ecx, uint32_t edx) "
          f"{{ (void)esp; (void)ecx; (void)edx; TRAP(0x{IMP_BASE + 16 * i:08X}u); return 0; }}")
    w("#else")
    for _, dll, fn in imps: w(f"uint64_t imp_{dll}_{fn}(uint32_t, uint32_t, uint32_t);")
    w("#endif")
    w("static const xfn IMPF[NIMP] = {" + ", ".join(f"imp_{dll}_{fn}" for _, dll, fn in imps) + "};")
    w("static const char *const IMPN[NIMP] = {" + ", ".join(f'"{dll}!{fn}"' for _, dll, fn in imps) + "};")
    w("static const uint32_t IMPS[NIMP] = {" + ", ".join(f"0x{s:x}u" for s, _, _ in imps) + "};")
    w("const char *imp_name(uint32_t a) { uint32_t i = (a - IMP_BASE) >> 4; "
      "return (a >= IMP_BASE && i < NIMP) ? IMPN[i] : 0; }")
    w("void imp_init(void) { for (uint32_t i = 0; i < NIMP; i++) ST32(D(IMPS[i]), IMP_BASE + 16u * i); }")
    # funciones del juego
    w(f"#define TEXT_LO 0x{lo:x}u")
    w(f"#define NPG {npg}u")
    w(f"static const uint32_t K[{len(ents)}] = {{" + ",".join(f"0x{a:x}" for a in ents) + "};")
    w(f"static xfn F[{len(ents)}] = {{" + ",".join(f"f_{a:x}" for a in ents) + "};")
    w(f"static const uint{16 if len(ents) < 65536 else 32}_t PG[NPG + 1] = {{" + ",".join(map(str, pg)) + "};")
    w("""/* cache directa de las llamadas indirectas (solo en la Vita: un hilo) */
#ifdef __vita__
static struct { uint32_t a; xfn f; } DC[4096];
static xfn dispatch2(uint32_t a);
xfn dispatch(uint32_t a) {
    uint32_t h = (a >> 4) & 4095u;
    if (DC[h].a == a && a) return DC[h].f;
    xfn f = dispatch2(a);
    if (f != dispatch_miss) { DC[h].a = a; DC[h].f = f; }
    return f;
}
static xfn dispatch2(uint32_t a) {
#else
xfn dispatch(uint32_t a) {
#endif
    uint32_t p = (a - g_delta - TEXT_LO) >> %d;  /* punteros reubicados (imagen en otra direccion) */
    if (p < NPG) a -= g_delta;
    else p = (a - TEXT_LO) >> %d;                /* por si llega una direccion sin reubicar */
    if (p < NPG) {
        for (uint32_t i = PG[p], e = PG[p + 1]; i < e; i++)
            if (K[i] == a) return F[i];
    } else if (a >= IMP_BASE && ((a - IMP_BASE) & 15u) == 0 && ((a - IMP_BASE) >> 4) < NIMP) {
        return IMPF[(a - IMP_BASE) >> 4];
    }
    g_dispatch_miss = a;
    return dispatch_miss;
}""" % (PAGE, PAGE))
    w("""/* cambiar una funcion por otra en las llamadas indirectas (antes de usarlas) */
void dispatch_override(uint32_t a, xfn f) {
    for (uint32_t i = 0; i < sizeof K / sizeof K[0]; i++) if (K[i] == a) F[i] = f;
}""")
    # externas rt_XXXX
    ne = nt = 0
    es = set(ents)
    # thunks: una externa cuyos bytes son un jmp directo (E9 rel32 / EB rel8) a una funcion
    # traducida se reenvia a ella (un jmp no toca registros); p. ej. thunks entre relleno int3
    d = open(exe, "rb").read()
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    nsec, optsz = struct.unpack_from("<H", d, pe + 6)[0], struct.unpack_from("<H", d, pe + 20)[0]
    base0 = struct.unpack_from("<I", d, pe + 24 + 28)[0]
    secs = [struct.unpack_from("<IIII", d, pe + 24 + optsz + 40 * i + 8) for i in range(nsec)]

    def thunk_target(va):
        for vsz, va0, rsz, roff in secs:
            if base0 + va0 <= va < base0 + va0 + rsz:
                o = roff + va - base0 - va0
                if d[o] == 0xE9: return (va + 5 + struct.unpack_from("<i", d, o + 1)[0]) & 0xFFFFFFFF
                if d[o] == 0xEB: return (va + 2 + struct.unpack_from("<b", d, o + 1)[0]) & 0xFFFFFFFF
        return None

    nthunk = 0
    for x in externs:
        a = int(x[3:], 16)
        tt = thunk_target(a) if a not in es else None
        if a in es:
            w(f"uint64_t {x}(uint32_t esp, uint32_t ecx, uint32_t edx) {{ return f_{a:x}(esp, ecx, edx); }}")
            ne += 1
        elif tt in es:
            w(f"uint64_t {x}(uint32_t esp, uint32_t ecx, uint32_t edx) {{ return f_{tt:x}(esp, ecx, edx); }}  /* thunk: jmp {tt:x} */")
            nthunk += 1
        else:
            w(f"__attribute__((weak)) uint64_t {x}(uint32_t esp, uint32_t ecx, uint32_t edx) "
              f"{{ (void)esp; (void)ecx; (void)edx; TRAP(0x{a:x}u); return 0; }}")
            nt += 1
    open(outp, "w").write("\n".join(W) + "\n")
    maxp = max(pg[i + 1] - pg[i] for i in range(npg))
    print(f"funciones {len(ents)}, paginas {npg} (maximo {maxp} funciones por pagina), "
          f"importaciones {len(imps)}, externas {len(externs)}: {ne} a f_, {nthunk} thunks, {nt} trampas")


if __name__ == "__main__":
    main()
