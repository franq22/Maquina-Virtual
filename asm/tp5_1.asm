;push num1
;push num2
;call potencia
;add sp, 8
;devuelve en eax
null equ -1
texto equ "Hola"
potencia:   push bp
            mov bp, sp
            push ebx
            push ecx
            mov eax, 1
            mov ecx,[bp+12]
            mov ebx, [bp+8]

ciclo_pot:  cmp ebx, 0
            jz pot_fin
            mul eax,ecx
            sub ebx,1
            jmp ciclo_pot

pot_fin:    pop ecx
            pop ebx
            mov sp,bp
            pop bp
            ret

main:   push 2
        push 3 
        call potencia
        add sp, 8
        sys 0xF
        mov edx, ds
        add edx, 100
        mov [edx], eax 
        mov cl, 1
        mov ch, 4
        mov al, 1
        sys 2