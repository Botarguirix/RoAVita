"""Test diferencial del runtime nativo (roadmap 9.3).

Ejecuta las funciones ORIGINALES del exe con unicorn (x86 de 32 bits) sobre casos generados y
compara byte a byte con lo que da rt_native.h compilado (harness.c, en WSL con gcc).
Uso:  python -P tools/test_rtn/ref.py work/roa.exe gen   work/test_rtn   -> casos.bin + ref.bin
      (compilar y ejecutar harness: tools/test_rtn/run.sh)
      python -P tools/test_rtn/ref.py work/roa.exe cmp   work/test_rtn   -> informe
Formato de caso (little endian): func, ecx, edx, nargs, args[4], arena[ARENA]
Formato de resultado: eax, edx, st0 (double), fallback, esp_pop, nlog, log[8][2], arena[ARENA]
"""
import collections, math, os, random, struct, sys
import unicorn as U
from unicorn import x86_const as X

ARENA, A0, STK = 256, 0x10000000, 0x20001000
RET = 0x0DEAD000
HOOKS = {0x5553510: 1, 0x5554C50: 2, 0x5558EB0: 3, 0x552CF70: 4,  # lock, unlock, YYFree, delete
         0x57AF765: 5, 0x559C640: 6}  # operator new, MemoryManager::Alloc: devuelven NEW_AT / ALLOC_AT
NEW_AT, ALLOC_AT = 0x100000C0, 0x100000D0  # A0+0xC0, A0+0xD0; args[3] = 1: new devuelve 0
FUNCS = {"free": 0x401680, "copy": 0x401870, "real": 0x5557A60, "int32": 0x55575C0, "bool": 0x5556250,
         "addi": 0x408350, "plus": 0x453880, "cmp": 0x5577260, "aget": 0x408290, "aset": 0x5555F00,
         "addrv": 0x4084B0, "subrv": 0x408D20, "mulrv": 0x441FD0, "plusrv": 0x408070, "minusrv": 0x408610,
         "mulri": 0x441C20, "mulir": 0x441EA0, "minusir": 0x441D70, "mkstr": 0x554A750}
RES_INT = ("mulri", "mulir", "minusir")  # su temporal REAL lleva basura de la pila en flags: no se compara
CASE = struct.Struct("<8I%ds" % ARENA)
RES = struct.Struct("<IIdIII16I%ds" % ARENA)


def load_pe(path):
    d = open(path, "rb").read()
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    nsec = struct.unpack_from("<H", d, pe + 6)[0]
    opt = struct.unpack_from("<H", d, pe + 20)[0]
    base = struct.unpack_from("<I", d, pe + 24 + 28)[0]
    secs = []
    for i in range(nsec):
        o = pe + 24 + opt + 40 * i
        vsz, va, rsz, roff = struct.unpack_from("<IIII", d, o + 8)
        secs.append((base + va, max(vsz, rsz), d[roff:roff + rsz]))
    return secs


def make_uc(secs):
    uc = U.Uc(U.UC_ARCH_X86, U.UC_MODE_32)
    for va, sz, data in secs:
        lo, hi = va & ~0xFFF, (va + sz + 0xFFF) & ~0xFFF
        uc.mem_map(lo, hi - lo)
        uc.mem_write(va, data)
    uc.mem_map(A0, 0x1000); uc.mem_map(STK - 0x2000, 0x3000); uc.mem_map(RET, 0x1000)
    uc.mem_map(0, 0x1000)  # fs tiene base 0 en unicorn: fs:[0] (cadena SEH) cae en la pagina 0
    return uc


def fp80_to_double(mant, exp):
    if exp == 0 and mant == 0: return 0.0
    sign = -1.0 if exp & 0x8000 else 1.0
    e = exp & 0x7FFF
    if e == 0x7FFF: return sign * math.inf if (mant << 1) & ((1 << 64) - 1) == 0 else math.nan
    return sign * math.ldexp(mant, e - 16383 - 63)


def run_orig(uc, func, ecx, edx, args, arena):
    uc.mem_write(A0, arena)
    esp = STK
    uc.mem_write(esp, struct.pack("<4I", *args))
    esp -= 4; uc.mem_write(esp, struct.pack("<I", RET))
    for r, v in ((X.UC_X86_REG_ESP, esp), (X.UC_X86_REG_ECX, ecx), (X.UC_X86_REG_EDX, edx),
                 (X.UC_X86_REG_EAX, 0x11111111), (X.UC_X86_REG_EBX, 0x22222222),
                 (X.UC_X86_REG_ESI, 0x33333333), (X.UC_X86_REG_EDI, 0x44444444), (X.UC_X86_REG_EBP, STK + 0x800)):
        uc.reg_write(r, v)
    uc.reg_write(X.UC_X86_REG_FPCW, 0x27F)  # doble precision, como MSVC
    uc.mem_write(0, struct.pack("<I", 0xFFFFFFFF))
    log = []

    def hook(uc, addr, size, user):
        if addr in HOOKS:
            sp = uc.reg_read(X.UC_X86_REG_ESP)
            ret, a1 = struct.unpack("<II", uc.mem_read(sp, 8))
            log.append((HOOKS[addr], a1 if HOOKS[addr] >= 3 else 0))
            if HOOKS[addr] == 5: uc.reg_write(X.UC_X86_REG_EAX, 0 if args[3] == 1 else NEW_AT)
            if HOOKS[addr] == 6: uc.reg_write(X.UC_X86_REG_EAX, ALLOC_AT)
            uc.reg_write(X.UC_X86_REG_ESP, sp + 4)
            uc.reg_write(X.UC_X86_REG_EIP, ret)
    h = uc.hook_add(U.UC_HOOK_CODE, hook, begin=min(HOOKS), end=max(HOOKS))
    try:
        uc.emu_start(func, RET, count=200000)
    finally:
        uc.hook_del(h)
    eax, edx2, esp2 = (uc.reg_read(r) for r in (X.UC_X86_REG_EAX, X.UC_X86_REG_EDX, X.UC_X86_REG_ESP))
    top = (uc.reg_read(X.UC_X86_REG_FPSW) >> 11) & 7
    m, e = uc.reg_read(X.UC_X86_REG_FP0 + top)
    st0 = fp80_to_double(m, e)
    return eax, edx2, st0, esp2 - (esp + 4), log, bytes(uc.mem_read(A0, ARENA))


def rv(val8, kind, flags=0):
    return val8 + struct.pack("<II", flags, kind)


def gen_cases(rnd):
    D = [0.0, -0.0, 0.5, 0.5000001, 0.4999999, 1.0, -1.0, 2.5, -2.5, 1e300, -1e300, 2147483647.9,
         2147483648.0, -2147483648.9, -2147483649.0, 3e9, math.inf, -math.inf, math.nan, 5e-324, 123.456]
    I32 = [0, 1, -1, 0x7FFFFFFF, -0x80000000, 42, -42]
    I64 = [0, 1, -1, 1 << 40, -(1 << 40), 0x7FFFFFFFFFFFFFFF, -0x8000000000000000, 0xFFFFFFFF]
    vals = []
    for d in D: vals += [(0, struct.pack("<d", d)), (13, struct.pack("<d", d))]
    for i in I32: vals += [(7, struct.pack("<iI", i, rnd.getrandbits(32))), (3, struct.pack("<iI", i, 0xCAFEBABE))]
    for i in I64: vals.append((10, struct.pack("<q", i)))
    for _ in range(40):
        k = rnd.choice([0, 13, 7, 3, 10])
        vals.append((k, struct.pack("<d", rnd.uniform(-1e6, 1e6)) if k in (0, 13) else rnd.randbytes(8)))
    cases = []
    junk = bytes(rnd.getrandbits(8) for _ in range(ARENA))
    for name in ("real", "int32", "bool", "free"):
        for k, v in vals:
            for hi in (0, 0x80000000):  # bits altos del campo kind (se enmascaran)
                ar = bytearray(junk); ar[0:16] = rv(v, k | hi, rnd.getrandbits(32))
                cases.append((FUNCS[name], 0, 0x55555555, [A0, 0, 0, 0], bytes(ar)))
    # copia: destino en A0+0x20 con basura
    for k, v in vals:
        ar = bytearray(junk); ar[0:16] = rv(v, k, rnd.getrandbits(32))
        cases.append((FUNCS["copy"], A0 + 0x20, 0x55555555, [A0, 0, 0, 0], bytes(ar)))
    for kind in (4, 5, 8, 9, 11, 12, 14, 0xFFFFFF):  # kinds sin nada que copiar o liberar
        for name in ("copy", "free", "bool") if kind != 14 else ("copy",):
            ar = bytearray(junk); ar[0:16] = rv(rnd.randbytes(8), kind, rnd.getrandbits(32))
            cases.append((FUNCS[name], A0 + 0x20 if name == "copy" else 0, 0x55555555, [A0, 0, 0, 0], bytes(ar)))
    # strings: RValue en A0, RefString en A0+0x40 {str, refcount, size}
    for rc in (1, 2, 5):
        for null in (False, True):
            ar = bytearray(junk)
            ar[0:16] = rv(struct.pack("<II", 0 if null else A0 + 0x40, 0x77777777), 1 | 0x01000000, 0)
            ar[0x40:0x4C] = struct.pack("<III", A0 + 0x80, rc, 9)
            for name, ecx in (("free", 0), ("copy", A0 + 0x20)):
                cases.append((FUNCS[name], ecx, 0x55555555, [A0, 0, 0, 0], bytes(ar)))
    # arrays (solo copia es nativa): RefDyn en A0+0x60 {refcount, filas, owner, ?, nfilas}
    for owner in (0, A0 + 0x90):
        ar = bytearray(junk)
        ar[0:16] = rv(struct.pack("<II", A0 + 0x60, 0), 2, 0)
        ar[0x60:0x74] = struct.pack("<5I", 1, A0 + 0xA0, owner, 0, 1)
        cases.append((FUNCS["copy"], A0 + 0x20, 0x55555555, [A0, 0, 0, 0], bytes(ar)))
    # fase 2: += int (ecx = A0), operator+(res = A0+0x20, a = A0, int), YYCompareVal(a = A0, b = A0+0x20, prec)
    INTS = [0, 1, -1, 7, -1000, 0x7FFFFFFF, -0x80000000]
    for k, v in vals + [(1, struct.pack("<II", A0 + 0x40, 0)), (5, bytes(8)), (6, bytes(8))]:
        for hi in (0, 0x01000000):
            for n in rnd.sample(INTS, 3):
                ar = bytearray(junk); ar[0:16] = rv(v, k | hi, rnd.getrandbits(32))
                ar[0x40:0x4C] = struct.pack("<III", A0 + 0x80, 1, 9)
                cases.append((FUNCS["addi"], A0, 0x55555555, [n & 0xFFFFFFFF, 0, 0, 0], bytes(ar)))
                cases.append((FUNCS["plus"], 0, 0x55555555, [A0 + 0x20, A0, n & 0xFFFFFFFF, 0], bytes(ar)))
    PREC = [0.0, 1e-5, 0.5, math.nan]
    kinds = [0, 13, 7, 10, 5, 3, 2, 1, 6, 4, 0xFFFFFF]
    def val(k):
        if k in (0, 13): return struct.pack("<d", rnd.choice(D + [rnd.uniform(-10, 10)]))
        if k == 7: return struct.pack("<iI", rnd.choice(I32 + [rnd.randint(-5, 5)]), 0)
        if k == 10: return struct.pack("<q", rnd.choice(I64 + [rnd.randint(-5, 5)]))
        return rnd.randbytes(8)
    for ka in kinds:
        for kb in kinds:
            for _ in range(6 if ka in (0, 13, 7, 10) and kb in (0, 13, 7, 10) else 1):
                ar = bytearray(junk); ar[0:16] = rv(val(ka), ka); ar[0x20:0x30] = rv(val(kb), kb)
                p = struct.unpack("<II", struct.pack("<d", rnd.choice(PREC)))
                cases.append((FUNCS["cmp"], 0, 0x55555555, [A0, A0 + 0x20, p[0], p[1]], bytes(ar)))
    # numeros cercanos con precision: 1e-5
    for _ in range(60):
        x = rnd.uniform(-3, 3); y = x + rnd.choice([0, 1e-6, -1e-6, 1e-4, -1e-4])
        ka, kb = rnd.choice([(0, 0), (0, 7), (7, 0), (13, 0)])
        ar = bytearray(junk)
        ar[0:16] = rv(struct.pack("<d", x) if ka != 7 else struct.pack("<iI", round(x), 0), ka)
        ar[0x20:0x30] = rv(struct.pack("<d", y) if kb != 7 else struct.pack("<iI", round(y), 0), kb)
        p = struct.unpack("<II", struct.pack("<d", 1e-5))
        cases.append((FUNCS["cmp"], 0, 0x55555555, [A0, A0 + 0x20, p[0], p[1]], bytes(ar)))
    # fase 3: arrays. RValue en A0 -> RefDyn en A0+0x40 {refcount, pArray, owner, ?, rows};
    # pArray en A0+0x60: fila 0 {len0, A0+0x80}, fila 1 {len1, A0+0xC0}; 4 RValue por fila
    IDX = [0, 1, 3, 4, -1, 31999, 32000, 32001, 32003, 32004, 64000, -32000, 0x7FFFFFFF]
    for rc in (1, 2):
        for owner in (0, A0, A0 + 0x20):
            for rows in (1, 2):
                for lens in ((4, 4), (2, 0)):
                    for hi in (0, 0x01000000):
                        ar = bytearray(junk)
                        ar[0:16] = rv(struct.pack("<II", A0 + 0x40, 0x99999999), 2 | hi, rnd.getrandbits(32))
                        ar[0x40:0x54] = struct.pack("<5I", rc, A0 + 0x60, owner, 0, rows)
                        ar[0x60:0x70] = struct.pack("<4I", lens[0], A0 + 0x80, lens[1], A0 + 0xC0)
                        for n in IDX:
                            cases.append((FUNCS["aget"], A0, 0x55555555, [n & 0xFFFFFFFF, 0, 0, 0], bytes(ar)))
                            # -32000 (fila -1) en SET lee la direccion 0: en unicorn esa pagina esta
                            # mapeada (fs:), en Windows y en la Vita la original tambien fallaria
                            if n != -32000:
                                cases.append((FUNCS["aset"], 0, 0x55555555, [A0, n & 0xFFFFFFFF, 0, 0], bytes(ar)))
    for k, ptr in ((0, A0 + 0x40), (2, 0), (1, A0 + 0x40), (5, 0)):  # no es array o es nulo
        ar = bytearray(junk); ar[0:16] = rv(struct.pack("<II", ptr, 0), k, 0)
        ar[0x40:0x54] = struct.pack("<5I", 1, A0 + 0x60, A0, 0, 1); ar[0x60:0x68] = struct.pack("<2I", 4, A0 + 0x80)
        for n in (0, 1):
            cases.append((FUNCS["aget"], A0, 0x55555555, [n, 0, 0, 0], bytes(ar)))
            cases.append((FUNCS["aset"], 0, 0x55555555, [A0, n, 0, 0], bytes(ar)))
    # fase 4: operadores. a en A0, b en A0+0x20, resultado en A0+0x60; RefString en A0+0x40
    KOP = [0, 13, 7, 10, 3, 1, 5, 2, 6, 0xFFFFFF, 0x01000000, 0x01000007]
    def opval(k):
        if k & 0xFFFFFF == 1: return struct.pack("<II", A0 + 0x40, 0)
        if k & 0xFFFFFF == 2: return struct.pack("<II", A0 + 0xA0, 0)  # la copia toca el refcount
        return val(k & 0xFFFFFF)
    for ka in KOP:
        for kb in KOP:
            for _ in range(4 if ka in (0, 13, 7, 10) and kb in (0, 13, 7, 10) else 1):
                ar = bytearray(junk); ar[0:16] = rv(opval(ka), ka, rnd.getrandbits(32)); ar[0x20:0x30] = rv(opval(kb), kb, rnd.getrandbits(32))
                ar[0x40:0x4C] = struct.pack("<III", A0 + 0x80, 1, 9)
                ar = bytes(ar)
                for name in ("addrv", "subrv", "mulrv"):
                    cases.append((FUNCS[name], A0, 0x55555555, [A0 + 0x20, 0, 0, 0], ar))
                for name in ("plusrv", "minusrv"):
                    cases.append((FUNCS[name], 0, 0x55555555, [A0 + 0x60, A0, A0 + 0x20, 0], ar))
                n = rnd.choice([0, 1, -1, 3, -7, 0x7FFFFFFF, -0x80000000]) & 0xFFFFFFFF
                cases.append((FUNCS["mulri"], 0, 0x55555555, [A0 + 0x60, A0, n, 0], ar))
                cases.append((FUNCS["mulir"], 0, 0x55555555, [A0 + 0x60, n, A0 + 0x20, 0], ar))
                cases.append((FUNCS["minusir"], 0, 0x55555555, [A0 + 0x60, n, A0 + 0x20, 0], ar))
    # YYCreateString(out = A0, s): texto en A0+0x40 (largo 0, 1, 5 o 15) o NULL; new devuelve 0 o no
    for txt in (b"", b"a", b"hola!", b"Zetterburn 1234", None):
        for fail in (0, 1):
            ar = bytearray(junk); ar[0:16] = rv(rnd.randbytes(8), rnd.choice([0, 1, 5]), rnd.getrandbits(32))
            if txt is not None: ar[0x40:0x40 + len(txt) + 1] = txt + b"\0"
            cases.append((FUNCS["mkstr"], 0, 0x55555555, [A0, A0 + 0x40 if txt is not None else 0, 0, fail], bytes(ar)))
    return cases


def same(fn, r, t):
    """r, t: tuplas RES. free/real: eax sin valor definido; bool: solo al."""
    same_eax = fn in ("free", "real") or r[0] == t[0]
    if fn == "bool": same_eax = (r[0] & 0xFF) == (t[0] & 0xFF)
    same_st0 = fn != "real" or struct.pack("<d", r[2]) == struct.pack("<d", t[2]) or (math.isnan(r[2]) and math.isnan(t[2]))
    if fn in RES_INT:
        ra, ta = bytearray(r[-1]), bytearray(t[-1]); ra[0x68:0x6C] = ta[0x68:0x6C] = bytes(4)
        return same_eax and same_st0 and r[4] == t[4] and r[5:-1] == t[5:-1] and ra == ta
    return same_eax and same_st0 and r[4] == t[4] and r[5:] == t[5:]


def main():
    exe, mode, d = sys.argv[1], sys.argv[2], sys.argv[3]
    os.makedirs(d, exist_ok=True)
    if mode == "gen":
        cases = gen_cases(random.Random(1234))
        uc = make_uc(load_pe(exe))
        with open(os.path.join(d, "casos.bin"), "wb") as fc, open(os.path.join(d, "ref.bin"), "wb") as fr:
            for func, ecx, edx, args, ar in cases:
                fc.write(CASE.pack(func, ecx, edx, 1, *args, ar))
                try:
                    eax, edx2, st0, pop, log, ar2 = run_orig(uc, func, ecx, edx, args, ar)
                    lg = [x for p in (log + [(0, 0)] * 8)[:8] for x in p]
                    fr.write(RES.pack(eax, edx2, st0, 0, pop, len(log), *lg, ar2))
                except U.UcError:  # YYError, destructor virtual, etc.: fuera del alcance nativo
                    fr.write(RES.pack(0, 0, 0.0, 2, 0, 0, *([0] * 16), bytes(ARENA)))
        print(len(cases), "casos generados con las funciones originales")
        return
    names = {v: k for k, v in FUNCS.items()}
    if mode == "vitaprep":  # casos para el banco (tools/test_rtn/vita): sin los que salen del camino comun
        cs = open(os.path.join(d, "casos.bin"), "rb").read(); rf = open(os.path.join(d, "ref.bin"), "rb").read()
        keep = [i for i in range(len(cs) // CASE.size) if RES.unpack_from(rf, i * RES.size)[3] != 2]
        with open(os.path.join(d, "vita_casos.bin"), "wb") as fc, open(os.path.join(d, "vita_ref.bin"), "wb") as fr:
            for i in keep:
                fc.write(cs[i * CASE.size:(i + 1) * CASE.size]); fr.write(rf[i * RES.size:(i + 1) * RES.size])
        print(len(keep), "casos para el banco"); return
    if mode == "vitacmp":  # res_T (original traducida) y res_N (nativa) del banco frente al x86 real
        cs = open(os.path.join(d, "vita_casos.bin"), "rb").read(); rf = open(os.path.join(d, "vita_ref.bin"), "rb").read()
        bad = 0
        for tag in ("T", "N"):
            rs = open(os.path.join(d, f"res_{tag}.bin"), "rb").read()
            n = len(cs) // CASE.size; ok = out = 0; diff = collections.Counter()
            for i in range(n):
                c = CASE.unpack_from(cs, i * CASE.size); r = RES.unpack_from(rf, i * RES.size); t = RES.unpack_from(rs, i * RES.size)
                fn = names[c[0]]
                if t[3]: out += 1; continue
                if same(fn, r, t): ok += 1
                else:
                    diff[fn] += 1; bad += tag == "N"
                    if sum(diff.values()) <= 6:
                        print(f"  {tag} DIFERENCIA caso {i} {fn} kind={struct.unpack_from('<I', c[8], 12)[0]:#x}: "
                              f"x86 eax={r[0]:#x} st0={r[2]!r} | {tag} eax={t[0]:#x} st0={t[2]!r} log {r[6:6+2*r[5]]} / {t[6:6+2*t[5]]} arena_igual={r[-1] == t[-1]}")
            print(f"{'traducida' if tag == 'T' else 'nativa   '}: {n} casos, {ok} iguales al x86, {sum(diff.values())} distintos {dict(diff)}, {out} fuera del banco")
        sys.exit(1 if bad else 0)
    cs = open(os.path.join(d, "casos.bin"), "rb").read()
    rf = open(os.path.join(d, "ref.bin"), "rb").read()
    nt = open(os.path.join(d, "nat.bin"), "rb").read()
    n = len(cs) // CASE.size
    ok = bad = fb = 0
    for i in range(n):
        c = CASE.unpack_from(cs, i * CASE.size)
        r = RES.unpack_from(rf, i * RES.size); t = RES.unpack_from(nt, i * RES.size)
        fn = names[c[0]]
        if t[3]: fb += 1; continue  # caso que la version nativa manda a la original
        if r[3] == 2:  # la original llega a codigo que no se emula; la nativa debia delegarlo
            bad += 1
            if bad <= 10: print(f"DIFERENCIA caso {i} {fn}: la original sale del camino comun y la nativa no delega")
            continue
        if same(fn, r, t): ok += 1
        else:
            bad += 1
            if bad <= 10:
                print(f"DIFERENCIA caso {i} {fn} kind={struct.unpack_from('<I', c[8], 12)[0]:#x}: "
                      f"orig eax={r[0]:#x} st0={r[2]!r} pop={r[4]} log={r[6:6 + 2 * r[5]]} | "
                      f"nativa eax={t[0]:#x} st0={t[2]!r} pop={t[4]} log={t[6:6 + 2 * t[5]]} "
                      f"arena_igual={r[-1] == t[-1]}")
    print(f"{n} casos: {ok} iguales, {bad} distintos, {fb} enviados a la original")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
