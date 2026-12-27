/* Banco del traductor directo: entrada y salida del codigo x86 original (MinGW i686). C: contexto en banco.c (ver struct cpu). */
        .intel_syntax noprefix
        .text
#define EAX_ 0
#define ECX_ 4
#define EDX_ 8
#define EBX_ 12
#define ESP_ 16
#define EBP_ 20
#define ESI_ 24
#define EDI_ 28
#define EIP_ 32
#define HESP 36
#define PUSHFP 40
#define TGT 44
#define FPV 48
#define XMM 64
#define SAVEX(i) movups [_C + XMM + 16*i], xmm##i
#define LOADX(i) movups xmm##i, [_C + XMM + 16*i]
        .globl _x86_run, _x86_done, _x86_abort, _h_stub, _h_common
_x86_run:
        push ebp; push ebx; push esi; push edi
        mov [_C + HESP], esp
        fninit
        fldcw [cw]
        jmp load
_h_stub:                                /* call desde la entrada parcheada de otra funcion */
        pop dword ptr [_C + TGT]
_h_common:
        mov [_C + EAX_], eax; mov [_C + ECX_], ecx; mov [_C + EDX_], edx; mov [_C + EBX_], ebx
        mov [_C + ESP_], esp; mov [_C + EBP_], ebp; mov [_C + ESI_], esi; mov [_C + EDI_], edi
        SAVEX(0); SAVEX(1); SAVEX(2); SAVEX(3); SAVEX(4); SAVEX(5); SAVEX(6); SAVEX(7)
        cld
        mov esp, [_C + HESP]
        sub esp, 12
        and esp, -16
        call _stub_c
        cmp dword ptr [_C + PUSHFP], 0
        je load
        fld qword ptr [_C + FPV]
load:
        LOADX(0); LOADX(1); LOADX(2); LOADX(3); LOADX(4); LOADX(5); LOADX(6); LOADX(7)
        mov eax, [_C + EAX_]; mov ecx, [_C + ECX_]; mov edx, [_C + EDX_]; mov ebx, [_C + EBX_]
        mov ebp, [_C + EBP_]; mov esi, [_C + ESI_]; mov edi, [_C + EDI_]
        cmp dword ptr [_g_paso], 0
        je 1f
        pushfd
        or dword ptr [esp], 0x100
        popfd
1:      mov esp, [_C + ESP_]
        jmp dword ptr [_C + EIP_]
_x86_done:
        mov [_C + EAX_], eax; mov [_C + ECX_], ecx; mov [_C + EDX_], edx; mov [_C + EBX_], ebx
        mov [_C + ESP_], esp; mov [_C + EBP_], ebp; mov [_C + ESI_], esi; mov [_C + EDI_], edi
        SAVEX(0); SAVEX(1); SAVEX(2); SAVEX(3); SAVEX(4); SAVEX(5); SAVEX(6); SAVEX(7)
        fnstsw ax                       /* st(0) al volver, si hay */
        and eax, 0x3800
        mov [_C + PUSHFP], eax
        jz 2f
        fstp qword ptr [_C + FPV]
2:
        mov eax, 1
        jmp out
_x86_abort:
        xor eax, eax
out:    mov esp, [_C + HESP]
        cld
        fninit
        pop edi; pop esi; pop ebx; pop ebp
        ret
        .data
cw:     .word 0x27F
