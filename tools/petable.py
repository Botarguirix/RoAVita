"""Encuentra la tabla nombre gml_* -> direccion de funcion en el PE de YYC (solo lee)."""
import re, struct, sys, collections, json
d = open(sys.argv[1], 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec = struct.unpack_from('<H', d, pe + 6)[0]; optsz = struct.unpack_from('<H', d, pe + 20)[0]
base = struct.unpack_from('<I', d, pe + 24 + 28)[0]
secs = []
s = pe + 24 + optsz
for i in range(nsec):
    n = d[s:s+8].rstrip(b'\0').decode(); vs, va, rs, ro = struct.unpack_from('<IIII', d, s + 8)
    secs.append((n, base + va, vs, ro, rs)); s += 40
def off2va(o):
    for n, va, vs, ro, rs in secs:
        if ro <= o < ro + rs: return va + o - ro
text = [x for x in secs if x[0] == '.text'][0]
intext = lambda v: text[1] <= v < text[1] + text[2]
names = {}
for m in re.finditer(rb'gml_(?:Object|Script|Room|RoomCC)_[A-Za-z0-9_]+\x00', d):
    names[off2va(m.start())] = m.group()[:-1].decode()
print('base %x, cadenas gml_: %d' % (base, len(names)), file=sys.stderr)
# punteros a esas cadenas en secciones de datos, con un puntero a .text al lado
hits = collections.Counter(); table = {}
for n, va, vs, ro, rs in secs:
    if n in ('.text', '.reloc', '.rsrc'): continue
    blob = d[ro:ro + rs]
    for i in range(0, len(blob) - 8, 4):
        v = struct.unpack_from('<I', blob, i)[0]
        if v in names:
            for k in (4, -4, 8):
                if 0 <= i + k < len(blob) - 4:
                    w = struct.unpack_from('<I', blob, i + k)[0]
                    if intext(w):
                        hits[(n, k)] += 1; table[names[v]] = w; break
print(hits.most_common(5), file=sys.stderr)
json.dump(table, open(sys.argv[2], 'w'), indent=0)
print('funciones con direccion:', len(table), file=sys.stderr)
