inicio:      
    mov al, 0b01        ; Configurar lectura en decimal  
    xor eax, eax        ; Limpiar registro para almacenar el número decimal
    xor ecx, ecx        ; Contador de bits (posición en el número)

leer:
    mov edx, DS         ; Dirección de almacenamiento  
    add edx, 4          ; Guardar en la posición 4  
    mov ecx, 0x0401     ; Leer 1 celda de 4 bytes  
    sys 0x1             ; Leer número desde teclado  

    mov ac, [edx]       ; Cargar número leído
    cmp ac, 1           ; Comparar con uno
    jp fin_ingreso      ; Si es positivo, termina la entrada

    cmp ac, 0           ; Comparar con cero
    jn fin_ingreso      ; Si es negativo, termina la entrada


    shl ac, ecx         ; Desplazar el bit según su posición
    add eax, ac         ; Sumar el bit desplazado al número final
    add ecx, 1          ; Incrementar la posición del bit
    jmp leer            ; Leer otro número

fin_ingreso:
    mov al, 0b01        ; Configurar salida en decimal  
    mov edx, DS         ; Dirección para almacenar el resultado  
    add edx, 4          
    mov [edx], eax      ; Guardar el número decimal calculado
    sys 0x2             ; Imprimir resultado  
    stop                ; Finalizar ejecución
