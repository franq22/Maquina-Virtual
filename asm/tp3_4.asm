INICIO:
    MOV EBX, 0          ; EBX almacena el primer número
    READ 0, 0           ; Leer número desde teclado en la celda 0
    MOV ECX, 0          ; ECX almacena el segundo número
    READ 1, 0           ; Leer segundo número desde teclado en la celda 1
    MOV EAX, 0          ; Inicializar el resultado en 0

CUENTA:
    CMP ECX, #0         ; Si ECX == 0, terminamos
    JZ FIN              ; Saltar a FIN si terminamos la suma repetida

    ADD EAX, EBX        ; Sumar EBX (primer número) a EAX (resultado)
    SUB ECX, #1         ; Decrementar ECX (contador de repeticiones)
    JNZ CUENTA          ; Si ECX no es 0, repetir

FIN:
    WRITE 1, EAX        ; Imprimir resultado
    STOP                ; Fin del programa
