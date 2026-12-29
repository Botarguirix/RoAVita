/* Union del codigo del traductor directo con la capa nativa (Cortex-A9, Thumb-2). Registros: ver emit.c.
   sp es la pila del JUEGO dentro del codigo traducido; la de C se guarda en g_fs[13] y r9 = g_fs[14] = g_dtab.
   Convenio de C: uint64_t f(esp, ecx, edx), esp en el hueco de la vuelta; el esp final va en g_esp.
   r8, r9 y r12 son auxiliares del codigo traducido, y en C se conservan r8 y r9: sirven para guardar cosas durante una llamada. */
        .syntax unified
        .thumb
        .text
        .arch armv7-a
        .fpu neon
#define HSP 52
#define DTAB 56
.macro sym r, s
        movw \r, #:lower16:\s
        movt \r, #:upper16:\s
.endm
.macro fun n
        .p2align 3
        .global \n
        .type \n, %function
        .thumb_func
\n:
.endm

/* -DMEZCLA (solo para buscar fallos: unas funciones de gcc y otras directas): ademas pasan los registros que gcc deja en g_r y g_xmm */
.macro a_gcc                            /* eax ebx esi edi ebp y xmm0-1; usa r8, r9 */
#ifdef MEZCLA
        sym r8, g_r
        str r0, [r8]
        str r4, [r8, #4]
        str r5, [r8, #8]
        str r6, [r8, #12]
        str r7, [r8, #16]
        sym r8, g_xmm
        vstmia r8, {d0-d3}
#endif
.endm

/* desde C: ip = cuerpo de la funcion; r0 = esp, r1 = ecx, r2 = edx */
fun h_entry
        push {r4-r11, lr}
        sub sp, #4
        vpush {d8-d15}
        sym r10, g_fs
        sym r9, g_dtab
        str r9, [r10, #DTAB]
        sym r3, g_mxcsr                 /* stmxcsr y fnstcw las leen en linea (emit.c, rapida) */
        str r3, [r10, #40]
        sym r3, g_fpucw
        str r3, [r10, #60]
        sym r3, g_ftop                  /* x87 en linea */
        str r3, [r10, #12]
        sym r3, g_fpr
        str r3, [r10, #20]
        sym r3, g_fsw
        str r3, [r10, #28]
        sym r11, g_delta
        ldr r11, [r11]
        ldr r3, [r10, #HSP]
        push {r3, r4}
        str sp, [r10, #HSP]
        add r3, r0, #4
        mov r0, r1
        mov r1, r2                      /* edx */
        mov r2, r0                      /* ecx */
        movs r0, #0
#ifdef MEZCLA
        sym r8, g_xmm
        vldmia r8, {d0-d3}
        sym r8, g_r
        ldr r0, [r8]
        ldr r4, [r8, #4]
        ldr r5, [r8, #8]
        ldr r6, [r8, #12]
        ldr r7, [r8, #16]
#endif
        orr ip, ip, #1
        mov sp, r3
        blx ip                          /* el cuerpo empieza con push {lr}: la vuelta queda donde la deja x86 */
        mov r2, sp
        ldr r3, [r10, #HSP]
        mov sp, r3
        sym r3, g_esp
        str r2, [r3]
        pop {r3, r4}
        str r3, [r10, #HSP]
        vpop {d8-d15}
        add sp, #4
        pop {r4-r11, pc}

/* a una funcion de C con el convenio de las traducidas (ip): bl o salto de cola */
fun h_nat
        a_gcc
        mov r8, lr
        str lr, [sp, #-4]
        sub r0, sp, #4
        mov r3, r1
        mov r1, r2
        mov r2, r3
        ldr r3, [r10, #HSP]
        mov sp, r3
        blx ip
        sym r3, g_esp
        ldr r3, [r3]
        mov sp, r3
        bx r8

/* a rtn_XXXX (ip): esp apunta a los argumentos, sin vuelta; ret 0 y ret 4 */
fun h_rtn0
        mov r8, lr
        mov r9, sp
        mov r0, sp
        mov r3, r1
        mov r1, r2
        mov r2, r3
        ldr r3, [r10, #HSP]
        mov sp, r3
        blx ip
        mov sp, r9
        bx r8
fun h_rtn4
        mov r8, lr
        mov r9, sp
        mov r0, sp
        mov r3, r1
        mov r1, r2
        mov r2, r3
        ldr r3, [r10, #HSP]
        mov sp, r3
        blx ip
        add r9, r9, #4
        mov sp, r9
        bx r8

/* llamada indirecta: r3 = direccion x86. g_ictab recuerda los destinos: {direccion x86, a donde saltar, funcion de C para h_nat, 0}.
   Vale sin cerrojos porque el codigo traducido corre en un solo hilo (g_fs[13] tambien lo supone) */
fun h_icall
        sym ip, g_ictab
        ubfx r8, r3, #4, #10
        add ip, ip, r8, lsl #4
        ldrd r8, r9, [ip]
        cmp r8, r3
        bne 2f
        ldr ip, [ip, #8]
        bx r9
2:
        mov r9, lr
        mov r8, sp
        ldr ip, [r10, #HSP]
        mov sp, ip
        push {r0-r7}
        vpush {d0-d7}
        mov r4, r3
        mov r0, r3
        bl dispatch
        mov ip, r0
        sym r3, g_ictab
        ubfx r5, r4, #4, #10
        add r3, r3, r5, lsl #4
        sym r5, g_direct
        sub r5, ip, r5
        sym r6, g_direct_n
        cmp r5, r6
        ite lo
        addlo r6, ip, #8
        ldrhs r6, =h_nat
        orr r6, r6, #1
        ldr r5, =dispatch_miss          /* los metodos de Direct3D pasan por dispatch_miss, que mira g_dispatch_miss: no se recuerda */
        cmp r5, ip
        it ne
        stmiane r3, {r4, r6, ip}
        vpop {d0-d7}
        pop {r0-r7}
        sym r3, g_direct
        sub r3, ip, r3
        sym lr, g_direct_n
        cmp r3, lr
        bhs 1f
        add ip, ip, #8                  /* traducida: a su cuerpo, sin pasar por C */
        orr ip, ip, #1
        mov sp, r8
        mov lr, r9
        bx ip
1:
#ifdef MEZCLA
        push {r8, r9}
        a_gcc
        pop {r8, r9}
#endif
        str r9, [r8, #-4]
        sub r0, r8, #4
        mov r3, r1
        mov r1, r2
        mov r2, r3
        blx ip
        sym r3, g_esp
        ldr r3, [r3]
        mov sp, r3
        bx r9

/* instruccion rara: r3 = direccion del operando; detras del bl, 4 octetos con el codigo. Conserva registros, xmm e indicadores */
fun h_slow
        mrs ip, apsr
        ldr r9, [r10, #HSP]
        sub r9, r9, #208                /* sizeof(dstate) */
        stmia r9, {r0-r7}
        str sp, [r9, #52]
        str ip, [r9, #64]
        sym r8, h_df
        ldr ip, [r8]
        str ip, [r9, #68]
        add r8, r9, #80
        vstmia r8, {d0-d15}
        bic r8, lr, #1
        ldr r1, [r8]
        mov r2, r3
        mov r0, r9
        mov sp, r9
        bl dslow
        cmp r0, #0
        bne 2f
        sym r3, h_df
        ldr ip, [r9, #68]
        str ip, [r3]
        add r3, r9, #80
        vldmia r3, {d0-d15}
        ldr ip, [r9, #64]
        add lr, r8, #5
        ldr r3, [r9, #52]
        mov sp, r3
        ldmia r9, {r0-r7}
        msr APSR_nzcvq, ip
        bx lr
2:      ldr r1, [r8]
        mov r2, r8
        bl h_slow_mal

/* r3 = (int)d16 como cvttsd2si; quien llama guarda los indicadores si hacen falta (en r8: no tocarlo aqui). Ensucia ip, d17 e indicadores */
fun h_cvtt
        vmov.f64 d17, d0
        vcvt.s32.f64 s0, d16
        vmov r3, s0
        vmov.f64 d0, d17
        vcmp.f64 d16, d16
        vmrs APSR_nzcv, fpscr
        it vs
        movvs r3, #0x80000000
        mvn ip, #0x80000000
        cmp r3, ip
        it ne
        bxne lr
        vldr d17, 3f
        vcmp.f64 d16, d17
        vmrs APSR_nzcv, fpscr
        it ge
        movge r3, #0x80000000
        bx lr
        .p2align 3
3:      .double 2147483648.0

fun h_trap
        ldr ip, [r10, #HSP]
        mov sp, ip
        mov r0, r3
        bl TRAP
        b .

/* x87: r3 = direccion. No tocan los indicadores */
.macro cima r, t
        sym \t, g_ftop
        ldr \r, [\t]
.endm
.macro empuja                           /* r8 = hueco nuevo */
        cima r9, r8
        sub r9, r9, #1
        and r9, r9, #7
        str r9, [r8]
        sym r8, g_fpr
        add r8, r8, r9, lsl #3
.endm
.macro saca                             /* r8 = la cima que se va */
        cima r9, r8
        add ip, r9, #1
        and ip, ip, #7
        str ip, [r8]
        sym r8, g_fpr
        add r8, r8, r9, lsl #3
.endm
fun h_fld64
        empuja
        ldr r9, [r3]
        ldr ip, [r3, #4]
        str r9, [r8]
        str ip, [r8, #4]
        bx lr
fun h_fld32
        empuja
        ldr r9, [r3]
        vmov ip, s0
        vmov s0, r9
        vcvt.f64.f32 d16, s0
        vmov s0, ip
        vstr d16, [r8]
        bx lr
fun h_fstp64
        saca
        ldr r9, [r8]
        ldr ip, [r8, #4]
        str r9, [r3]
        str ip, [r3, #4]
        bx lr
fun h_fstp32
        saca
        vldr d16, [r8]
        vmov ip, s0
        vcvt.f32.f64 s0, d16
        vmov r9, s0
        vmov s0, ip
        str r9, [r3]
        bx lr

        .bss
        .p2align 4
        .global g_ictab
g_ictab: .space 16384
        .p2align 2
h_df:   .space 4
