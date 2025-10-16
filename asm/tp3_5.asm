INICIO:
    READ 0, 0       ; Leer número desde teclado en la celda 0
    MOV EBX, 0      ; EBX almacena el número ingresado
    MOV EBX, 0      ; Guardar el número leído en EBX
    MOV EAX, 1      ; Inicializar resultado en 1

FACTORIAL:
    CMP EBX, 1      ; Si el número es 0 o 1, el factorial es 1
    JZ FIN          
    MOV ECX, EBX    ; ECX será el contador decremental

CICLO:
    CMP ECX, 0      ; Si ECX == 0, terminamos
    JZ FIN          
    MOV AC, 0       ; Inicializar acumulador en 0
    MOV 2, EAX      ; Guardar el valor actual de EAX
    MOV 3, ECX      ; Guardar el multiplicador

CUENTA:
    CMP 3, 0        ; Si multiplicador es 0, terminamos la suma repetida
    JZ SIGUIENTE

    ADD AC, 2       ; Sumar el multiplicando al acumulador
    SUB 3, #1       ; Decrementar multiplicador
    JMP CUENTA      ; Repetir suma

SIGUIENTE:
    MOV EAX, AC     ; Guardar el resultado en EAX
    SUB ECX, #1     ; Decrementar ECX para la siguiente iteración
    JMP CICLO       ; Repetir hasta ECX = 0

FIN:
    WRITE 1, EAX    ; Imprimir resultado
    STOP            ; Fin del programa
