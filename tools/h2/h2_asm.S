/* Puente entre el codigo traducido y Windows (arnes de PC, H2). i686, MinGW (simbolos con _).
   Dos pilas por hilo:
     S1 = la pila real del hilo (la que conoce Windows): es la PILA EMULADA del juego (esp traducido).
          Las APIs reales corren sobre ella, asi que ven argumentos y direccion de vuelta donde esperan.
     S2 = pila aparte para el codigo C (traducido y del arnes), en h2t.s2_top.
   h2t (por hilo): +0 s2_top, +4 esp_out (esp emulado al volver), +8 fpret (double devuelto en st0), +16 has_fp, +20 eax guardado. */
        .intel_syntax noprefix
        .text

/* uint64_t h2_call_real(h2t *t, uint32_t emu_esp, uint32_t ecx, uint32_t edx, void *fn)
   Corre en S2. Pone esp = emu_esp (apunta al hueco de la direccion de vuelta, con los argumentos
   encima), escribe ahi la vuelta y salta a fn con ecx/edx. Al volver (ret N si es stdcall), guarda
   el esp resultante en t->esp_out y vuelve a S2. eax:edx = resultado de fn. */
        .globl _h2_call_real
_h2_call_real:
        push    ebp
        push    ebx
        push    esi
        push    edi
        mov     ebx, [esp+20]           /* t (ebx se conserva a traves de fn) */
        push    dword ptr [ebx]         /* s2_top anterior (llamadas anidadas por retrollamadas) */
        mov     esi, [esp+40]           /* fn */
        mov     eax, [esp+28]           /* emu_esp */
        mov     ecx, [esp+32]
        mov     edx, [esp+36]
        mov     [ebx], esp              /* s2_top = aqui */
        mov     esp, eax                /* a S1 */
        mov     dword ptr [esp], offset 1f
        jmp     esi
1:      mov     [ebx+4], esp            /* esp emulado tras la vuelta */
        /* si fn devolvio un double, esta en el st(0) REAL del x87 (funciones de extension de
           GameMaker, por ejemplo): se saca a t->fpret y el C lo mete en la pila x87 emulada.
           Con la pila real vacia (fxam: C3=1, C0=1) no devolvio double. */
        mov     [ebx+20], eax           /* fnstsw pisa ax */
        fxam
        fnstsw  ax
        and     ax, 0x4500
        cmp     ax, 0x4100
        je      2f
        fstp    qword ptr [ebx+8]
        mov     dword ptr [ebx+16], 1
        jmp     3f
2:      mov     dword ptr [ebx+16], 0
3:      mov     eax, [ebx+20]
        mov     esp, [ebx]              /* a S2 */
        pop     dword ptr [ebx]
        pop     edi
        pop     esi
        pop     ebx
        pop     ebp
        ret

/* Destino de los saltos de entrada que se escriben en cada funcion de la copia de .text:
   `call _h2_enter` (5 bytes). Windows (o cualquier codigo real) llama a una funcion del juego:
   [esp] = salto+5, [esp+4] = su direccion de vuelta, argumentos encima; ecx/edx pueden llevar
   argumentos. Se guarda el estado en S1 por debajo del marco, se pasa a S2, se ejecuta la funcion
   traducida (h2_enter_c) y se vuelve a quien llamo con el esp que deja su `ret N`. */
        .globl _h2_enter
_h2_enter:
        pop     eax                     /* salto+5; ahora [esp] = vuelta del que llama = esp emulado */
        push    ebp
        push    ebx
        push    esi
        push    edi
        push    ecx
        push    edx
        push    eax
        mov     ebp, esp                /* [ebp]=salto+5 +4 edx +8 ecx +12 edi +16 esi +20 ebx +24 ebp +28 = esp emulado */
        call    _h2_self                /* h2t* del hilo (lo crea la primera vez) */
        mov     ebx, eax
        mov     esp, [ebx]              /* a S2, por debajo de donde la dejo el nivel de fuera */
        and     esp, -16
        /* los registros guardados en S1 quedan POR DEBAJO del esp emulado: la funcion traducida
           monta ahi su marco y los pisa (un bufer local con "Received stats..." acabo en eip).
           Se copian a S2 antes de llamar, junto con la direccion de vuelta. */
        push    dword ptr [ebp+24]      /* ebp */
        push    dword ptr [ebp+20]      /* ebx */
        push    dword ptr [ebp+16]      /* esi */
        push    dword ptr [ebp+12]      /* edi */
        push    dword ptr [ebp+28]      /* direccion de vuelta del que llamo */
        sub     esp, 8
        lea     eax, [ebp+28]
        push    dword ptr [ebp+4]       /* edx */
        push    dword ptr [ebp+8]       /* ecx */
        push    eax                     /* esp emulado */
        push    dword ptr [ebp]         /* salto+5 */
        call    _h2_enter_c             /* eax:edx = resultado; t->esp_out = esp emulado tras ret N */
        add     esp, 24
        mov     ecx, [ebx+4]
        pop     esi                     /* direccion de vuelta */
        mov     [ecx-4], esi            /* justo por debajo del esp final: zona ya liberada (argumentos) */
        pop     edi
        pop     esi
        pop     ebx
        pop     ebp
        lea     esp, [ecx-4]
        ret
