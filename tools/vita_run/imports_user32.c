/* Capa nativa de la Vita: ventana (USER32, GDI32, COMCTL32, COMDLG32, SHELL32, dwmapi, gdiplus),
   registro y version (ADVAPI32, VERSION), red (WININET, WS2_32: siempre sin conexion), mandos
   antiguos (WINMM) y lo minimo de COM (ole32). En la Vita no hay ventanas: una sola "ventana" de
   960x540 en una pantalla de 960x544 a 60 Hz, sin mensajes. Mismo convenio que vr.h. */
#include <stdlib.h>
#include <stdio.h>
#include "vr.h"

#define HWND_MAIN 0x2000u
#define SCR_W 960u
#define SCR_H 544u
#define WIN_W 960u
#define WIN_H 540u

static void rect(uint32_t r, uint32_t l, uint32_t t, uint32_t rr, uint32_t b) { ST32(r, l); ST32(r + 4, t); ST32(r + 8, rr); ST32(r + 12, b); }
#define STUB(dll, fn, n, v) IMP(dll, fn) { UNUSED_REGS; FIRST(#dll "!" #fn); RET(n, v); }

/* ADVAPI32: el registro esta vacio */
STUB(ADVAPI32, RegOpenKeyExW, 5, 2)
STUB(ADVAPI32, RegQueryValueExW, 6, 2)
STUB(ADVAPI32, RegCloseKey, 1, 0)
/* VERSION: sin informacion de version */
STUB(VERSION, GetFileVersionInfoSizeW, 2, 0)
STUB(VERSION, GetFileVersionInfoW, 4, 0)
STUB(VERSION, VerQueryValueW, 4, 0)
/* COMCTL32, COMDLG32, GDI32, dwmapi, gdiplus */
STUB(COMCTL32, InitCommonControlsEx, 1, 1)
STUB(COMDLG32, GetOpenFileNameW, 1, 0)
STUB(COMDLG32, GetSaveFileNameW, 1, 0)
IMP(GDI32, GetDeviceCaps) { UNUSED_REGS; FIRST("GDI32!GetDeviceCaps"); uint32_t i = ARG(1); RET(2, i == 88 || i == 90 ? 96 : i == 8 ? SCR_W : i == 10 ? SCR_H : i == 116 ? 60 : 0); }
STUB(GDI32, SelectObject, 2, 0)
STUB(dwmapi, DwmGetCompositionTimingInfo, 2, 0x80263001u)  /* DWM_E_COMPOSITIONDISABLED */
IMP(gdiplus, GdiplusStartup) { UNUSED_REGS; FIRST("gdiplus!GdiplusStartup"); ST32(ARG(0), 1); RET(3, 0); }
STUB(gdiplus, GdiplusShutdown, 1, 0)
/* SHELL32: carpetas de usuario (C:\Users\vita\... -> ux0:data/rivals/home/...) */
IMP(SHELL32, SHGetFolderPathW) {
    UNUSED_REGS; FIRST("SHELL32!SHGetFolderPathW");
    uint32_t csidl = ARG(1) & 0xFF;
    const char *p = csidl == 0x1C ? "C:\\Users\\vita\\AppData\\Local" : csidl == 0x1A ? "C:\\Users\\vita\\AppData\\Roaming"
                  : csidl == 0x05 ? "C:\\Users\\vita\\Documents" : "C:\\Users\\vita";
    vr_a2w(p, ARG(4), 260);
    vr_log("  SHGetFolderPathW(%x) = %s\n", (unsigned)csidl, p);
    RET(5, 0);
}
STUB(SHELL32, ShellExecuteW, 6, 2)

/* USER32: ventana, pantalla, mensajes, cursor, portapapeles, dialogos */
STUB(USER32, SetProcessDPIAware, 0, 1)
IMP(USER32, GetSystemMetrics) {
    UNUSED_REGS; FIRST("USER32!GetSystemMetrics");
    uint32_t i = ARG(0);
    RET(1, i == 0 || i == 78 ? SCR_W : i == 1 || i == 79 ? SCR_H : i == 80 ? 1 : 0);  /* SM_CX/CYSCREEN, VIRTUAL, CMONITORS */
}
STUB(USER32, AdjustWindowRectEx, 4, 1)
STUB(USER32, LoadImageW, 6, 0x4004u)
STUB(USER32, LoadCursorW, 2, 0x4000u)
STUB(USER32, RegisterClassExW, 1, 0xC001u)
IMP(USER32, CreateWindowExW) {
    UNUSED_REGS; FIRST("USER32!CreateWindowExW");
    char t[128]; vr_w2a(ARG(2), t, sizeof t);
    vr_log("  CreateWindowExW(\"%s\", %ux%u) = ventana %x\n", t, (unsigned)ARG(6), (unsigned)ARG(7), HWND_MAIN);
    RET(12, HWND_MAIN);
}
IMP(USER32, GetClientRect) { UNUSED_REGS; FIRST("USER32!GetClientRect"); rect(ARG(1), 0, 0, WIN_W, WIN_H); RET(2, 1); }
IMP(USER32, GetWindowRect) { UNUSED_REGS; FIRST("USER32!GetWindowRect"); rect(ARG(1), 0, 0, WIN_W, WIN_H); RET(2, 1); }
STUB(USER32, DefWindowProcW, 4, 0)
STUB(USER32, SetWindowTextW, 2, 1)
STUB(USER32, SendMessageW, 4, 0)
STUB(USER32, PostMessageW, 4, 1)
STUB(USER32, SetCursor, 1, 0)
STUB(USER32, SetCursorPos, 2, 1)
/* EnumDisplaySettingsW(dispositivo, modo, DEVMODEW): un solo modo, 960x544x32 a 60 Hz */
IMP(USER32, EnumDisplaySettingsW) {
    UNUSED_REGS; FIRST("USER32!EnumDisplaySettingsW");
    uint32_t mode = ARG(1), dm = ARG(2);
    if (mode != 0 && mode != 0xFFFFFFFFu && mode != 0xFFFFFFFEu) RET(3, 0);
    uint8_t *d = P(dm); memset(d, 0, 220);
    d[68] = 220;                                   /* dmSize */
    ST32(dm + 72, 0x5C0000u);                      /* dmFields: BITSPERPEL, PELSWIDTH/HEIGHT, DISPLAYFREQUENCY */
    ST32(dm + 168, 32); ST32(dm + 172, SCR_W); ST32(dm + 176, SCR_H); ST32(dm + 184, 60);
    RET(3, 1);
}
STUB(USER32, ChangeDisplaySettingsW, 2, 0)
STUB(USER32, PeekMessageW, 5, 0)             /* nunca hay mensajes */
STUB(USER32, TranslateMessage, 1, 0)
STUB(USER32, DispatchMessageW, 1, 0)
STUB(USER32, IsDialogMessageW, 2, 0)
STUB(USER32, ShowWindow, 2, 0)
STUB(USER32, UpdateWindow, 1, 1)
STUB(USER32, MoveWindow, 6, 1)
STUB(USER32, SetWindowPos, 7, 1)
STUB(USER32, SetWindowLongW, 3, 0)
STUB(USER32, DestroyWindow, 1, 1)
STUB(USER32, BringWindowToTop, 1, 1)
STUB(USER32, SetForegroundWindow, 1, 1)
STUB(USER32, SetFocus, 1, HWND_MAIN)
STUB(USER32, GetFocus, 0, HWND_MAIN)
STUB(USER32, GetActiveWindow, 0, HWND_MAIN)
STUB(USER32, SetCapture, 1, 0)
STUB(USER32, ReleaseCapture, 0, 1)
STUB(USER32, MonitorFromWindow, 2, 0x5000u)
IMP(USER32, GetMonitorInfoW) {
    UNUSED_REGS; FIRST("USER32!GetMonitorInfoW");
    uint32_t mi = ARG(1);
    rect(mi + 4, 0, 0, SCR_W, SCR_H); rect(mi + 20, 0, 0, SCR_W, SCR_H); ST32(mi + 36, 1);  /* MONITORINFOF_PRIMARY */
    RET(2, 1);
}
IMP(USER32, GetCursorPos) { UNUSED_REGS; FIRST("USER32!GetCursorPos"); ST32(ARG(0), 0); ST32(ARG(0) + 4, 0); RET(1, 1); }
STUB(USER32, ClientToScreen, 2, 1)
STUB(USER32, ScreenToClient, 2, 1)
STUB(USER32, MapWindowPoints, 4, 0)
STUB(USER32, GetDC, 1, 0x3000u)
STUB(USER32, ReleaseDC, 2, 1)
STUB(USER32, DrawTextW, 5, 0)
STUB(USER32, keybd_event, 4, 0)
/* el teclado lo da la capa de mandos (sceCtrl) mas adelante; de momento nada pulsado */
STUB(USER32, GetKeyState, 1, 0)
STUB(USER32, GetAsyncKeyState, 1, 0)
IMP(USER32, GetRawInputDeviceList) { UNUSED_REGS; FIRST("USER32!GetRawInputDeviceList"); if (ARG(1)) ST32(ARG(1), 0); RET(3, 0); }
STUB(USER32, GetRawInputDeviceInfoA, 4, 0xFFFFFFFFu)
STUB(USER32, OpenClipboard, 1, 0)
STUB(USER32, CloseClipboard, 0, 1)
STUB(USER32, EmptyClipboard, 0, 1)
STUB(USER32, GetClipboardData, 1, 0)
STUB(USER32, SetClipboardData, 2, 0)
STUB(USER32, IsClipboardFormatAvailable, 1, 0)
STUB(USER32, CreateDialogParamW, 5, 0)
STUB(USER32, DialogBoxParamW, 5, 0)
STUB(USER32, EndDialog, 2, 1)
STUB(USER32, GetDlgItem, 2, 0)
STUB(USER32, GetDlgItemTextW, 4, 0)
STUB(USER32, SetDlgItemTextA, 3, 1)
STUB(USER32, SetDlgItemTextW, 3, 1)
IMP(USER32, MessageBoxW) {
    UNUSED_REGS; char t[256], c[128]; vr_w2a(ARG(1), t, sizeof t); vr_w2a(ARG(2), c, sizeof c);
    vr_log("  MessageBoxW [%s]: %s\n", c, t); RET(4, 1);  /* IDOK */
}
IMP(USER32, MessageBoxA) {
    UNUSED_REGS; vr_log("  MessageBoxA [%s]: %s\n", ARG(2) ? (const char *)P(ARG(2)) : "", ARG(1) ? (const char *)P(ARG(1)) : ""); RET(4, 1);
}
/* wsprintfW es cdecl con argumentos variables: quien llama limpia la pila. Solo %s %d %u %x */
IMP(USER32, wsprintfW) {
    UNUSED_REGS; FIRST("USER32!wsprintfW");
    uint16_t *o = P(ARG(0)); const uint16_t *f = P(ARG(1)); uint32_t ai = 2; int k = 0;
    for (; *f && k < 1000; f++) {
        if (*f != '%') { o[k++] = *f; continue; }
        f++;
        char b[16]; const char *s = b;
        if (*f == 's') { for (const uint16_t *w = P(ARG(ai++)); *w && k < 1000; w++) o[k++] = *w; continue; }
        else if (*f == 'd') snprintf(b, sizeof b, "%d", (int)ARG(ai++));
        else if (*f == 'u') snprintf(b, sizeof b, "%u", (unsigned)ARG(ai++));
        else if (*f == 'x') snprintf(b, sizeof b, "%x", (unsigned)ARG(ai++));
        else { b[0] = (char)*f; b[1] = 0; }
        while (*s) o[k++] = (uint8_t)*s++;
    }
    o[k] = 0;
    g_esp = esp + 4;
    return (uint32_t)k;
}

/* WINMM: mandos antiguos desconectados; MCI sin dispositivos */
STUB(WINMM, joyGetPos, 2, 167)    /* JOYERR_UNPLUGGED */
STUB(WINMM, joyGetPosEx, 2, 167)
STUB(WINMM, mciSendStringA, 4, 1)

/* WININET: sin conexion */
IMP(WININET, InternetGetConnectedState) { UNUSED_REGS; FIRST("WININET!InternetGetConnectedState"); if (ARG(0)) ST32(ARG(0), 0); RET(2, 0); }
STUB(WININET, InternetOpenA, 5, 0)
STUB(WININET, InternetCanonicalizeUrlA, 4, 0)
STUB(WININET, InternetCrackUrlA, 4, 0)
STUB(WININET, InternetConnectA, 8, 0)
STUB(WININET, HttpOpenRequestA, 8, 0)
STUB(WININET, HttpSendRequestA, 5, 0)
STUB(WININET, HttpQueryInfoA, 5, 0)
STUB(WININET, InternetReadFile, 4, 0)
STUB(WININET, InternetCloseHandle, 1, 1)
/* WS2_32: la red no esta lista (WSAStartup = ordinal 115, WSAGetLastError = 111) */
STUB(WS2_32, ord115, 2, 10091)    /* WSASYSNOTREADY */
STUB(WS2_32, ord111, 0, 10050)    /* WSAENETDOWN */
STUB(WS2_32, getaddrinfo, 4, 11001)
STUB(WS2_32, freeaddrinfo, 1, 0)

/* ole32: COM minimo; las clases concretas (CoCreateInstance) aun no existen */
STUB(ole32, CoInitialize, 1, 0)
IMP(ole32, CoTaskMemFree) { UNUSED_REGS; FIRST("ole32!CoTaskMemFree"); RET(1, 0); }
IMP(ole32, CoCreateFreeThreadedMarshaler) {
    UNUSED_REGS; FIRST("ole32!CoCreateFreeThreadedMarshaler");
    if (ARG(1)) ST32(ARG(1), 0);
    RET(2, 0x80004001u);  /* E_NOTIMPL */
}
IMP(ole32, CoCreateInstance) {
    UNUSED_REGS;
    const uint8_t *c = P(ARG(0));
    vr_log("  CoCreateInstance(clase %08x-%04x-%04x...) = no registrada\n", (unsigned)LD32(ARG(0)), c[4] | c[5] << 8, c[6] | c[7] << 8);
    if (ARG(4)) ST32(ARG(4), 0);
    RET(5, 0x80040154u);  /* REGDB_E_CLASSNOTREG */
}
