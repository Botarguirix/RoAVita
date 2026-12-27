"""Traductor estatico x86 (32 bits, codigo YYC de GameMaker) -> C, para la Vita.

Uso: x86c.py EXE DESENSAMBLADO TABLA_GML SALIDA.c
  DESENSAMBLADO: salida de objdump -M intel --no-show-raw-insn (una linea por instruccion,
  opcionalmente con el nombre de la funcion delante y un tabulador).
Todo lo que genera deriva del juego: solo en work/, nunca en el repositorio.

Modelo (ver docs/TRADUCTOR.md):
- Los punteros del juego son punteros de 32 bits de la Vita (sin base); las direcciones de datos
  de la imagen que lleva la tabla .reloc se desplazan con D(); las de codigo se quedan como estan
  y se resuelven con dispatch().
- ABI cdecl/thiscall de MSVC: ebx, esi, edi y ebp los conserva quien es llamado, asi que viven
  en variables locales; se pasan esp, ecx y edx; vuelven eax y edx; el esp final va en g_esp.
- st(0) solo aparece como valor de retorno double (fstp tras call): global g_st0.
"""
import collections, json, os, re, struct, sys

R32 = ("eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi")
R16 = {"ax": "eax", "cx": "ecx", "dx": "edx", "bx": "ebx", "sp": "esp", "bp": "ebp", "si": "esi", "di": "edi"}
R8L = {"al": "eax", "cl": "ecx", "dl": "edx", "bl": "ebx"}
R8H = {"ah": "eax", "ch": "ecx", "dh": "edx", "bh": "ebx"}
SIZE = {"BYTE": 8, "WORD": 16, "DWORD": 32, "QWORD": 64, "XMMWORD": 128}
CC = {"je": "zf", "jne": "!zf", "jb": "cf", "jae": "!cf", "jbe": "(cf|zf)", "ja": "!(cf|zf)",
      "jl": "(sf!=of)", "jge": "(sf==of)", "jle": "(zf|(sf!=of))", "jg": "(!zf&&sf==of)",
      "js": "sf", "jns": "!sf", "jp": "pf", "jnp": "!pf", "jo": "of", "jno": "!of"}


class PE:
    def __init__(self, path):
        d = self.d = open(path, "rb").read()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        nsec, optsz = struct.unpack_from("<H", d, pe + 6)[0], struct.unpack_from("<H", d, pe + 20)[0]
        o = pe + 24
        self.base = struct.unpack_from("<I", d, o + 28)[0]
        relrva, relsz = struct.unpack_from("<II", d, o + 96 + 5 * 8)
        self.secs, s = [], o + optsz
        for _ in range(nsec):
            n = d[s:s + 8].rstrip(b"\0").decode()
            vs, va, rs, ro = struct.unpack_from("<IIII", d, s + 8)
            self.secs.append((n, self.base + va, max(vs, rs), ro, rs))
            s += 40
        t = [x for x in self.secs if x[0] == ".text"][0]
        self.text = (t[1], t[1] + t[2])
        self.lo, self.hi = self.base, max(va + vs for _, va, vs, _, _ in self.secs)
        self.relocs, p = set(), self.va2off(self.base + relrva)
        end = p + relsz
        while p < end:
            page, size = struct.unpack_from("<II", d, p)
            if size < 8: break
            for i in range((size - 8) // 2):
                e = struct.unpack_from("<H", d, p + 8 + 2 * i)[0]
                if e >> 12 == 3: self.relocs.add(self.base + page + (e & 0xFFF))
            p += size

    def va2off(self, va):
        for _, sva, vs, ro, rs in self.secs:
            if sva <= va < sva + rs: return ro + va - sva
        return None

    def u32(self, va):
        o = self.va2off(va)
        return None if o is None else struct.unpack_from("<I", self.d, o)[0]

    def intext(self, v): return self.text[0] <= v < self.text[1]


def parse(path):
    """-> lista ordenada de (direccion, op, args)."""
    out = []
    for l in open(path, encoding="utf-8", errors="replace"):
        p = l.rstrip("\n").split("\t")
        m = [x for x in p if re.match(r"^\s*[0-9a-f]+:$", x)]
        if not m: continue
        ins = p[-1].split("<")[0].split("#")[0].strip()
        op, _, a = ins.partition(" ")
        out.append((int(m[0].strip()[:-1], 16), op, a.strip()))
    out.sort()
    return out


class Fn:
    """Traduce una funcion; tr() devuelve lineas de C por instruccion."""

    def __init__(self, g, start, ins, hi=None):
        self.g, self.start, self.ins = g, start, ins
        # hi: fin real de la funcion (funciones.tsv). Sin el, ultima instruccion + 16: un salto a
        # la funcion siguiente dentro de ese margen se tomaba por un salto interno roto.
        self.lo, self.hi = ins[0][0], (hi if hi else ins[-1][0] + 16)
        self.labels, self.unimpl = set(), collections.Counter()
        self.swtargets = {}
        self.gml = ABI.get(start, (None, 3, "r"))[2] == "g"
        self.deadslots()

    def deadslots(self):
        """Escrituras de la pila que nadie lee en el port: el estado de excepciones de C++ (+8 del nodo que se engancha en
        fs:0; los manejadores no se traducen) y el numero de linea de GML (+8 del nodo de 0x604a560; con -DX86_LINES se
        conserva, para medir). Solo si todas las apariciones de la casilla son `mov casilla, inmediato`."""
        self.dead = {}
        if not ABI: return
        last = {}
        for a, op, x in self.ins[:400]:
            m = re.match(r"^(e[a-z]{2}),\[(e[sb][ip])([+-])0x([0-9a-f]+)\]$", x) if op == "lea" else None
            if m: last[m.group(1)] = (m.group(2), int(m.group(3) + m.group(4), 16)); continue
            m = re.match(r"^(?:DWORD PTR )?(fs:0x0|ds:0x604a560),(e[a-z]{2})$", x) if op == "mov" else None
            if m and m.group(2) in last:
                b, o = last[m.group(2)]; o += 8
                self.dead.setdefault(f"[{b}{'+' if o >= 0 else '-'}0x{abs(o):x}]", "EH" if m.group(1) == "fs:0x0" else "LN")
            elif x[:3] in last and op not in ("cmp", "test", "push"): last.pop(x[:3], None)
        if not self.dead: return
        for a, op, x in self.ins:
            for k in [k for k in self.dead if k in x]:
                if not (op == "mov" and re.match(r"^(BYTE|DWORD) PTR " + re.escape(k) + r",(0x[0-9a-f]+|\d+)$", x)): del self.dead[k]
        self.firstline = {k: next((a for a, op, x in self.ins if k in x), None) for k in self.dead}

    def at(self, addr):
        if not hasattr(self, "idx"): self.idx = {a: i for i, (a, _, _) in enumerate(self.ins)}
        return self.idx[addr]

    def args(self, i):
        """pushes seguidos antes de la llamada i, sin otra llamada ni salto por medio"""
        n = 0
        for j in range(i - 1, max(i - 30, -1), -1):
            _, op, x = self.ins[j]
            if op == "call" or op.startswith("j") or op == "ret" or x.startswith("esp,"): break
            n += op == "push"
        return n

    def cleanup(self, i):
        """K si tras la llamada i viene `add esp, K` antes de otro push, llamada o salto; 0 si no"""
        for _, op, x in self.ins[i + 1:i + 12]:
            m = re.match(r"^esp,(0x[0-9a-f]+|\d+)$", x)
            if op == "add" and m: return int(m.group(1), 0)
            if op in ("call", "push", "pop", "ret") or op.startswith("j") or "esp" in x: break
        return 0

    def yyref(self, i):
        """La llamada i es InternalGetYYVarRef(id) (`push id; call [vtabla+4]`): (posicion del push, id)"""
        x = self.ins[i][2]; ok = re.match(r"^DWORD PTR \[e[a-z]{2}\+0x4\]$", x) is not None; push = None
        for j in range(i - 1, max(i - 7, -1), -1):
            _, op, y = self.ins[j]
            if op == "call" or op.startswith("j") or "esp" in y: break
            if push is None and op == "push":
                if not re.match(r"^(0x[0-9a-f]+|\d+)$", y) or int(y, 0) >= 0x100000: return None
                push = j
            elif op == "push": return None
            if op == "mov" and not ok and re.match(rf"^{x},DWORD PTR \[e[a-z]{{2}}\+0x4\]$", y): ok = True
            elif not ok and y.startswith(x + ","): return None
        return (push, int(self.ins[push][2], 0)) if ok and push is not None and not self.cleanup(i) else None

    def novars(self, i):
        """`mov R,[S+4]; test R,R; je/jne` antes de pedir una variable: S+4 es la tabla directa de variables, que este juego
        nunca crea (comprobado en el arnes: X86_NULL); siempre se va por yyref()."""
        m = re.match(r"^(e[a-z]{2}),DWORD PTR \[(e[a-z]{2})\+0x4\]$", self.ins[i][2])
        if not m: return False
        r, o = m.groups(); j = i + 1
        while j < min(i + 4, len(self.ins)) and self.ins[j][1] in ("mov", "lea") and not re.search(rf"\b({r}|{o}),", self.ins[j][2]): j += 1
        if j + 1 >= len(self.ins) or self.ins[j][1:] != ("test", f"{r},{r}") or self.ins[j + 1][1] not in ("je", "jne"): return False
        t = self.ins[j + 1][2]
        if not re.match(r"^0x[0-9a-f]+$", t): return False
        self.at(self.ins[0][0]); k = self.idx.get(int(t, 16)) if self.ins[j + 1][1] == "je" else j + 2
        if k is None: return False
        vt = False
        for q in range(k, min(k + 9, len(self.ins))):
            _, op, x = self.ins[q]
            if op == "mov" and re.match(rf"^e[a-z]{{2}},DWORD PTR \[{o}\]$", x): vt = True
            if op == "call": return vt and self.yyref(q) is not None
            if op == "ret" or op.startswith("j"): return False
        return False

    def swcount(self, addr, reg):
        """Numero de casos de `jmp [reg*4+tabla]`: MSVC lo precede de `cmp reg, N; ja default`.
        Sin ese limite las tablas contiguas de la misma funcion se leian juntas (2700 casos en
        lugar de 14), con codigo gigante y miles de entradas falsas entre trozos."""
        if not hasattr(self, "idx"): self.idx = {a: i for i, (a, _, _) in enumerate(self.ins)}
        i = self.idx[addr]
        for j in range(i - 1, max(i - 5, -1), -1):
            _, op, a = self.ins[j]
            m = re.match(rf"^{reg},(0x[0-9a-f]+|\d+)$", a.replace(" ", ""))
            if op == "cmp" and m: return int(m.group(1), 0) + 1
            if op == "and" and m: return int(m.group(1), 0) + 1   # and reg, mascara (memcpy de la CRT)
        return None

    # --- constantes y direcciones -------------------------------------------------
    def const(self, s, addr, nxt):
        v = int(s, 16) if s.startswith("0x") else int(s)
        v &= 0xFFFFFFFF
        reloc = any(a in self.g.pe.relocs for a in range(addr, nxt))
        # toda direccion de la imagen con reubicacion pasa por D(): tambien las de codigo (punteros
        # a funcion que se guardan o se pasan a Windows), igual que los punteros de los datos, que
        # el cargador reubica con .reloc. dispatch() resta g_delta. (Antes solo los datos: con la
        # imagen fuera de 0x400000, un puntero a funcion del codigo quedaba sin reubicar.)
        if reloc and self.g.pe.lo <= v < self.g.pe.hi:
            return f"D(0x{v:x}u)"
        return f"0x{v:x}u"

    def ea(self, s, addr, nxt):
        s = s.split("PTR")[-1].strip()
        if s.startswith("fs:"): return "FS(" + self.const(s[3:], addr, nxt) + ")"
        if s.startswith("ds:"): return self.const(s[3:], addr, nxt)
        s = re.sub(r"^[cdes]s:", "", s)
        inner = s[s.index("[") + 1:s.rindex("]")]
        terms = re.findall(r"[+-]?[^+-]+", inner)
        parts = []
        for t in terms:
            sign = "-" if t.startswith("-") else "+"
            t = t.lstrip("+-")
            if t == "eiz" or t.startswith("eiz*"): continue
            if "*" in t:
                r, k = t.split("*")
                parts.append(f"{sign}{r}*{k}u" if k != "1" else f"{sign}{r}")
            elif t in R32:
                parts.append(sign + t)
            else:
                c = self.const(t, addr, nxt)
                parts.append(sign + c)
        e = "".join(parts).lstrip("+") or "0u"
        return f"(uint32_t)({e})"

    def width(self, o, other=None):
        m = re.match(r"^(BYTE|WORD|DWORD|QWORD|XMMWORD) PTR", o)
        if m: return SIZE[m.group(1)]
        if o in R32: return 32
        if o in R16: return 16
        if o in R8L or o in R8H: return 8
        if other is not None: return self.width(other)
        return 32

    def ismem(self, o): return "[" in o or re.search(r"\b[cdefgs]s:", o) is not None

    def rd(self, o, w, addr, nxt):
        if o in R32: return o
        if o in R16: return f"({R16[o]}&0xffffu)"
        if o in R8L: return f"({R8L[o]}&0xffu)"
        if o in R8H: return f"(({R8H[o]}>>8)&0xffu)"
        if self.ismem(o): return f"LD{w}({self.ea(o, addr, nxt)})"
        return self.const(o, addr, nxt)

    def wr(self, o, v, w, addr, nxt):
        if o in R32: return f"{o} = (uint32_t)({v});"
        if o in R16: r = R16[o]; return f"{r} = ({r}&0xffff0000u)|((uint32_t)({v})&0xffffu);"
        if o in R8L: r = R8L[o]; return f"{r} = ({r}&0xffffff00u)|((uint32_t)({v})&0xffu);"
        if o in R8H: r = R8H[o]; return f"{r} = ({r}&0xffff00ffu)|(((uint32_t)({v})&0xffu)<<8);"
        if self.ismem(o): return f"ST{w}({self.ea(o, addr, nxt)}, {v});"
        raise NotImplementedError("destino " + o)

    # --- xmm ------------------------------------------------------------------------
    def x(self, o): return f"x{o[3:]}" if o.startswith("xmm") else None

    def xrd64(self, o, addr, nxt, kind="d"):
        """lee 64 bits de xmm o memoria como double (d) o uint64 (q)."""
        if o.startswith("xmm"): return f"{self.x(o)}.{kind}[0]"
        a = self.ea(o, addr, nxt)
        return f"LDD({a})" if kind == "d" else f"LD64({a})"

    def xrd128(self, o, addr, nxt):
        if o.startswith("xmm"): return self.x(o)
        return f"LDX({self.ea(o, addr, nxt)})"

    # --- x87 ------------------------------------------------------------------------
    def fmem(self, o, addr, nxt):
        """lectura de un operando de memoria x87 como double (float, double, extendido de 80 bits)."""
        e = self.ea(o, addr, nxt)
        w = self.width(o)
        if o.startswith("TBYTE"): return f"LD80({e})"
        return f"LDD({e})" if w == 64 else f"(double)LDF({e})"

    def x87(self, op, A, addr, nxt):
        """Instrucciones x87 con una pila real de 8 registros. Devuelve None si op no es x87."""
        if not op.startswith("f"): return None
        sti = lambda o: int(o[3]) if o.startswith("st(") else 0  # "st(3)" -> 3, "st" -> 0
        ismem = bool(A) and self.ismem(A[0])
        if op in ("fld", "fild", "fldz", "fld1", "fldpi", "fldl2e", "fldl2t", "fldlg2", "fldln2"):
            if op == "fild":
                w = self.width(A[0]); e = self.ea(A[0], addr, nxt)
                v = {16: f"(int16_t)LD16({e})", 32: f"(int32_t)LD32({e})", 64: f"(int64_t)LD64({e})"}[w]
                return f"FPUSH((double){v});"
            if op == "fld":
                if ismem: return f"FPUSH({self.fmem(A[0], addr, nxt)});"
                return f"FPUSH(ST({sti(A[0])}));"
            k = {"fldz": "0.0", "fld1": "1.0", "fldpi": "3.14159265358979323846", "fldl2e": "1.44269504088896340736",
                 "fldl2t": "3.32192809488736234787", "fldlg2": "0.30102999566398119521", "fldln2": "0.69314718055994530942"}[op]
            return f"FPUSH({k});"
        if op in ("fst", "fstp"):
            pop = " FPOP();" if op == "fstp" else ""
            if not A or not ismem:
                return f"ST({sti(A[0]) if A else 1}) = ST(0);{pop}"
            e = self.ea(A[0], addr, nxt); w = self.width(A[0])
            if A[0].startswith("TBYTE"): return f"ST80({e}, ST(0));{pop}"
            return (f"STD({e}, ST(0));" if w == 64 else f"STF({e}, (float)ST(0));") + pop
        if op in ("fist", "fistp", "fisttp"):
            w = self.width(A[0]); e = self.ea(A[0], addr, nxt)
            rnd = "FTRUNC" if op == "fisttp" else "FROUND"
            st = {16: f"ST16({e}, (uint32_t)(int16_t)FIST(ST(0), 16, {rnd}))",
                  32: f"ST32({e}, (uint32_t)FIST(ST(0), 32, {rnd}))",
                  64: f"ST64({e}, (uint64_t)FIST(ST(0), 64, {rnd}))"}[w]
            return st + ";" + (" FPOP();" if op != "fist" else "")
        if op in ("fadd", "fsub", "fmul", "fdiv", "fsubr", "fdivr", "faddp", "fsubp", "fmulp", "fdivp", "fsubrp", "fdivrp",
                  "fiadd", "fisub", "fimul", "fidiv", "fisubr", "fidivr"):
            if ismem or op.startswith("fi"):
                base = op[2:] if op.startswith("fi") else op[1:]
                if op.startswith("fi"):
                    w = self.width(A[0]); e = self.ea(A[0], addr, nxt)
                    m = f"(double)(int{w}_t)LD{w}({e})" if w in (16, 32) else f"(double)(int64_t)LD64({e})"
                else:
                    m = self.fmem(A[0], addr, nxt)
                ex = {"add": "ST(0) + m", "sub": "ST(0) - m", "mul": "ST(0) * m", "div": "ST(0) / m",
                      "subr": "m - ST(0)", "divr": "m / ST(0)"}[base]
                return f"{{ double m = {m}; ST(0) = {ex}; }}"
            # formas entre registros: por los bytes (objdump invierte fsub/fsubr y fdiv/fdivr aqui)
            o = self.g.pe.va2off(addr)
            b0, mr = self.g.pe.d[o], self.g.pe.d[o + 1]
            i, grp = mr & 7, (mr >> 3) & 7
            name = {0: "add", 1: "mul", 4: "sub", 5: "subr", 6: "div", 7: "divr"}.get(grp)
            if b0 == 0xD8 and name:  # st(0) = st(0) op st(i)
                ex = {"add": "a + b", "mul": "a * b", "sub": "a - b", "subr": "b - a", "div": "a / b", "divr": "b / a"}[name]
                return f"{{ double a = ST(0), b = ST({i}); ST(0) = {ex}; }}"
            if b0 in (0xDC, 0xDE) and name:  # st(i) = st(i) op st(0); DE: y pop
                # Intel: DC E0+i = FSUBR st(i),st(0) -> st(i) = st(0) - st(i); DC E8+i = FSUB -> st(i) - st(0)
                ex = {"add": "a + b", "mul": "a * b", "sub": "a - b", "subr": "b - a", "div": "a / b", "divr": "b / a"}[name]  # name sale del campo de D8: en DC/DE el 4 (E0) es st(0) - st(i) y el 5 (E8), st(i) - st(0)
                return f"{{ double a = ST(0), b = ST({i}); ST({i}) = {ex}; }}" + (" FPOP();" if b0 == 0xDE else "")
            raise NotImplementedError(op)
        if op == "fxch":
            i = sti(A[0]) if A else 1
            return f"{{ double t = ST(0); ST(0) = ST({i}); ST({i}) = t; }}"
        if op == "fchs": return "ST(0) = -ST(0);"
        if op == "fabs": return "ST(0) = __builtin_fabs(ST(0));"
        if op == "fsqrt": return "ST(0) = __builtin_sqrt(ST(0));"
        if op == "frndint": return "ST(0) = FRND(ST(0));"
        if op == "fscale": return "ST(0) = __builtin_ldexp(ST(0), (int)__builtin_trunc(ST(1)));"
        if op in ("fprem", "fprem1"):
            f = "__builtin_fmod" if op == "fprem" else "__builtin_remainder"
            return f"ST(0) = {f}(ST(0), ST(1)); g_fsw &= ~0x400u;"
        if op == "f2xm1": return "ST(0) = __builtin_exp2(ST(0)) - 1.0;"
        if op == "fyl2x": return "{ double v = ST(1) * __builtin_log2(ST(0)); FPOP(); ST(0) = v; }"
        if op == "fyl2xp1": return "{ double v = ST(1) * __builtin_log2(ST(0) + 1.0); FPOP(); ST(0) = v; }"
        if op == "fpatan": return "{ double v = __builtin_atan2(ST(1), ST(0)); FPOP(); ST(0) = v; }"
        if op == "fsin": return "ST(0) = __builtin_sin(ST(0)); g_fsw &= ~0x400u;"
        if op == "fcos": return "ST(0) = __builtin_cos(ST(0)); g_fsw &= ~0x400u;"
        if op == "fptan": return "ST(0) = __builtin_tan(ST(0)); FPUSH(1.0); g_fsw &= ~0x400u;"
        if op in ("fcom", "fcomp", "fcompp", "fucom", "fucomp", "fucompp", "ficom", "ficomp", "ftst"):
            if op == "ftst": b = "0.0"
            elif op.startswith("fi"):
                w = self.width(A[0]); b = f"(double)(int{w}_t)LD{w}({self.ea(A[0], addr, nxt)})"
            elif ismem: b = self.fmem(A[0], addr, nxt)
            else: b = f"ST({sti(A[0]) if A else 1})"
            pops = 2 if op.endswith("pp") else 1 if op.endswith("p") else 0
            return f"FCOM(ST(0), {b});" + " FPOP();" * pops
        if op in ("fcomi", "fcomip", "fucomi", "fucomip"):
            i = sti(A[1]) if len(A) > 1 else 1
            return (f"{{ double a = ST(0), b = ST({i}); int u = a != a || b != b; zf = u || a == b; pf = u; "
                    f"cf = u || a < b; of = 0; sf = 0; }}" + (" FPOP();" if op.endswith("p") else ""))
        if op == "fxam":  # C3 C2 C0 = clase, C1 = signo
            return ("{ double v = ST(0); uint32_t c = v != v ? 0x0100u : __builtin_isinf(v) ? 0x0500u : v == 0 ? 0x4000u : "
                    "__builtin_fabs(v) < 2.2250738585072014e-308 ? 0x4400u : 0x0400u; "
                    "if (__builtin_signbit(v)) c |= 0x200u; g_fsw = (g_fsw & ~0x4700u) | c; }")
        if op in ("fnstsw", "fstsw"):
            sw = "((g_fsw & ~0x3800u) | (g_ftop << 11))"
            if A and A[0] == "ax": return f"eax = (eax & 0xffff0000u) | {sw};"
            return f"ST16({self.ea(A[0], addr, nxt)}, {sw});"
        if op in ("fnstenv", "fstenv"):  # entorno de 28 bytes: control, estado, etiquetas (todas vacias)
            e = self.ea(A[0], addr, nxt)
            return (f"{{ uint32_t p = {e}; memset(P(p), 0, 28); ST16(p, g_fpucw); "
                    f"ST16(p + 4, (g_fsw & ~0x3800u) | (g_ftop << 11)); ST16(p + 8, 0xffffu); g_fpucw |= 0x3fu; }}")
        if op == "fldenv":
            e = self.ea(A[0], addr, nxt)
            return (f"{{ uint32_t p = {e}, sw = LD16(p + 4); g_fpucw = LD16(p); "
                    f"g_fsw = sw & ~0x3800u; g_ftop = (sw >> 11) & 7u; }}")
        if op in ("ffree", "ffreep"): return ";"
        if op == "fincstp": return "g_ftop = (g_ftop + 1u) & 7u;"
        if op == "fdecstp": return "g_ftop = (g_ftop - 1u) & 7u;"
        return None

    # --- una instruccion -----------------------------------------------------------
    def tr(self, addr, op, a, nxt):
        A = [s.strip() for s in re.split(r",(?![^\[]*\])", a)] if a else []
        g = self.g
        if op in ("nop", "data16", "fnop", "fwait", "fnclex", "fclex") or op.startswith("nop"):
            return ";"  # fnclex: las excepciones del x87 no se modelan
        if op in ("fninit", "finit"): return "g_fpucw = 0x37Fu;"
        if op == "xchg":
            if len(A) != 2 or A[0] == A[1]: return ";"  # xchg ax,ax y similares: nop
            w = self.width(A[0], A[1])
            body = (f"{{ uint32_t t0 = {self.rd(A[0], w, addr, nxt)}, t1 = {self.rd(A[1], w, addr, nxt)}; "
                    f"{self.wr(A[0], 't1', w, addr, nxt)} {self.wr(A[1], 't0', w, addr, nxt)} }}")
            # con memoria, xchg es atomico (cerrojos)
            return f"{{ X86_ATOMIC_BEGIN(); {body} X86_ATOMIC_END(); }}" if self.ismem(A[0]) or self.ismem(A[1]) else body
        if op == "lock":  # lock <instr>: la instruccion de dentro, bajo el cerrojo global
            iop, _, iargs = a.partition(" ")
            return f"{{ X86_ATOMIC_BEGIN(); {self.tr(addr, iop, iargs.strip(), nxt)} X86_ATOMIC_END(); }}"
        if op == "xadd" and len(A) == 2 and A[1] in R32 and self.width(A[0], A[1]) == 32:
            # xadd dst, src: t = dst; dst = dst + src; src = t (flags como add)
            a_ = self.rd(A[0], 32, addr, nxt)
            return (f"{{ uint32_t a = {a_}, b = {A[1]}, r; uint64_t t = (uint64_t)a + b; r = (uint32_t)t; "
                    f"cf = (t >> 32) & 1; of = (((a^r)&(b^r)) >> 31) & 1; zf = r == 0; sf = r >> 31; pf = PF(r); "
                    f"{self.wr(A[0], 'r', 32, addr, nxt)} {A[1]} = a; }}")
        if op == "stmxcsr": return f"ST32({self.ea(A[0], addr, nxt)}, g_mxcsr);"
        if op == "ldmxcsr": return f"g_mxcsr = LD32({self.ea(A[0], addr, nxt)});"
        if op == "sahf":
            return "{ uint32_t h = (eax >> 8) & 0xffu; sf = (h >> 7) & 1; zf = (h >> 6) & 1; pf = (h >> 2) & 1; cf = h & 1; }"
        if op == "bsf" and len(A) == 2 and A[0] in R32:
            s_ = self.rd(A[1], 32, addr, nxt)
            return f"{{ uint32_t s = {s_}; if (s) {{ {A[0]} = (uint32_t)__builtin_ctz(s); zf = 0; }} else {{ zf = 1; }} }}"
        if op == "bsr" and len(A) == 2 and A[0] in R32:
            s_ = self.rd(A[1], 32, addr, nxt)
            return f"{{ uint32_t s = {s_}; if (s) {{ {A[0]} = 31u - (uint32_t)__builtin_clz(s); zf = 0; }} else {{ zf = 1; }} }}"
        if op == "int3": return "TRAP(0x%x);" % addr
        if op == "cpuid": return "CPUID(&eax, &ebx, &ecx, &edx);"  # CPU fija (x86rt.h)
        m = re.match(r"^BYTE PTR \[(e[a-z]{2})\+0x([0-9a-f]+)\]$", A[1]) if op == "movzx" and len(A) == 2 else None
        if m and g.pe.intext(int(m.group(2), 16)):
            # switch de dos niveles: tabla de bytes (kind -> caso) dentro de .text. El .text no se
            # carga en la Vita: se copia como constante. Tamano: el `cmp reg, N` previo.
            reg, tb = m.group(1), int(m.group(2), 16)
            n = self.swcount(addr, reg)
            if n is None or n > 4096: raise NotImplementedError(f"tabla de bytes sin limite en {addr:x}")
            o = g.pe.va2off(tb)
            vals = ", ".join(str(b) for b in g.pe.d[o:o + n])
            return (f"{{ static const uint8_t t[{n}] = {{{vals}}}; uint32_t i = {reg}; "
                    f"if (i >= {n}u) TRAP(0x{addr:x}); {self.wr(A[0], 't[i]', 32, addr, nxt)} }}")
        if op == "mov" and self.gml and ABI and A[0] in R32 and A[1].endswith("+0x4]") and self.novars(self.at(addr)):
            return f"{A[0]} = X86_NULL({self.rd(A[1], 32, addr, nxt)}, 0x{addr:x}u);"
        if op == "mov" and self.dead and "[" in A[0]:
            k = A[0][A[0].index("["):]
            if k in self.dead:
                if self.dead[k] == "EH": return ";"
                if addr != self.firstline[k]: return f"X86_LN({self.ea(A[0], addr, nxt)}, {int(A[1], 0)}u);"
        if op == "mov" or op == "movzx" or op == "movsx":
            w = self.width(A[0], A[1])
            ws = self.width(A[1]) if op != "mov" else w
            v = self.rd(A[1], ws, addr, nxt)
            if op == "movsx": v = f"(uint32_t)(int32_t)(int{ws}_t){v}"
            return self.wr(A[0], v, w, addr, nxt)
        if op == "lea": return f"{A[0]} = {self.ea(A[1], addr, nxt)};"
        if op == "push" and self.gml and ABI and re.match(r"^(0x[0-9a-f]+|\d+)$", a):  # el id que se lleva yyref()
            i = self.at(addr)
            for j in range(i + 1, min(i + 7, len(self.ins))):
                if self.ins[j][1] == "call" and not self.ins[j][2].startswith("0x"):
                    r = self.yyref(j) if self.args(j) else None
                    if r and r[0] == i and not (self.cleanup(j) == 4 * self.args(j)): return ";"
                if self.ins[j][1] in ("call", "push") or self.ins[j][1].startswith("j"): break
        if op == "push":
            return f"{{ uint32_t v = {self.rd(A[0], 32, addr, nxt)}; esp -= 4; ST32(esp, v); }}"
        if op == "pop":
            return f"{{ uint32_t v = LD32(esp); esp += 4; {self.wr(A[0], 'v', 32, addr, nxt)} }}"
        if op in ("add", "sub", "cmp", "adc", "sbb", "and", "or", "xor", "test"):
            w = self.width(A[0], A[1])
            m, sb = ("0xffffffffu", 31) if w == 32 else ((f"0x{(1 << w) - 1:x}u"), w - 1)
            a_, b_ = self.rd(A[0], w, addr, nxt), self.rd(A[1], w, addr, nxt)
            if op in ("xor", "sub") and A[0] == A[1] and A[0] in R32:
                return f"{A[0]} = 0; zf = 1; sf = 0; cf = 0; of = 0; pf = 1;"
            body = f"uint32_t a = {a_}, b = {b_}, r; "
            if op in ("add", "adc"):
                c = " + cf" if op == "adc" else ""
                body += (f"uint64_t t = (uint64_t)a + b{c}; r = (uint32_t)t & {m}; "
                         f"cf = (t >> {w}) & 1; of = (((a^r)&(b^r)) >> {sb}) & 1; ")
            elif op in ("sub", "cmp", "sbb"):
                c = " - cf" if op == "sbb" else ""
                body += (f"uint64_t t = (uint64_t)a - b{c}; r = (uint32_t)t & {m}; "
                         f"cf = (t >> 63) & 1; of = (((a^b)&(a^r)) >> {sb}) & 1; ")
            else:
                c = {"and": "&", "test": "&", "or": "|", "xor": "^"}[op]
                body += f"r = a {c} b; cf = 0; of = 0; "
            body += f"zf = r == 0; sf = (r >> {sb}) & 1; pf = PF(r); "
            if op not in ("cmp", "test"): body += self.wr(A[0], "r", w, addr, nxt)
            return "{ " + body + " }"
        if op in ("inc", "dec", "neg", "not"):
            w = self.width(A[0])
            m, sb = ("0xffffffffu", 31) if w == 32 else ((f"0x{(1 << w) - 1:x}u"), w - 1)
            a_ = self.rd(A[0], w, addr, nxt)
            if op == "not": return self.wr(A[0], f"~{a_}", w, addr, nxt)
            e = {"inc": "a + 1", "dec": "a - 1", "neg": "0u - a"}[op]
            of = {"inc": f"r == (1u << {sb})", "dec": f"a == (1u << {sb})", "neg": f"a == (1u << {sb})"}[op]
            extra = "cf = a != 0; " if op == "neg" else ""
            return (f"{{ uint32_t a = {a_}, r = ({e}) & {m}; {extra}of = {of}; zf = r == 0; "
                    f"sf = (r >> {sb}) & 1; pf = PF(r); {self.wr(A[0], 'r', w, addr, nxt)} }}")
        if op in ("shl", "shr", "sar", "sal"):
            w = self.width(A[0])
            n = A[1] if len(A) > 1 else "1"
            cnt = "(ecx&31u)" if n == "cl" else f"({int(n, 0) & 31}u)"
            a_ = self.rd(A[0], w, addr, nxt)
            m = "0xffffffffu" if w == 32 else f"0x{(1 << w) - 1:x}u"
            sx = "(int32_t)a" if w == 32 else f"(int32_t)(int{w}_t)a"
            e = {"shl": "a << n", "sal": "a << n", "shr": "a >> n", "sar": f"(uint32_t)({sx} >> n)"}[op]
            c = {"shl": f"(a >> ({w} - n)) & 1", "sal": f"(a >> ({w} - n)) & 1",
                 "shr": "(a >> (n - 1)) & 1", "sar": f"((uint32_t)({sx} >> (n - 1))) & 1"}[op]
            return (f"{{ uint32_t a = {a_}, n = {cnt}; if (n) {{ uint32_t r = ({e}) & {m}; cf = {c}; zf = r == 0; "
                    f"sf = (r >> {w - 1}) & 1; pf = PF(r); {self.wr(A[0], 'r', w, addr, nxt)} }} }}")
        if op in ("rol", "ror") and self.width(A[0]) == 32:
            n = A[1] if len(A) > 1 else "1"
            cnt = "(ecx&31u)" if n == "cl" else f"({int(n, 0) & 31}u)"
            a_ = self.rd(A[0], 32, addr, nxt)
            e = "(a << n) | (a >> ((32 - n) & 31))" if op == "rol" else "(a >> n) | (a << ((32 - n) & 31))"
            c = "r & 1" if op == "rol" else "r >> 31"
            return (f"{{ uint32_t a = {a_}, n = {cnt}; if (n) {{ uint32_t r = {e}; cf = {c}; "
                    f"{self.wr(A[0], 'r', 32, addr, nxt)} }} }}")
        if op in ("rol", "ror") and self.width(A[0]) in (8, 16):
            # 8/16 bits (clasificacion de x87 en la CRT: shl ch,1; sar ch,1; rol ch,1): el contador se
            # enmascara a 5 bits y se rota modulo el ancho; cf solo cambia si el contador no es 0
            w = self.width(A[0]); m = (1 << w) - 1
            n = A[1] if len(A) > 1 else "1"
            cnt = "(ecx&31u)" if n == "cl" else f"({int(n, 0) & 31}u)"
            a_ = self.rd(A[0], w, addr, nxt)
            e = f"((a << k) | (a >> (({w} - k) % {w}))) & {m}u" if op == "rol" else f"((a >> k) | (a << (({w} - k) % {w}))) & {m}u"
            c = "r & 1" if op == "rol" else f"r >> {w - 1}"
            return (f"{{ uint32_t a = ({a_}) & {m}u, n = {cnt}; if (n) {{ uint32_t k = n % {w}; uint32_t r = {e}; "
                    f"cf = {c}; {self.wr(A[0], 'r', w, addr, nxt)} }} }}")
        if op == "xlat":  # al = [ebx + al]
            return "eax = (eax & ~0xffu) | LD8(ebx + (eax & 0xffu));"
        if op in ("bt", "bts", "btr", "btc") and A[0] in R32:
            b = self.rd(A[1], 32, addr, nxt)
            e = {"bt": "", "bts": "a | (1u << n)", "btr": "a & ~(1u << n)", "btc": "a ^ (1u << n)"}[op]
            w_ = f" {A[0]} = {e};" if e else ""
            return f"{{ uint32_t a = {A[0]}, n = ({b}) & 31u; cf = (a >> n) & 1;{w_} }}"
        if op in ("bt", "bts", "btr", "btc") and len(A) == 2 and self.ismem(A[0]) and self.width(A[0]) == 32:
            # bt con memoria: inmediato (bit 0..31 de la palabra) o registro (cadena de bits: la
            # palabra es ea + 4*(n>>5), con signo, y el bit n & 31)
            ea = self.ea(A[0], addr, nxt)
            if A[1] in R32: p = f"(uint32_t)({ea} + (uint32_t)(((int32_t){A[1]} >> 5) * 4))"; nb = f"({A[1]} & 31u)"
            else: p = ea; nb = f"({int(A[1], 0) & 31}u)"
            e = {"bt": "", "bts": "a | (1u << n)", "btr": "a & ~(1u << n)", "btc": "a ^ (1u << n)"}[op]
            w_ = f" ST32(p, {e});" if e else ""
            return f"{{ uint32_t p = {p}, a = LD32(p), n = {nb}; cf = (a >> n) & 1;{w_} }}"
        if op in ("mul", "imul", "div", "idiv") and len(A) == 1 and self.width(A[0]) == 32:
            s = self.rd(A[0], 32, addr, nxt)
            if op == "mul":
                return (f"{{ uint64_t p = (uint64_t)eax * {s}; eax = (uint32_t)p; edx = (uint32_t)(p >> 32); "
                        f"cf = of = edx != 0; }}")
            if op == "imul":
                return (f"{{ int64_t p = (int64_t)(int32_t)eax * (int32_t){s}; eax = (uint32_t)p; "
                        f"edx = (uint32_t)((uint64_t)p >> 32); cf = of = p != (int32_t)p; }}")
            if op == "div":
                return (f"{{ uint32_t d = {s}; uint64_t n = ((uint64_t)edx << 32) | eax; if (!d || n / d > 0xffffffffull) "
                        f"TRAP(0x{addr:x}); eax = (uint32_t)(n / d); edx = (uint32_t)(n % d); }}")
            return (f"{{ int32_t d = (int32_t){s}; int64_t n = (int64_t)(((uint64_t)edx << 32) | eax); "
                    f"if (!d || (n == INT64_MIN && d == -1)) TRAP(0x{addr:x}); int64_t q = n / d; "
                    f"if (q != (int32_t)q) TRAP(0x{addr:x}); eax = (uint32_t)q; edx = (uint32_t)(n % d); }}")
        if op == "leave": return "esp = ebp; ebp = LD32(esp); esp += 4;"
        if op == "cwde": return "eax = (uint32_t)(int32_t)(int16_t)eax;"
        if op == "cbw": return "eax = (eax & 0xffff0000u) | (uint16_t)(int16_t)(int8_t)eax;"
        # cadenas (DF = 0: MSVC no usa std)
        if op in ("rep", "repz", "repe", "stos", "movs") and (op != "rep" or a.split(" ")[0] in ("stos", "movs")):
            body = a if op.startswith("rep") else op + " " + a
            sop = body.split(" ")[0]
            w = 8 if "BYTE" in body else 16 if "WORD PTR" in body and "DWORD" not in body else 32
            k = w // 8
            if sop == "stos":
                one = {8: f"ST8(edi, eax);", 16: f"ST16(edi, eax);", 32: f"ST32(edi, eax);"}[w] + f" edi += {k};"
            elif sop == "movs":
                one = {8: "ST8(edi, LD8(esi));", 16: "ST16(edi, LD16(esi));", 32: "ST32(edi, LD32(esi));"}[w] + \
                    f" edi += {k}; esi += {k};"
            else:
                raise NotImplementedError(op + " " + a)
            if op.startswith("rep"): return f"while (ecx) {{ {one} ecx--; }}"
            return one
        if op == "imul" and len(A) >= 2:
            s1, s2 = (A[0], A[1]) if len(A) == 2 else (A[1], A[2])
            return (f"{{ int64_t p = (int64_t)(int32_t){self.rd(s1, 32, addr, nxt)} * "
                    f"(int32_t){self.rd(s2, 32, addr, nxt)}; cf = of = p != (int32_t)p; "
                    f"{self.wr(A[0], '(uint32_t)p', 32, addr, nxt)} }}")
        if op == "cdq": return "edx = (uint32_t)((int32_t)eax >> 31);"
        if op.startswith("set") and "j" + op[3:] in CC:
            return self.wr(A[0], CC["j" + op[3:]], 8, addr, nxt)
        if op.startswith("cmov") and "j" + op[4:] in CC:
            return f"if ({CC['j' + op[4:]]}) {self.wr(A[0], self.rd(A[1], 32, addr, nxt), 32, addr, nxt)}"
        # control de flujo
        if op in CC or op == "jmp":
            t = A[0]
            if re.match(r"^0x[0-9a-f]+$", t):
                tv = int(t, 16)
                cond = "" if op == "jmp" else f"if ({CC[op]}) "
                if self.lo <= tv < self.hi:
                    if not hasattr(self, "addrs"): self.addrs = {x for x, _, _ in self.ins}
                    if tv not in self.addrs:  # salto a mitad de una instruccion (CRT): no hay etiqueta
                        raise NotImplementedError(f"salto a mitad de instruccion {tv:x}")
                    self.labels.add(tv)
                    return f"{cond}goto L{tv:x};"
                return f"{cond}{{ {g.callexpr(tv, tail=True)} }}"
            m = re.match(r"^DWORD PTR \[(e[a-z]{2})\*4\+0x([0-9a-f]+)\]$", t)
            if op == "jmp" and m:
                tbl, cases = int(m.group(2), 16), []
                n = self.swcount(addr, m.group(1))
                while n is None or len(cases) < n:
                    v = g.pe.u32(tbl + 4 * len(cases))
                    if v is None or len(cases) > 4096: break
                    if not (self.lo <= v < self.hi):
                        # con limite conocido, un caso puede ir a otra funcion traducida (los finales
                        # del memcpy de la CRT quedan detras de su tabla): llamada de cola
                        if n is not None and g.pe.intext(v) and v in g.entries: cases.append(v); continue
                        break
                    cases.append(v)
                    self.labels.add(v)
                if not hasattr(self, "addrs"): self.addrs = {x for x, _, _ in self.ins}
                # un caso a mitad de instruccion (desensamblado sin corregir): trampa, no etiqueta inexistente
                for v in cases:
                    if self.lo <= v < self.hi and v not in self.addrs: self.labels.discard(v)
                self.swtargets[addr] = [v for v in cases if self.lo <= v < self.hi and v in self.addrs]
                sw = " ".join(f"case {i}: goto L{v:x};" if self.lo <= v < self.hi and v in self.addrs else
                              f"case {i}: TRAP(0x{v:x});" if self.lo <= v < self.hi else
                              f"case {i}: {{ X86_PUT_REGS(); {g.callexpr(v, tail=True)} }}"
                              for i, v in enumerate(cases))
                return f"switch ({m.group(1)}) {{ {sw} default: TRAP(0x{addr:x}); }}"
            tgt = self.rd(t, 32, addr, nxt)
            return f"{{ uint32_t t = {tgt}; esp += 0; g_esp = esp; return dispatch(t)(esp, ecx, edx); }}"
        if op == "call":
            t = A[0]; i = self.at(addr); cx, dx = "ecx", "edx"; pop = None
            direct = re.match(r"^0x[0-9a-f]+$", t)
            if direct and int(t, 16) in ABI:
                pop, use, _ = ABI[int(t, 16)]
                if not use & 1: cx = "U_"
                if not use & 2: dx = "U_"
            if self.gml and ABI:  # codigo de clang: convenio normal (edx nunca; ecx solo con thiscall, que limpia su pila)
                dx = "U_"; n = self.args(i); k = self.cleanup(i)
                if not direct and n:
                    if k == 4 * n: pop = 0
                    elif self.yyref(i): return (f"{{ eax = yyref({self.rd(t, 32, addr, nxt)}, ecx, 0x{self.yyref(i)[1]:x}u, esp); }}")
                if pop == 0 and k and k == 4 * n: cx = "U_"
            if direct: return g.callexpr(int(t, 16), False, pop, cx, dx)
            return (f"{{ uint32_t t = {self.rd(t, 32, addr, nxt)}; esp -= 4; uint64_t r = "
                    f"dispatch(t)(esp, {cx}, {dx}); eax = (uint32_t)r; edx = (uint32_t)(r >> 32); {ESP(pop, addr)} }}")
        if op == "ret":
            n = int(A[0], 0) if A else 0
            fe = "g_ebp = ebp; " if self.start in FRAME_HELPERS else ""
            if self.start in XMM_OUT: fe += "g_xmm[0] = x0; "
            if self.start in REGS_OUT: fe += "X86_PUT_REGS(); g_r[10] = ecx; "  # resto de __aulldvrm en ebx:ecx
            if self.start in LOGRET:  # depuracion: eax al volver
                fe += (f"{{ extern void h2_logret(uint32_t, uint32_t, uint32_t); "
                       f"h2_logret(0x{self.start:x}u, 0x{addr:x}u, eax); }} ")
            return f"{fe}esp += {4 + n}; g_esp = esp; return eax | ((uint64_t)edx << 32);"
        # x87: pila de 8 registros (x86rt.h: g_fpr, g_ftop; ST(i); FPUSH/FPOP). double, no 80 bits.
        r87 = self.x87(op, A, addr, nxt)
        if r87 is not None: return r87
        if op in ("fnstcw", "fstcw"): return f"ST16({self.ea(A[0], addr, nxt)}, g_fpucw);"
        if op == "fldcw": return f"g_fpucw = LD16({self.ea(A[0], addr, nxt)});"
        if op in ("shld", "shrd") and len(A) == 3 and (A[0] in R32 or (self.ismem(A[0]) and self.width(A[0]) == 32)):
            # registro o memoria de 32 bits como destino
            n = A[2]
            cnt = "(ecx&31u)" if n == "cl" else f"({int(n, 0) & 31}u)"
            s = self.rd(A[1], 32, addr, nxt)
            d_ = self.rd(A[0], 32, addr, nxt)
            if op == "shld":
                e, c = "(d << n) | (s >> (32 - n))", "(d >> (32 - n)) & 1"
            else:
                e, c = "(d >> n) | (s << (32 - n))", "(d >> (n - 1)) & 1"
            return (f"{{ uint32_t d = {d_}, s = {s}, n = {cnt}; if (n) {{ uint32_t r = {e}; cf = {c}; "
                    f"zf = r == 0; sf = r >> 31; pf = PF(r); {self.wr(A[0], 'r', 32, addr, nxt)} }} }}")
        if op in ("rcr", "rcl") and len(A) >= 1 and self.width(A[0]) == 32:
            # rotacion de 33 bits a traves de cf (n mod 33)
            n = A[1] if len(A) > 1 else "1"
            cnt = "(ecx & 31u)" if n == "cl" else f"({int(n, 0) & 31}u)"
            d_ = self.rd(A[0], 32, addr, nxt)
            if op == "rcl":
                body = "uint64_t v = ((uint64_t)cf << 32) | d; v = ((v << n) | (v >> (33 - n))) & 0x1ffffffffull;"
            else:
                body = "uint64_t v = ((uint64_t)cf << 32) | d; v = ((v >> n) | (v << (33 - n))) & 0x1ffffffffull;"
            return (f"{{ uint32_t d = {d_}, n = {cnt} % 33u; if (n) {{ {body} uint32_t r = (uint32_t)v; cf = (uint32_t)(v >> 32); "
                    f"{self.wr(A[0], 'r', 32, addr, nxt)} }} }}")
        if op == "cld": return ";"  # DF = 0 (el traductor solo hace las cadenas hacia delante)
        if op == "stc": return "cf = 1;"
        if op == "clc": return "cf = 0;"
        if op == "cmc": return "cf ^= 1;"
        if op in ("psrad", "psraw") and len(A) == 2 and A[0].startswith("xmm") and not A[1].startswith("xmm"):
            dx = self.x(A[0]); k = int(A[1], 0)
            if op == "psrad":
                k = min(k, 31)
                return f"for (int i = 0; i < 4; i++) {dx}.u[i] = (uint32_t)((int32_t){dx}.u[i] >> {k});"
            k = min(k, 15)
            return (f"{{ uint16_t *w16 = (uint16_t *)&{dx}; for (int i = 0; i < 8; i++) "
                    f"w16[i] = (uint16_t)((int16_t)w16[i] >> {k}); }}")
        if op in ("psrad", "psraw") and len(A) == 2 and A[0].startswith("xmm"):
            # contador en los 64 bits bajos de un xmm o en memoria; por encima del ancho rellena con el signo
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0])
            if op == "psrad":
                return (f"{{ uint64_t n = ({s}).q[0]; int k = n > 31 ? 31 : (int)n; for (int i = 0; i < 4; i++) "
                        f"{dx}.u[i] = (uint32_t)((int32_t){dx}.u[i] >> k); }}")
            return (f"{{ uint64_t n = ({s}).q[0]; int k = n > 15 ? 15 : (int)n; for (int i = 0; i < 8; i++) "
                    f"{dx}.w[i] = (uint16_t)((int16_t){dx}.w[i] >> k); }}")
        m_mm = re.match(r"^p(max|min)(sw|ub|sd|ud|uw|sb)$", op)
        if m_mm and len(A) == 2 and A[0].startswith("xmm"):
            # maximo/minimo elemento a elemento (SSE2: pmaxsw/pminsw/pmaxub/pminub; SSE4.1: el resto)
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0])
            t, n, lane = {"sw": ("int16_t", 8, "w"), "uw": ("uint16_t", 8, "w"), "sd": ("int32_t", 4, "u"),
                          "ud": ("uint32_t", 4, "u"), "ub": ("uint8_t", 16, "b"), "sb": ("int8_t", 16, "b")}[m_mm.group(2)]
            c = ">" if m_mm.group(1) == "max" else "<"
            return (f"{{ X128 s = {s}; for (int i = 0; i < {n}; i++) "
                    f"if (({t})s.{lane}[i] {c} ({t}){dx}.{lane}[i]) {dx}.{lane}[i] = s.{lane}[i]; }}")
        if op == "pmulld" and len(A) == 2 and A[0].startswith("xmm"):  # SSE4.1: 32x32 -> 32 bajos
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0])
            return f"{{ X128 s = {s}; for (int i = 0; i < 4; i++) {dx}.u[i] *= s.u[i]; }}"
        if op in ("pmovzxwd", "pmovsxwd") and len(A) == 2 and A[0].startswith("xmm"):  # SSE4.1
            s = self.x(A[1]) if A[1].startswith("xmm") else f"LDX({self.ea(A[1], addr, nxt)})"
            t = "int16_t" if op == "pmovsxwd" else "uint16_t"
            return (f"{{ X128 s = {s}; for (int i = 0; i < 4; i++) "
                    f"{self.x(A[0])}.u[i] = (uint32_t)(int32_t)({t})s.w[i]; }}")
        if op == "palignr" and len(A) == 3 and A[0].startswith("xmm"):  # SSSE3: (dst:src) >> imm bytes
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0]); k = int(A[2], 0)
            return (f"{{ X128 s = {s}, d = {dx}; uint8_t t[32]; memcpy(t, &s, 16); memcpy(t + 16, &d, 16); "
                    f"for (int i = 0; i < 16; i++) {dx}.b[i] = i + {k} < 32 ? t[i + {k}] : 0; }}")
        if op == "shufpd" and len(A) == 3 and A[0].startswith("xmm"):
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0]); k = int(A[2], 0)
            return f"{{ X128 d = {dx}, s = {s}; {dx}.q[0] = d.q[{k & 1}]; {dx}.q[1] = s.q[{(k >> 1) & 1}]; }}"
        # SSE
        d0 = self.x(A[0]) if A else None
        if op in ("movsd", "movq") and len(A) == 2:
            if d0:
                if A[1].startswith("xmm"):
                    return (f"{d0}.q[0] = {self.x(A[1])}.q[0];" if op == "movsd"
                            else f"{d0}.q[0] = {self.x(A[1])}.q[0]; {d0}.q[1] = 0;")
                return f"{d0}.q[0] = {self.xrd64(A[1], addr, nxt, 'q')}; {d0}.q[1] = 0;"
            return f"ST64({self.ea(A[0], addr, nxt)}, {self.x(A[1])}.q[0]);"
        if op in ("movlpd", "movlps"):
            if d0: return f"{d0}.q[0] = {self.xrd64(A[1], addr, nxt, 'q')};"
            return f"ST64({self.ea(A[0], addr, nxt)}, {self.x(A[1])}.q[0]);"
        if op == "movss":
            if d0:
                if A[1].startswith("xmm"): return f"{d0}.f[0] = {self.x(A[1])}.f[0];"
                return f"{d0}.u[0] = LD32({self.ea(A[1], addr, nxt)}); {d0}.u[1] = {d0}.u[2] = {d0}.u[3] = 0;"
            return f"ST32({self.ea(A[0], addr, nxt)}, {self.x(A[1])}.u[0]);"
        if op == "movd":
            if d0: return f"{d0}.u[0] = {self.rd(A[1], 32, addr, nxt)}; {d0}.u[1] = {d0}.u[2] = {d0}.u[3] = 0;"
            return self.wr(A[0], f"{self.x(A[1])}.u[0]", 32, addr, nxt)
        if op in ("movapd", "movaps", "movdqa", "movdqu", "movups", "movupd"):
            if d0: return f"{d0} = {self.xrd128(A[1], addr, nxt)};"
            return f"STX({self.ea(A[0], addr, nxt)}, {self.x(A[1])});"
        if op in ("addsd", "subsd", "mulsd", "divsd", "minsd", "maxsd"):
            s = self.xrd64(A[1], addr, nxt)
            if op in ("minsd", "maxsd"):
                c = "<" if op == "minsd" else ">"
                return f"{{ double b = {s}; {d0}.d[0] = ({d0}.d[0] {c} b) ? {d0}.d[0] : b; }}"
            c = {"addsd": "+", "subsd": "-", "mulsd": "*", "divsd": "/"}[op]
            return f"{d0}.d[0] = {d0}.d[0] {c} {s};"
        if op in ("addss", "subss", "mulss", "divss"):
            c = {"addss": "+", "subss": "-", "mulss": "*", "divss": "/"}[op]
            s = f"{self.x(A[1])}.f[0]" if A[1].startswith("xmm") else f"LDF({self.ea(A[1], addr, nxt)})"
            return f"{d0}.f[0] = {d0}.f[0] {c} {s};"
        if op in ("xorpd", "xorps", "pxor", "andpd", "andps", "pand", "orpd", "orps", "por",
                  "andnpd", "andnps", "pandn"):
            if op in ("xorpd", "xorps", "pxor") and A[0] == A[1]:
                return f"{d0}.q[0] = 0; {d0}.q[1] = 0;"
            s = self.xrd128(A[1], addr, nxt)
            c = "^" if "xor" in op else "&" if "and" in op else "|"
            n = "~" if "andn" in op else ""
            return (f"{{ X128 s = {s}; {d0}.q[0] = ({n}{d0}.q[0]) {c} s.q[0]; "
                    f"{d0}.q[1] = ({n}{d0}.q[1]) {c} s.q[1]; }}")
        if op in ("ucomisd", "comisd"):
            s = self.xrd64(A[1], addr, nxt)
            return (f"{{ double a = {d0}.d[0], b = {s}; int u = (a != a) || (b != b); "
                    f"zf = u || a == b; cf = u || a < b; pf = u; sf = 0; of = 0; }}")
        if op in ("ucomiss", "comiss"):
            s = f"{self.x(A[1])}.f[0]" if A[1].startswith("xmm") else f"LDF({self.ea(A[1], addr, nxt)})"
            return (f"{{ float a = {d0}.f[0], b = {s}; int u = (a != a) || (b != b); "
                    f"zf = u || a == b; cf = u || a < b; pf = u; sf = 0; of = 0; }}")
        m = re.match(r"^cmp(eq|lt|le|unord|neq|nlt|nle|ord)sd$", op)
        if m:
            s = self.xrd64(A[1], addr, nxt)
            e = {"eq": "a == b", "lt": "a < b", "le": "a <= b", "unord": "a != a || b != b",
                 "neq": "!(a == b)", "nlt": "!(a < b)", "nle": "!(a <= b)", "ord": "a == a && b == b"}[m.group(1)]
            return f"{{ double a = {d0}.d[0], b = {s}; {d0}.q[0] = ({e}) ? ~0ull : 0ull; }}"
        if op in ("cvttsd2si", "cvtsd2si"):
            s = self.xrd64(A[1], addr, nxt)
            f = "CVTT" if op == "cvttsd2si" else "CVTR"
            return self.wr(A[0], f"{f}({s})", 32, addr, nxt)
        if op in ("cvttss2si", "cvtss2si"):
            s = f"{self.x(A[1])}.f[0]" if A[1].startswith("xmm") else f"LDF({self.ea(A[1], addr, nxt)})"
            f = "CVTT" if op == "cvttss2si" else "CVTR"
            return self.wr(A[0], f"{f}((double){s})", 32, addr, nxt)
        if op == "cvtsd2ss": return f"{d0}.f[0] = (float){self.xrd64(A[1], addr, nxt)};"
        if op == "cvtss2sd":
            s = f"{self.x(A[1])}.f[0]" if A[1].startswith("xmm") else f"LDF({self.ea(A[1], addr, nxt)})"
            return f"{d0}.d[0] = (double){s};"
        if op == "cvtsi2sd": return f"{d0}.d[0] = (double)(int32_t){self.rd(A[1], 32, addr, nxt)};"
        if op == "cvtsi2ss": return f"{d0}.f[0] = (float)(int32_t){self.rd(A[1], 32, addr, nxt)};"
        # conversiones empaquetadas (las usa el runtime: YYCompareVal, REAL_RValue)
        if op in ("cvtpd2ps", "cvtdq2ps"):
            s = self.xrd128(A[1], addr, nxt)
            if op == "cvtpd2ps":
                return (f"{{ X128 s = {s}; {d0}.f[0] = (float)s.d[0]; {d0}.f[1] = (float)s.d[1]; "
                        f"{d0}.q[1] = 0; }}")
            return (f"{{ X128 s = {s}; for (int i = 0; i < 4; i++) {d0}.f[i] = (float)(int32_t)s.u[i]; }}")
        if op in ("cvtps2pd", "cvtdq2pd"):  # fuente de 64 bits (xmm baja o m64)
            s = f"{self.x(A[1])}.q[0]" if A[1].startswith("xmm") else f"LD64({self.ea(A[1], addr, nxt)})"
            e = ("(double)s.f[{i}]" if op == "cvtps2pd" else "(double)(int32_t)s.u[{i}]")
            return (f"{{ X128 s; s.q[0] = {s}; {d0}.d[0] = {e.format(i=0)}; {d0}.d[1] = {e.format(i=1)}; }}")
        if op == "lahf":  # AH = SF ZF 0 AF 0 PF 1 CF (AF no se modela: 0)
            return "eax = (eax & 0xffff00ffu) | ((sf << 15) | (zf << 14) | (pf << 10) | (1u << 9) | (cf << 8));"
        if op == "punpckldq":
            s = self.xrd128(A[1], addr, nxt)
            return (f"{{ X128 s = {s}, d = {d0}; {d0}.u[0] = d.u[0]; {d0}.u[1] = s.u[0]; "
                    f"{d0}.u[2] = d.u[1]; {d0}.u[3] = s.u[1]; }}")
        m_up = re.match(r"^punpck([lh])(bw|wd|dq|qdq)$", op)
        if m_up and op not in ("punpckldq", "punpcklqdq") and A[0].startswith("xmm"):
            # intercala los elementos de la mitad baja (l) o alta (h) de destino y origen
            s = self.xrd128(A[1], addr, nxt)
            lane, n = {"bw": ("b", 16), "wd": ("w", 8), "dq": ("u", 4), "qdq": ("q", 2)}[m_up.group(2)]
            o = 0 if m_up.group(1) == "l" else n // 2
            return (f"{{ X128 s = {s}, d = {d0}; " + " ".join(
                f"{d0}.{lane}[{2 * i}] = d.{lane}[{o + i}]; {d0}.{lane}[{2 * i + 1}] = s.{lane}[{o + i}];"
                for i in range(n // 2)) + " }")
        if op == "punpcklqdq":
            s = self.xrd128(A[1], addr, nxt)
            return f"{{ X128 s = {s}; {d0}.q[1] = s.q[0]; }}"
        if op in ("unpcklpd",):
            s = self.xrd128(A[1], addr, nxt)
            return f"{{ X128 s = {s}; {d0}.q[1] = s.q[0]; }}"
        # SSE empaquetado
        if op in ("psllq", "psrlq", "pslld", "psrld", "psllw", "psrlw") and len(A) == 2 and A[0].startswith("xmm") \
                and (A[1].startswith("xmm") or self.ismem(A[1])):
            # cuenta en los 64 bits bajos del operando; si pasa del ancho del carril, el carril queda a 0
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0]); left = op.startswith("psll")
            w = {"q": 64, "d": 32, "w": 16}[op[-1]]
            sh = "<<" if left else ">>"
            if w == 64:
                return (f"{{ uint64_t n = ({s}).q[0]; for (int i = 0; i < 2; i++) "
                        f"{dx}.q[i] = n > 63 ? 0 : {dx}.q[i] {sh} n; }}")
            if w == 32:
                return (f"{{ uint64_t n = ({s}).q[0]; for (int i = 0; i < 4; i++) "
                        f"{dx}.u[i] = n > 31 ? 0 : {dx}.u[i] {sh} n; }}")
            return (f"{{ uint64_t n = ({s}).q[0]; uint16_t *w16 = (uint16_t *)&{dx}; for (int i = 0; i < 8; i++) "
                    f"w16[i] = n > 15 ? 0 : (uint16_t)(w16[i] {sh} n); }}")
        if op in ("paddb", "psubb", "paddw", "psubw") and len(A) == 2 and A[0].startswith("xmm"):
            # suma/resta empaquetada por bytes o palabras, sin saturacion
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0]); c = "+" if op.startswith("padd") else "-"
            if op.endswith("b"):
                return (f"{{ X128 s = {s}; uint8_t *d8 = (uint8_t *)&{dx}, *s8 = (uint8_t *)&s; "
                        f"for (int i = 0; i < 16; i++) d8[i] = (uint8_t)(d8[i] {c} s8[i]); }}")
            return (f"{{ X128 s = {s}; uint16_t *d16 = (uint16_t *)&{dx}, *s16 = (uint16_t *)&s; "
                    f"for (int i = 0; i < 8; i++) d16[i] = (uint16_t)(d16[i] {c} s16[i]); }}")
        if op in ("sqrtsd", "sqrtss", "sqrtpd", "sqrtps") and len(A) == 2 and A[0].startswith("xmm"):
            dx = self.x(A[0])
            if op == "sqrtsd": return f"{dx}.d[0] = __builtin_sqrt({self.xrd64(A[1], addr, nxt)});"
            if op == "sqrtss":
                s_ = f"{self.x(A[1])}.f[0]" if A[1].startswith("xmm") else f"LDF({self.ea(A[1], addr, nxt)})"
                return f"{dx}.f[0] = __builtin_sqrtf({s_});"
            s = self.xrd128(A[1], addr, nxt)
            if op == "sqrtpd": return f"{{ X128 s = {s}; {dx}.d[0] = __builtin_sqrt(s.d[0]); {dx}.d[1] = __builtin_sqrt(s.d[1]); }}"
            return f"{{ X128 s = {s}; for (int i = 0; i < 4; i++) {dx}.f[i] = __builtin_sqrtf(s.f[i]); }}"
        if op == "cmpxchg" and len(A) == 2 and A[1] in R32 and self.width(A[0], A[1]) == 32:
            # if (eax == dst) { zf = 1; dst = src; } else { zf = 0; eax = dst; }  (flags como cmp eax, dst)
            d_ = self.rd(A[0], 32, addr, nxt)
            return (f"{{ uint32_t a = eax, b = {d_}, r = a - b; zf = r == 0; sf = r >> 31; cf = a < b; "
                    f"of = (((a ^ b) & (a ^ r)) >> 31) & 1; pf = PF(r); "
                    f"if (zf) {{ {self.wr(A[0], A[1], 32, addr, nxt)} }} else {{ eax = b; }} }}")
        if op in ("movlhps", "movhlps") and len(A) == 2 and A[0].startswith("xmm") and A[1].startswith("xmm"):
            dx, sx = self.x(A[0]), self.x(A[1])
            return f"{dx}.q[1] = {sx}.q[0];" if op == "movlhps" else f"{dx}.q[0] = {sx}.q[1];"
        if op == "pshuflw" and len(A) == 3 and A[0].startswith("xmm"):
            # las 4 palabras bajas, elegidas por pares de bits del inmediato; la mitad alta se copia
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0]); k = int(A[2], 0)
            w = lambda j: f"((s.q[0] >> {16 * ((k >> (2 * j)) & 3)}) & 0xffffull)"
            return (f"{{ X128 s = {s}; {dx}.q[0] = {w(0)} | ({w(1)} << 16) | ({w(2)} << 32) | ({w(3)} << 48); "
                    f"{dx}.q[1] = s.q[1]; }}")
        if op in ("pcmpeqb", "pcmpeqw") and len(A) == 2 and A[0].startswith("xmm"):
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0])
            if op == "pcmpeqb":
                return (f"{{ X128 s = {s}; uint8_t *d8 = (uint8_t *)&{dx}, *s8 = (uint8_t *)&s; "
                        f"for (int i = 0; i < 16; i++) d8[i] = d8[i] == s8[i] ? 0xff : 0; }}")
            return (f"{{ X128 s = {s}; uint16_t *d16 = (uint16_t *)&{dx}, *s16 = (uint16_t *)&s; "
                    f"for (int i = 0; i < 8; i++) d16[i] = d16[i] == s16[i] ? 0xffff : 0; }}")
        if op in ("pcmpgtb", "pcmpgtw", "pcmpgtd") and len(A) == 2 and A[0].startswith("xmm"):
            # comparacion con signo elemento a elemento: todo unos si destino > origen
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0])
            t, n, lane, ones = {"pcmpgtb": ("int8_t", 16, "b", "0xff"), "pcmpgtw": ("int16_t", 8, "w", "0xffff"),
                                "pcmpgtd": ("int32_t", 4, "u", "0xffffffffu")}[op]
            return (f"{{ X128 s = {s}; for (int i = 0; i < {n}; i++) "
                    f"{dx}.{lane}[i] = ({t}){dx}.{lane}[i] > ({t})s.{lane}[i] ? {ones} : 0; }}")
        if op == "pmovmskb" and len(A) == 2 and A[0] in R32 and A[1].startswith("xmm"):
            x = self.x(A[1])
            return (f"{{ const uint8_t *b8 = (const uint8_t *)&{x}; uint32_t m = 0; "
                    f"for (int i = 0; i < 16; i++) m |= (uint32_t)(b8[i] >> 7) << i; {A[0]} = m; }}")
        if op == "repnz" and a.startswith("scas BYTE PTR es:[edi]"):
            # repnz scasb hacia delante (DF = 0; std no se traduce y pararia antes)
            return ("{ while (ecx) { uint32_t a = eax & 0xffu, b = LD8(edi), r = (a - b) & 0xffu; ecx--; edi++; "
                    "zf = r == 0; sf = (r >> 7) & 1; cf = a < b; of = (((a ^ b) & (a ^ r)) >> 7) & 1; pf = PF(r); "
                    "if (zf) break; } }")
        if op == "pinsrw" and len(A) == 3 and A[0].startswith("xmm"):
            # inserta 16 bits (de un registro de 32 o de memoria) en el carril imm & 7
            k = int(A[2], 0) & 7; dx = self.x(A[0])
            v = A[1] if A[1] in R32 else f"LD16({self.ea(A[1], addr, nxt)})"
            sh = 16 * (k & 1)
            return f"{dx}.u[{k >> 1}] = ({dx}.u[{k >> 1}] & ~(0xffffu << {sh})) | (({v} & 0xffffu) << {sh});"
        if op == "unpckhpd" and len(A) == 2 and A[0].startswith("xmm"):
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0])
            return f"{{ X128 s = {s}; {dx}.q[0] = {dx}.q[1]; {dx}.q[1] = s.q[1]; }}"
        if op == "shufps" and len(A) == 3 and A[0].startswith("xmm"):
            # carriles 0-1 del destino, 2-3 de la fuente, elegidos por los pares de bits del inmediato
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0]); k = int(A[2], 0)
            return (f"{{ X128 d = {dx}, s = {s}; {dx}.u[0] = d.u[{k & 3}]; {dx}.u[1] = d.u[{(k >> 2) & 3}]; "
                    f"{dx}.u[2] = s.u[{(k >> 4) & 3}]; {dx}.u[3] = s.u[{(k >> 6) & 3}]; }}")
        if op in ("paddq", "psubq") and len(A) == 2 and A[0].startswith("xmm"):
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0]); c = "+" if op == "paddq" else "-"
            return f"{{ X128 s = {s}; {dx}.q[0] {c}= s.q[0]; {dx}.q[1] {c}= s.q[1]; }}"
        if op == "pmuludq" and len(A) == 2 and A[0].startswith("xmm"):
            # carriles 0 y 2 de 32 bits, multiplicados sin signo a 64 bits
            s = self.xrd128(A[1], addr, nxt); dx = self.x(A[0])
            return (f"{{ X128 s = {s}; uint64_t p0 = (uint64_t){dx}.u[0] * s.u[0], p1 = (uint64_t){dx}.u[2] * s.u[2]; "
                    f"{dx}.q[0] = p0; {dx}.q[1] = p1; }}")
        if op in ("movhpd", "movhps") and len(A) == 2:
            if A[0].startswith("xmm"): return f"{self.x(A[0])}.q[1] = LD64({self.ea(A[1], addr, nxt)});"
            return f"ST64({self.ea(A[0], addr, nxt)}, {self.x(A[1])}.q[1]);"
        if op == "movmskpd" and len(A) == 2 and A[0] in R32:
            x = self.x(A[1])
            return f"{A[0]} = (uint32_t)(({x}.q[0] >> 63) | (({x}.q[1] >> 63) << 1));"
        if op == "movmskps" and len(A) == 2 and A[0] in R32:
            x = self.x(A[1])
            return f"{A[0]} = ({x}.u[0] >> 31) | (({x}.u[1] >> 31) << 1) | (({x}.u[2] >> 31) << 2) | (({x}.u[3] >> 31) << 3);"
        mcmp = re.match(r"^cmp(eq|lt|le|unord|neq|nlt|nle|ord)(pd|ps|sd|ss)$", op)
        if mcmp and len(A) == 2 and A[0].startswith("xmm"):
            # comparaciones SSE: cada carril queda todo a 1 si se cumple, a 0 si no (NaN: solo
            # unord/neq/nlt/nle dan verdadero). sd/ss: solo el carril bajo; el resto no cambia.
            pr, ty = mcmp.groups()
            cond = {"eq": "a == b", "lt": "a < b", "le": "a <= b", "unord": "a != a || b != b",
                    "neq": "!(a == b)", "nlt": "!(a < b)", "nle": "!(a <= b)", "ord": "a == a && b == b"}[pr]
            dx = self.x(A[0])
            if ty in ("pd", "ps"):
                s = self.xrd128(A[1], addr, nxt)
                if ty == "pd":
                    return (f"{{ X128 s = {s}; for (int i = 0; i < 2; i++) {{ double a = {dx}.d[i], b = s.d[i]; "
                            f"{dx}.q[i] = ({cond}) ? ~0ull : 0ull; }} }}")
                return (f"{{ X128 s = {s}; for (int i = 0; i < 4; i++) {{ float a = {dx}.f[i], b = s.f[i]; "
                        f"{dx}.u[i] = ({cond}) ? ~0u : 0u; }} }}")
            if ty == "sd":
                b_ = self.xrd64(A[1], addr, nxt)
                return f"{{ double a = {dx}.d[0], b = {b_}; {dx}.q[0] = ({cond}) ? ~0ull : 0ull; }}"
            b_ = f"{self.x(A[1])}.f[0]" if A[1].startswith("xmm") else f"LDF({self.ea(A[1], addr, nxt)})"
            return f"{{ float a = {dx}.f[0], b = {b_}; {dx}.u[0] = ({cond}) ? ~0u : 0u; }}"
        if op in ("addpd", "subpd", "mulpd", "divpd", "addps", "subps", "mulps", "divps"):
            s = self.xrd128(A[1], addr, nxt)
            c = {"add": "+", "sub": "-", "mul": "*", "div": "/"}[op[:3]]
            if op.endswith("pd"):
                return f"{{ X128 s = {s}; {d0}.d[0] = {d0}.d[0] {c} s.d[0]; {d0}.d[1] = {d0}.d[1] {c} s.d[1]; }}"
            return f"{{ X128 s = {s}; for (int i = 0; i < 4; i++) {d0}.f[i] = {d0}.f[i] {c} s.f[i]; }}"
        if op in ("maxss", "minss"):  # x86: si alguno es NaN o son iguales, devuelve el segundo
            s = f"{self.x(A[1])}.f[0]" if A[1].startswith("xmm") else f"LDF({self.ea(A[1], addr, nxt)})"
            c = ">" if op == "maxss" else "<"
            return f"{{ float b = {s}; {d0}.f[0] = ({d0}.f[0] {c} b) ? {d0}.f[0] : b; }}"
        if op in ("paddd", "psubd", "pcmpeqd", "pand", "por"):
            s = self.xrd128(A[1], addr, nxt)
            e = {"paddd": "d.u[i] + s.u[i]", "psubd": "d.u[i] - s.u[i]", "pcmpeqd": "d.u[i] == s.u[i] ? ~0u : 0u",
                 "pand": "d.u[i] & s.u[i]", "por": "d.u[i] | s.u[i]"}[op]
            return f"{{ X128 s = {s}, d = {d0}; for (int i = 0; i < 4; i++) {d0}.u[i] = {e}; }}"
        if op == "pshufd":
            s = self.xrd128(A[1], addr, nxt); k = int(A[2], 0)
            return (f"{{ X128 s = {s}; " + " ".join(f"{d0}.u[{i}] = s.u[{(k >> (2 * i)) & 3}];" for i in range(4)) + " }")
        if op in ("psrlq", "psllq") and re.match(r"^(0x[0-9a-f]+|\d+)$", A[1]):
            n = int(A[1], 0); c = ">>" if op == "psrlq" else "<<"
            if n > 63: return f"{d0}.q[0] = 0; {d0}.q[1] = 0;"
            return f"{d0}.q[0] {c}= {n}; {d0}.q[1] {c}= {n};"
        if op in ("psrldq", "pslldq"):
            n = min(int(A[1], 0), 16)
            if op == "psrldq":
                return (f"{{ X128 s = {d0}, r = {{{{0}}}}; memcpy((char *)&r, (char *)&s + {n}, {16 - n}); {d0} = r; }}")
            return (f"{{ X128 s = {d0}, r = {{{{0}}}}; memcpy((char *)&r + {n}, (char *)&s, {16 - n}); {d0} = r; }}")
        if op == "pextrw" and A[0] in R32 and A[1].startswith("xmm"):
            k = int(A[2], 0) & 7
            return f"{A[0]} = ({self.x(A[1])}.u[{k >> 1}] >> {16 * (k & 1)}) & 0xffffu;"
        raise NotImplementedError(op + " " + a)

    def emit(self):
        body = []
        for i, (addr, op, a) in enumerate(self.ins):
            # ultima instruccion: hasta el fin real de la funcion (con addr + 1 solo se miraba el primer
            # byte y se perdia la reubicacion del operando: jmp [IAT] de los thunks quedaba sin D())
            nxt = self.ins[i + 1][0] if i + 1 < len(self.ins) else max(self.hi, addr + 1)
            try:
                c = self.tr(addr, op, a, nxt)
            except (NotImplementedError, ValueError, IndexError) as e:
                self.unimpl[op] += 1
                c = f"UNIMPL(0x{addr:x}); /* {op} {a} */"
            body.append((addr, c))
        live = self.liveness(body) if FLAGS_LIVE else None
        if live is not None:
            body = self.prune_flags(body)
        if len(body) > CHUNK:
            return self.emit_chunked(body, live)
        out = [f"uint64_t f_{self.start:x}(uint32_t esp, uint32_t ecx, uint32_t edx) {{",
               "  uint32_t eax = 0, ebx = 0, esi = 0, edi = 0, ebp = 0;",
               "  uint32_t zf = 0, cf = 0, sf = 0, of = 0, pf = 0; (void)pf;" + ((" X86_GET_REGS();" if self.start in CONT or self.start in EBP_IN or self.start in REGS_OUT else " eax = g_r[0];" if self.start in EAX_THRU else "")),
               "  uint32_t U_; X128 " + ", ".join(f"x{i} = {{{{0}}}}" for i in range(8)) + ";"
               + (" x0 = g_xmm[0]; x1 = g_xmm[1];" if self.start in XMM_IN else ""),
               f"  X86_TRACE(0x{self.start:x}u);"]
        if self.start in LOGRET:  # depuracion: argumentos al entrar (h2.c)
            out.append(f"  {{ extern void h2_logargs(uint32_t, uint32_t, uint32_t, uint32_t); "
                       f"h2_logargs(0x{self.start:x}u, esp, ecx, edx); }}")
        for addr, c in body:
            if addr in self.labels: out.append(f"L{addr:x}:;")
            out.append("  " + self.rout_tail(c))
        ft = self.fallthrough()
        out.append(f"  {self.rout_tail(ft)}" if ft else "  g_esp = esp; return eax | ((uint64_t)edx << 32);")
        out.append("}")
        return "\n".join(out)

    def rout_tail(self, c):
        """Funcion de REGS_OUT que sale por llamada de cola (thunk `jmp`, dispatch, caida): tambien
        por ese camino devuelve sus registros; si no, quien la llama lee en g_r los que dejo
        cualquier llamada interior. Si el destino ya es de REGS_OUT, los deja el."""
        if self.start not in REGS_OUT or "return " not in c: return c
        def rep(m):
            t = re.match(r"f_([0-9a-f]+)\(", m.group(1))
            if t and int(t.group(1), 16) in REGS_OUT: return m.group(0)
            return ("{ uint64_t r_ = " + m.group(1) + "; X86_PUT_REGS(); g_r[10] = ecx; return r_; }")
        return re.sub(r"(?<=g_esp = esp; )return ((?:f_|rt_|dispatch)[^;]*\));", rep, c)

    def fallthrough(self):
        """Si la funcion termina sin ret/jmp y cae en la funcion siguiente (cola compartida o
        continuacion: funcs.py la hace entrada), llamada de cola con todos los registros."""
        if not self.ins or self.ins[-1][1] in ("ret", "jmp", "int3", "hlt", "ud2"): return None
        nx = self.hi
        if nx not in self.g.entries: return None
        return f"X86_PUT_REGS(); g_esp = esp; return f_{nx:x}(esp, ecx, edx);"

    def liveness(self, body):
        """Registros vivos a la entrada de cada instruccion (analisis hacia atras sobre el CFG).
        Unidades: 7 registros generales, los 5 flags por separado y x0..x7. esp se guarda siempre.
        Los flags que lee o escribe cada instruccion salen de su C (body): todo lo que los lee
        (jcc, setcc, cmovcc, adc/sbb, lahf...) los nombra en su texto. Deja en self.LIVE_OUT los
        vivos a la salida de cada instruccion (para prune_flags)."""
        U = ["eax", "ecx", "edx", "ebx", "esi", "edi", "ebp"] + list(FL) + [f"x{i}" for i in range(8)]
        B = {u: 1 << i for i, u in enumerate(U)}
        alias = dict(R16); alias.update(R8L); alias.update(R8H)
        ALLX = sum(B[f"x{i}"] for i in range(8))
        ALLF = sum(B[f] for f in FL)
        n = len(self.ins)
        idx = {a: i for i, (a, _, _) in enumerate(self.ins)}
        use, dfn, succ = [0] * n, [0] * n, [[] for _ in range(n)]
        FULLDEF = {"mov", "movzx", "movsx", "lea", "pop", "cvttsd2si", "cvtsd2si", "movd", "movq",
                   "movapd", "movaps", "movdqa", "movdqu", "movups", "movupd", "cvtsi2sd"}
        FLAGW = {"add", "sub", "cmp", "and", "or", "xor", "test", "shl", "shr", "sar", "imul", "neg",
                 "ucomisd", "comisd", "ucomiss", "comiss", "adc", "sbb", "inc", "dec"}
        def regs(s):
            m = 0
            for r in re.findall(r"\b(e[a-ds][xip]|e[sd]i|e[bs]p|[a-d][xlh]|[sd]il|xmm[0-7])\b", s):
                r = alias.get(r, r)
                if r.startswith("xmm"): m |= B["x" + r[3:]]
                elif r in B: m |= B[r]
            return m
        for i, (addr, op, a) in enumerate(self.ins):
            A = [s.strip() for s in re.split(r",(?![^\[]*\])", a)] if a else []
            u = d = 0
            if op == "cpuid":
                u = B["eax"] | B["ecx"]
                d = B["eax"] | B["ebx"] | B["ecx"] | B["edx"]
            elif op == "call":
                u = B["ecx"] | B["edx"] | regs(A[0] if A else "")
                if ABI:
                    c_ = body[i][1]
                    if "yyref(" in c_: u &= ~B["edx"]
                    m_ = re.search(r"\(esp, (ecx|U_), (edx|U_)\)", c_)
                    if m_ and "X86_PUT_REGS" not in c_:
                        u = regs(A[0] if A else "") | (B["ecx"] if m_.group(1) == "ecx" else 0) | (B["edx"] if m_.group(2) == "edx" else 0)
                d = B["eax"] | B["ecx"] | B["edx"] | ALLF | ALLX
            elif op == "ret":
                u = B["eax"] | B["edx"]
            elif op in CC or op == "jmp":
                if op == "jmp" and not re.match(r"^0x[0-9a-f]+$", A[0]) and addr not in self.swtargets:
                    u |= B["eax"] | B["ecx"] | B["edx"] | regs(A[0])
                else:
                    u |= regs(A[0]) if not re.match(r"^0x", A[0]) else 0
                    if re.match(r"^0x", A[0]) and not (self.lo <= int(A[0], 16) < self.hi):
                        u |= B["eax"] | B["ecx"] | B["edx"]  # salto de cola: como call + ret
            if op not in ("call", "ret") and A and not (op in CC or op == "jmp"):
                dst, src = A[0], A[1:]
                for s_ in src: u |= regs(s_)
                if "[" in dst or ":" in dst:
                    u |= regs(dst)
                else:
                    r = regs(dst)
                    partial = dst in R16 or dst in R8L or dst in R8H or op.startswith("set")
                    xorself = op in ("xor", "sub", "xorpd", "xorps", "pxor") and len(A) == 2 and A[0] == A[1]
                    if xorself: pass
                    elif op in FULLDEF and not partial and not (op in ("movq", "movsd") and False): pass
                    elif op == "movsd" and src and "[" in src[0]: pass  # carga: escribe los 128 bits
                    elif op in ("cmp", "test", "ucomisd", "comisd", "ucomiss", "comiss", "push"): u |= r
                    else: u |= r
                    if op not in ("cmp", "test", "ucomisd", "comisd", "ucomiss", "comiss", "push"):
                        d |= r
            txt = body[i][1]
            for f in set(FLR.findall(txt)): u |= B[f]
            if "UNIMPL" in txt: u |= ALLF  # sin traducir: que nada se pode por su culpa
            elif "if (" not in txt:  # una escritura condicional no mata el valor anterior
                for f in set(FLW.findall(txt)): d |= B[f]
            use[i], dfn[i] = u, d
            # sucesores
            t = A[0] if A else ""
            if op == "ret" or (op == "jmp" and not re.match(r"^0x[0-9a-f]+$", t) and addr not in self.swtargets):
                pass
            elif op == "jmp" and addr in self.swtargets:
                succ[i] = [idx[v] for v in self.swtargets[addr] if v in idx]
            elif op == "jmp":
                tv = int(t, 16)
                if tv in idx: succ[i] = [idx[tv]]
            else:
                if i + 1 < n: succ[i].append(i + 1)
                if op in CC and re.match(r"^0x[0-9a-f]+$", t) and int(t, 16) in idx:
                    succ[i].append(idx[int(t, 16)])
        live = [0] * n
        changed = True
        while changed:
            changed = False
            for i in range(n - 1, -1, -1):
                out_ = 0
                for s_ in succ[i]: out_ |= live[s_]
                v = use[i] | (out_ & ~dfn[i])
                if v != live[i]:
                    live[i] = v; changed = True
        self.LIVE_U, self.LIVE_B = U, B
        self.LIVE_OUT = []
        for i in range(n):
            o = 0
            for s_ in succ[i]: o |= live[s_]
            self.LIVE_OUT.append(o)
        return {a: live[i] for i, (a, _, _) in enumerate(self.ins)}

    def prune_flags(self, body):
        """Quita las asignaciones a flags que nadie lee despues (casi todas: pf y of casi nunca)."""
        B, out = self.LIVE_B, []
        for i, (addr, c) in enumerate(body):
            lo = self.LIVE_OUT[i]
            if "UNIMPL" in c or not FLW.search(c):
                out.append((addr, c)); continue
            def fix(m):
                keep = [f for f in FLW.findall(m.group(1)) if lo & B[f]]
                if not keep and re.search(r"\bST|\+\+|--|\(\s*\w+\s*=[^=]", m.group(2)):
                    keep = FLW.findall(m.group(1))[:1]  # expresion con efectos: no se toca
                return "".join(f"{f} = " for f in keep) + m.group(2) + ";" if keep else ""
            c2 = FLA.sub(fix, c)
            # test/cmp sobre memoria sin ningun flag vivo: la lectura se conserva como volatile. Son
            # sondeos de pila (__chkstk: test [eax], eax pagina a pagina para que Windows la haga
            # crecer); sin esto el compilador quitaba la lectura y la pila no crecia.
            if c2 != c and self.ins[i][1] in ("test", "cmp") and not FLW.search(c2) and "LD32(" in c2:
                c2 = c2.replace("LD32(", "*(volatile uint32_t *)P(", 1)
            out.append((addr, re.sub(r"  +", " ", c2) if c2 != c else c))
        return out

    def cuts(self, body, live, rx):
        """Fronteras de los trozos: cada corte se busca entre 0,6 y 1,4 veces CHUNK donde menos
        cuesta cruzar: saltos que lo atraviesan + registros vivos + seguir de largo (no hay
        jmp/ret justo antes). Devuelve [(inicio, fin)] en indices de body."""
        n = len(body)
        if not SMART:
            return [(i, min(i + CHUNK, n)) for i in range(0, n, CHUNK)]
        pos = {a: i for i, (a, _) in enumerate(body)}
        diff = [0] * (n + 2)
        for i, (_, line) in enumerate(body):
            for t in rx.findall(line):
                j = pos.get(int(t, 16))
                if j is None or j == i + 1: continue
                lo, hi = min(i, j), max(i, j)
                diff[lo + 1] += 1; diff[hi + 1] -= 1
        cross, c = [0] * (n + 1), 0
        for p in range(n + 1):
            c += diff[p]; cross[p] = c
        ops = [op for _, op, _ in self.ins]
        idx = {a: i for i, (a, _, _) in enumerate(self.ins)}
        def cost(p):
            a = body[p][0]
            prev = ops[idx[body[p - 1][0]]]
            fall = 0 if prev in ("jmp", "ret") else 1 + bin(live.get(a, 0)).count("1")
            return 4 * cross[p] + fall
        out, s = [], 0
        while n - s > int(CHUNK * 1.4):
            p = min(range(s + int(CHUNK * 0.6), s + int(CHUNK * 1.4)), key=cost)
            out.append((s, p)); s = p
        out.append((s, n))
        return out

    def emit_chunked(self, body, live=None):
        """Funciones gigantes (gcc tarda horas): trozos de CHUNK instrucciones que comparten el
        estado en una estructura; cada trozo devuelve la direccion por la que seguir (0 = ret)."""
        REGS = ("eax", "ecx", "edx", "ebx", "esp", "esi", "edi", "ebp", "zf", "cf", "sf", "of", "pf")
        XR = [f"x{i}" for i in range(8)]
        rx = re.compile(r"goto L([0-9a-f]+);")
        if live is None: live = self.liveness(body)
        U, Bm = self.LIVE_U, self.LIVE_B
        chunks = [body[i:j] for i, j in self.cuts(body, live, rx)]
        bounds = [(c[0][0], chunks[k + 1][0][0] if k + 1 < len(chunks) else self.hi) for k, c in enumerate(chunks)]
        los = [b[0] for b in bounds]
        import bisect
        cid = lambda a: bisect.bisect_right(los, a) - 1
        S = f"S_{self.start:x}"
        ret = "g_esp = esp; return eax | ((uint64_t)edx << 32);"
        out = [f"typedef struct {{ uint32_t {', '.join(REGS)}; X128 {', '.join(XR)}; }} {S};"]
        entries = [set() for _ in chunks]
        for k, c in enumerate(chunks):
            for _, line in c:
                for t in rx.findall(line):
                    if cid(int(t, 16)) != k: entries[cid(int(t, 16))].add(int(t, 16))
        # identificadores pequenos y consecutivos para las entradas: un switch sobre la direccion
        # x86 generaba una tabla de saltos de ~32 000 casos por trozo (horas de gcc y x10 de codigo)
        allent = sorted(set().union(*entries) | {c[0][0] for c in chunks})
        ID = {a: i + 1 for i, a in enumerate(allent)}
        # solo cruzan entre trozos los registros vivos en la entrada de destino
        def names(a):
            v = live.get(a, (1 << len(U)) - 1); r = ["esp"]
            for u in U:
                if v & Bm[u]: r.append(u)
            return r
        def save(a, nx):
            return "{ " + " ".join(f"s->{r} = {r};" for r in names(a)) + f" return {nx}u; }}"
        rsave = "{ s->esp = esp; s->eax = eax; s->edx = edx; return 0u; }"
        for k, c in enumerate(chunks):
            out.append(f"static uint32_t c_{self.start:x}_{k}({S} *s, uint32_t pc) {{")
            out.append("  uint32_t " + ", ".join(f"{r} = 0" for r in REGS) + ";")
            out.append("  uint32_t U_; X128 " + ", ".join(f"{x} = {{{{0}}}}" for x in XR) + ";")
            out.append("  esp = s->esp;")
            ents = sorted(entries[k] | {c[0][0]})
            out.append("  switch (pc) { " + " ".join(
                f"case {ID[a]}: " + " ".join(f"{r} = s->{r};" for r in names(a) if r != "esp") + f" goto L{a:x};"
                for a in ents) + " default: return 0u; }")
            for addr, line in c:
                if addr in self.labels or addr in ents:
                    out.append(f"L{addr:x}:;")
                line = rx.sub(lambda m: m.group(0) if cid(int(m.group(1), 16)) == k
                              else save(int(m.group(1), 16), ID[int(m.group(1), 16)]), line)
                line = line.replace(ret, f"g_esp = esp; {rsave}")
                line = re.sub(r"g_esp = esp; return (\w+\([^;]*\));",
                              r"{ uint64_t r = \1; eax = (uint32_t)r; edx = (uint32_t)(r >> 32); "
                              r"esp = g_esp; " + rsave.replace("\\", "\\\\") + " }", line)
                out.append("  " + line)
            if k + 1 < len(chunks):
                a = chunks[k + 1][0][0]
                out.append("  " + save(a, ID[a]))
            elif self.fallthrough():  # cae en la funcion siguiente: llamada con todos los registros
                out.append(f"  X86_PUT_REGS(); {{ uint64_t r = f_{self.hi:x}(esp, ecx, edx); eax = (uint32_t)r; "
                           f"edx = (uint32_t)(r >> 32); esp = g_esp; }} " + rsave)
            else:
                out.append("  g_esp = esp; " + rsave)
            out.append("}")
        out.append(f"uint64_t f_{self.start:x}(uint32_t esp, uint32_t ecx, uint32_t edx) {{")
        out.append(f"  {S} s; memset(&s, 0, sizeof s); s.esp = esp; s.ecx = ecx; s.edx = edx;"
                   + (" s.eax = g_r[0]; s.ebx = g_r[1]; s.esi = g_r[2]; s.edi = g_r[3]; s.ebp = g_r[4];"
                      " s.zf = g_r[5]; s.cf = g_r[6]; s.sf = g_r[7]; s.of = g_r[8]; s.pf = g_r[9];" if self.start in CONT or self.start in EBP_IN or self.start in REGS_OUT
                      else " s.eax = g_r[0];" if self.start in EAX_THRU else "")
                   + (" s.x0 = g_xmm[0]; s.x1 = g_xmm[1];" if self.start in XMM_IN else ""))
        out.append(f"  X86_TRACE(0x{self.start:x}u);")
        out.append(f"  uint32_t pc = {ID[chunks[0][0][0]]}u;")
        out.append("  while (pc) {")
        for k in range(len(chunks)):
            last = ID[chunks[k + 1][0][0]] if k + 1 < len(chunks) else len(allent) + 1
            out.append(f"    {'else ' if k else ''}if (pc < {last}u) pc = c_{self.start:x}_{k}(&s, pc);")
        out.append("  }")
        out.append("  g_esp = s.esp; return s.eax | ((uint64_t)s.edx << 32);")
        out.append("}")
        return "\n".join(out)


FL = ("zf", "cf", "sf", "of", "pf")
FLW = re.compile(r"\b(zf|cf|sf|of|pf) = (?!=)")             # escritura
FLR = re.compile(r"\b(zf|cf|sf|of|pf)\b(?! = (?!=))")       # lectura
FLA = re.compile(r"((?:\b(?:zf|cf|sf|of|pf) = (?!=))+)([^;{}]*);\s?")  # cadena "cf = of = expr;"
FLAGS_LIVE = os.environ.get("X86C_FLAGS", "1") != "0"  # roadmap 1.9: flags solo donde se leen
CHUNK = 4000  # medido 30-11: 2000-8000 dan tiempos parecidos; 4000 equilibra tamano y trozo mas lento
# Funciones del runtime con version nativa en rt_native.h (roadmap 9.3); vacio = todas por rt_XXXX
NATIVE = {0x401680, 0x401870, 0x5557a60, 0x55575c0, 0x5556250,  # fase 1
          0x408350, 0x453880, 0x5577260,  # fase 2
          0x408290, 0x5555f00,  # fase 3: arrays
          0x4084b0, 0x408d20, 0x441fd0, 0x408070, 0x408610, 0x441c20, 0x441ea0, 0x441d70,  # fase 4: operadores
          0x554a750,  # fase 4: YYCreateString
          0x56ac1a0,  # port: nunca reiniciar a traves de Steam (rt_native.h)
          0x5628550, 0x5628560,  # candados (Mutex::Lock/Unlock): nada en la Vita, un solo hilo
          0x5641bc0,  # siluetas de colision de los sprites: solo el fotograma usado y con tope (rt_native.c)
          0x5672630,  # reserva de vertices: rt_text.c los apunta para reutilizar textos
          0xce5390,  # gml_Script_get_controller_type_direct: resultado recordado (10 ms por fotograma)
          # port: gml_Script_read_*_values (copia de ataques del modo desarrollador, ~92 MB)
          0x2e7c500, 0x2e7d490, 0x2e7f4e0, 0x2e809a0, 0x2e82590, 0x2e83db0, 0x2e85690, 0x2e86d20, 0x2e89790,
          0x2e8aad0, 0x2e8bf50, 0x2e8d0b0, 0x2e8e050, 0x2e8f120, 0x2e90270, 0x2e92630, 0x2eef830, 0x2ef1bf0}
NATIVE_TAIL = {0x5628550, 0x5628560, 0xce5390}  # tambien al saltar a ellas (jmp final)
COOKIE = 0x552db58  # __security_check_cookie de MSVC: solo compara; no cambia ningun registro
SMART = True  # cortes elegidos por coste (cuts); False = cada CHUNK instrucciones
# Auxiliares de MSVC que montan el marco DE QUIEN LAS LLAMA (fijan su ebp): __SEH_prolog4 y dos
# variantes de __EH_prolog3. Su ebp final se devuelve en g_ebp y quien llama lo toma. (Las de
# epilogo restauran el ebp del nivel de arriba, que en el C traducido no hace falta.)
FRAME_HELPERS = {0x552d930, 0x57b0005, 0x57b0038}
# Funciones que usan el ebp de quien las llama (bloques __finally de MSVC llamados con `call`):
# lista de tools/ebp_in.py en X86C_EBP_IN. Quien llama deja su ebp en g_ebp; la funcion arranca con el.
# Depuracion: funciones cuyos argumentos y eax de vuelta se registran (X86C_LOGRET="a,b,c" en hex)
LOGRET = {int(x, 16) for x in os.environ.get("X86C_LOGRET", "").split(",") if x}
CONT = set()
if os.environ.get("X86C_CONT"):
    CONT = {int(l, 16) for l in open(os.environ["X86C_CONT"]) if l.strip()}
# xmm0/xmm1 entre funciones (ebp_in.py, .xin/.xout): helpers de MSVC con convenio propio
XMM_IN, XMM_OUT, REGS_OUT = set(), set(), set()
if os.environ.get("X86C_EBP_IN"):
    for suf, st in ((".xin", XMM_IN), (".xout", XMM_OUT), (".rout", REGS_OUT)):
        if os.path.exists(os.environ["X86C_EBP_IN"] + suf):
            st |= {int(l, 16) for l in open(os.environ["X86C_EBP_IN"] + suf) if l.strip()}
EAX_THRU = set()
if os.environ.get("X86C_EBP_IN") and os.path.exists(os.environ["X86C_EBP_IN"] + ".eax"):
    EAX_THRU = {int(l, 16) for l in open(os.environ["X86C_EBP_IN"] + ".eax") if l.strip()}
EBP_IN = set()
if os.environ.get("X86C_EBP_IN"):
    EBP_IN = {int(l, 16) for l in open(os.environ["X86C_EBP_IN"]) if l.strip()}
# convenio real de cada funcion (abi.py): direccion -> (bytes del ret o None, registros que lee: 1 ecx 2 edx, g/r)
ABI = {}
if os.environ.get("X86C_ABI"):
    for l in open(os.environ["X86C_ABI"]):
        f_ = l.split(); a_ = int(f_[0], 16)
        ABI[a_] = (None if f_[1] == "-" else int(f_[1]), int(f_[2]), f_[4])
        if f_[3] == "n":
            for s_ in (EBP_IN, REGS_OUT, XMM_IN, XMM_OUT, EAX_THRU): s_.discard(a_)


def short_calls(src):
    """Llamadas que no pasan ecx o edx (U_): por un prototipo mas corto (protos.h), sin poner esos registros a 0"""
    src = re.sub(r"= (\w+)\(esp, U_, U_\);", r"= X86_CALL1(\1, esp);", src)
    src = re.sub(r"= (\w+)\(esp, ecx, U_\);", r"= X86_CALL2(\1, esp, ecx);", src)
    src = src.replace("dispatch(t)(esp, U_, U_)", "X86_DISP1(t, esp)").replace("dispatch(t)(esp, ecx, U_)", "X86_DISP2(t, esp, ecx)")
    return src


def ESP(pop, at):
    """esp tras una llamada: conocido (X86_ESP lo comprueba en el arnes de PC) o el que deje en g_esp"""
    return "esp = g_esp;" if pop is None else f"esp += {4 + pop}; X86_ESP(0x{at:x}u);"


class Gen:
    def __init__(self, exe, dis, table):
        self.pe = PE(exe)
        self.ins = parse(dis)
        gml = json.load(open(table))
        have = {a for a, _, _ in self.ins}
        entries = {v for v in gml.values() if v in have}
        for a, op, x in self.ins:  # destinos de call directos dentro de lo desensamblado
            if op == "call" and re.match(r"^0x[0-9a-f]+$", x) and int(x, 16) in have:
                entries.add(int(x, 16))
        self.entries = entries
        self.externs = set()
        self.nnative = 0

    def callexpr(self, tv, tail=False, pop=None, cx="ecx", dx="edx"):
        if tv == COOKIE:
            return "esp += 4; g_esp = esp; return eax | ((uint64_t)edx << 32);" if tail else "{ }"
        name = f"f_{tv:x}" if tv in self.entries else f"rt_{tv:x}"
        if tv not in self.entries: self.externs.add(name)
        if tv in NATIVE and not tail:  # runtime nativo (rt_native.h): sin hueco de vuelta ni g_esp
            self.nnative += 1
            return (f"{{ uint64_t r = {'rtn_401680_c' if tv == 0x401680 and ABI else f'rtn_{tv:x}'}(esp, {cx}, {dx}); eax = (uint32_t)r; "
                    f"edx = (uint32_t)(r >> 32); esp += RTN_POP_{tv:x}; }}")
        if tv in NATIVE_TAIL:  # esp apunta a la direccion de vuelta; los argumentos van detras
            return f"uint64_t r = rtn_{tv:x}(esp + 4, ecx, edx); g_esp = esp + 4 + RTN_POP_{tv:x}; return r;"
        # la funcion lee registros de quien llama (ebp_in.py: ebp de un __finally, eax de _alloca...)
        # o es una continuacion: se le pasan todos en g_r
        pe = "X86_PUT_REGS(); " if tv in EBP_IN or tv in CONT or tv in REGS_OUT else "g_r[0] = eax; " if tv in EAX_THRU else ""
        if tv in XMM_IN: pe += "g_xmm[0] = x0; g_xmm[1] = x1; "  # recibe el double en xmm0 (__dtol3)
        if tail:
            return f"{pe}g_esp = esp; return {name}(esp, ecx, edx);"
        fe = " ebp = g_ebp;" if tv in FRAME_HELPERS else ""  # la auxiliar monta el marco de quien llama
        if tv in XMM_OUT: fe += " x0 = g_xmm[0];"  # devuelve el double en xmm0 (__ltod3)
        if tv in REGS_OUT: fe += " ebx = g_r[1]; esi = g_r[2]; edi = g_r[3]; ecx = g_r[10];"  # __aulldvrm
        if tv in EBP_IN or tv in CONT or tv in REGS_OUT or tv in FRAME_HELPERS: pop = None
        return (f"{{ {pe}esp -= 4; uint64_t r = {name}(esp, {cx}, {dx}); eax = (uint32_t)r; "
                f"edx = (uint32_t)(r >> 32); {ESP(pop, tv)}{fe} }}")

    def run(self, out):
        ents = sorted(self.entries)
        groups, k = collections.defaultdict(list), 0
        import bisect
        for ins in self.ins:
            k = bisect.bisect_right(ents, ins[0]) - 1
            if k >= 0: groups[ents[k]].append(ins)
        fns, unimpl, n = [], collections.Counter(), 0
        for e in ents:
            f = Fn(self, e, groups[e])
            fns.append(f.emit())
            unimpl.update(f.unimpl)
            n += len(groups[e])
        with open(out, "w") as fo:
            fo.write('#include "x86rt.h"\n' + ('#include "rt_native.h"\n' if NATIVE else ''))
            for e in ents: fo.write(f"uint64_t f_{e:x}(uint32_t, uint32_t, uint32_t);\n")
            for x in sorted(self.externs): fo.write(f"extern uint64_t {x}(uint32_t, uint32_t, uint32_t);\n")
            fo.write("".join("\n/*FN*/\n" + f for f in fns) + "\n")
        print(f"funciones {len(ents)}, instrucciones {n}, sin traducir {sum(unimpl.values())}, "
              f"externas {len(self.externs)}, llamadas nativas {self.nnative}", file=sys.stderr)
        for o, c in unimpl.most_common(15): print(f"  sin traducir: {o} x{c}", file=sys.stderr)


if __name__ == "__main__":
    Gen(sys.argv[1], sys.argv[2], sys.argv[3]).run(sys.argv[4])
