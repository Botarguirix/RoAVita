/* Capa nativa de la Vita: el resto de KERNEL32 (consola, memoria global/local, mensajes de error,
   procesos y excepciones). Casi todo responde "no hay" o "hecho". */
#include <stdlib.h>
#include "vr.h"

#define STUB(fn, n, v) IMP(KERNEL32, fn) { UNUSED_REGS; FIRST("KERNEL32!" #fn); RET(n, v); }

STUB(GetConsoleWindow, 0, 0)
STUB(PeekNamedPipe, 6, 0)
STUB(ReadConsoleW, 5, 0)
IMP(KERNEL32, WriteConsoleW) {
    UNUSED_REGS; FIRST("KERNEL32!WriteConsoleW");
    char t[256]; uint32_t n = ARG(2) < 255 ? ARG(2) : 255;
    for (uint32_t i = 0; i < n; i++) { uint16_t c = ((const uint16_t *)P(ARG(1)))[i]; t[i] = c < 128 && (c >= 32 || c == '\n') ? (char)c : '.'; }
    t[n] = 0;
    vr_log("  consola: %s\n", t);
    if (ARG(3)) ST32(ARG(3), ARG(2));
    RET(5, 1);
}
/* GlobalAlloc/LocalFree: memoria movible de Windows = malloc (GlobalLock devuelve el mismo puntero) */
IMP(KERNEL32, GlobalAlloc) {
    UNUSED_REGS; FIRST("KERNEL32!GlobalAlloc");
    void *p = (ARG(0) & 0x40u) ? calloc(1, ARG(1) ? ARG(1) : 1) : malloc(ARG(1) ? ARG(1) : 1);  /* GMEM_ZEROINIT */
    RET(2, W32(p));
}
IMP(KERNEL32, GlobalLock) { UNUSED_REGS; FIRST("KERNEL32!GlobalLock"); RET(1, ARG(0)); }
STUB(GlobalUnlock, 1, 1)
IMP(KERNEL32, LocalFree) { UNUSED_REGS; FIRST("KERNEL32!LocalFree"); if (ARG(0)) free(P(ARG(0))); RET(1, 0); }
STUB(HeapValidate, 3, 1)
STUB(HeapWalk, 2, 0)
STUB(FormatMessageW, 7, 0)
STUB(CreateProcessW, 10, 0)
/* excepciones: en el C traducido no hay desenrollado de SEH; se anota (roadmap 1.7) */
IMP(KERNEL32, RaiseException) {
    UNUSED_REGS;
    vr_log("RaiseException(codigo %08x, flags %x, %u argumentos): excepciones C++/SEH sin soporte (1.7)\n",
           (unsigned)ARG(0), (unsigned)ARG(1), (unsigned)ARG(2));
    TRAP(0xFFF00000u);
    RET(4, 0);
}
STUB(UnhandledExceptionFilter, 1, 0)
IMP(KERNEL32, RtlUnwind) {
    UNUSED_REGS;
    vr_log("RtlUnwind: desenrollado de SEH sin soporte (1.7)\n");
    TRAP(0xFFF00000u);
    RET(4, 0);
}
