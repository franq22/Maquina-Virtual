INICIO:      
    MOV BX, #0          ; BX almacena el número en decimal  
    READ 0, 0           ; Leer número desde teclado en la celda 0  

    MOV CX, #0          ; Contador de bits
    MOV DX, #10         ; Dirección base donde guardaremos los bits

    MOV AC, 0[0]        ; Cargar número leído en AC
    CMP AC, #0          ; Si es 0, imprimir "0" y terminar
    JZ IMPRIMIR_CERO    

CONVERTIR:
    DIV AC, #2         ; División por 2 (Residuo en AC, Cociente en AC también)
    MOV DX[CX], AC     ; Guardar el residuo en la memoria (posición DX + CX)
    ADD CX, #1         ; Incrementar el contador de bits
    CMP AC, #0         ; Si el cociente es 0, terminamos
    JNZ CONVERTIR      

IMPRIMIR:
    SUB CX, #1         ; Restar 1 al contador de bits (para recorrer en orden inverso)
    MOV AC, DX[CX]     ; Recuperar el bit almacenado
    WRITE 1, AC        ; Imprimir bit
    CMP CX, #0         ; Si CX llega a 0, terminamos
    JNZ IMPRIMIR       

    STOP               ; Fin del programa

IMPRIMIR_CERO:
    MOV AC, #0         ; Escribir "0" si el número era 0
    WRITE 1, AC
    STOP
