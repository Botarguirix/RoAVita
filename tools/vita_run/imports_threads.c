/* Capa nativa de la Vita: hilos, eventos y temporizadores de KERNEL32 (roadmap 3.1).
   LIMITE DE ESTA VERSION: el C traducido para la Vita guarda el estado de la CPU emulada (g_esp, la
   pila x87, g_r...) en variables globales, no por hilo (en H2 se compila con X86_TLS=__thread). Si el
   juego corriera hilos de verdad se pisarian. Asi que CreateThread crea el identificador y anota la
   funcion que iba a ejecutar, pero NO la arranca; cuando se sepa que hilos hacen falta (audio,
   carga...) se compilara con estado por hilo y se arrancaran con sceKernelCreateThread.
   Eventos y temporizadores funcionan de verdad en un solo hilo: esperar a un temporizador duerme
   hasta su vencimiento (asi el bucle principal del juego va a su ritmo). */
#include <stdlib.h>
#include "vr.h"
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>

/* eventos: a = senalado, b = reinicio manual */
IMP(KERNEL32, CreateEventExW) {
    UNUSED_REGS; FIRST("CreateEventExW");
    uint32_t h = vr_handle_new(VH_EVENT); vr_handle *v = vr_handle_get(h, VH_EVENT);
    uint32_t fl = ARG(2);  /* CREATE_EVENT_MANUAL_RESET 1, INITIAL_SET 2 */
    v->b = fl & 1u; v->a = (fl & 2u) ? 1u : 0u;
    RET(4, h);
}
/* temporizadores: a:b = vencimiento en microsegundos de proceso */
IMP(KERNEL32, CreateWaitableTimerW) {
    UNUSED_REGS; FIRST("CreateWaitableTimerW");
    RET(3, vr_handle_new(VH_TIMER));
}
/* SetWaitableTimer(h, *vencimiento (100 ns; negativo = relativo), periodo, rutina, arg, reanudar) */
IMP(KERNEL32, SetWaitableTimer) {
    UNUSED_REGS; FIRST("SetWaitableTimer");
    vr_handle *v = vr_handle_get(ARG(0), VH_TIMER);
    if (!v) RET(6, 0);
    int64_t due = (int64_t)((uint64_t)LD32(ARG(1)) | ((uint64_t)LD32(ARG(1) + 4) << 32));
    uint64_t now = sceKernelGetProcessTimeWide(), at;
    if (due < 0) at = now + (uint64_t)(-due) / 10u;
    else {  /* absoluto (FILETIME): se toma respecto a la hora actual */
        uint64_t ft_now = (uint64_t)sceKernelGetProcessTimeWide() * 10u;  /* aproximado */
        at = (uint64_t)due > ft_now ? now + ((uint64_t)due - ft_now) / 10u : now;
    }
    v->a = (uint32_t)at; v->b = (uint32_t)(at >> 32);
    RET(6, 1);
}
static uint32_t wait_one(uint32_t h, uint32_t ms) {
    vr_handle *v = vr_handle_get(h, 0);
    if (!v) return 0xFFFFFFFFu;  /* WAIT_FAILED */
    if (v->type == VH_TIMER) {
        uint64_t at = (uint64_t)v->a | ((uint64_t)v->b << 32), now = sceKernelGetProcessTimeWide();
        if (at > now) {
            uint64_t d = at - now;
            if (ms != 0xFFFFFFFFu && d > (uint64_t)ms * 1000u) { sceKernelDelayThread(ms * 1000u); return 0x102; }
            sceKernelDelayThread((SceUInt)d);
        }
        return 0;
    }
    if (v->type == VH_EVENT) {
        if (v->a) { if (!v->b) v->a = 0; return 0; }
        if (ms == 0xFFFFFFFFu) {
            static int warned; if (!warned++) vr_log("  espera infinita a un evento sin senalar (un solo hilo): se devuelve tiempo agotado\n");
        } else if (ms) sceKernelDelayThread(ms * 1000u);
        return 0x102;  /* WAIT_TIMEOUT */
    }
    if (v->type == VH_THREAD) {
        if (ms == 0xFFFFFFFFu) { static int w2; if (!w2++) vr_log("  espera infinita a un hilo que no corre: tiempo agotado\n"); }
        return 0x102;
    }
    return 0;
}
IMP(KERNEL32, WaitForSingleObject) { UNUSED_REGS; FIRST("WaitForSingleObject"); RET(2, wait_one(ARG(0), ARG(1))); }
IMP(KERNEL32, WaitForSingleObjectEx) { UNUSED_REGS; FIRST("WaitForSingleObjectEx"); RET(3, wait_one(ARG(0), ARG(1))); }

/* CreateThread(seguridad, pila, inicio, parametro, flags, *tid): se anota y no se arranca */
IMP(KERNEL32, CreateThread) {
    UNUSED_REGS; FIRST("CreateThread");
    uint32_t h = vr_handle_new(VH_THREAD); vr_handle *v = vr_handle_get(h, VH_THREAD);
    v->a = ARG(2); v->b = ARG(3);
    vr_log("  CreateThread: inicio %08x (sin reubicar %08x), parametro %08x -> NO se arranca (un solo hilo)\n",
           (unsigned)ARG(2), (unsigned)(ARG(2) - g_delta), (unsigned)ARG(3));
    if (ARG(5)) ST32(ARG(5), 0x2000u + (h & 0xFFFu));
    RET(6, h);
}
IMP(KERNEL32, SetThreadPriority) { UNUSED_REGS; FIRST("SetThreadPriority"); RET(2, 1); }
IMP(KERNEL32, GetExitCodeThread) {
    UNUSED_REGS; FIRST("GetExitCodeThread");
    if (ARG(1)) ST32(ARG(1), 259);  /* STILL_ACTIVE */
    RET(2, 1);
}
IMP(KERNEL32, GetExitCodeProcess) { UNUSED_REGS; FIRST("GetExitCodeProcess"); if (ARG(1)) ST32(ARG(1), 259); RET(2, 1); }
