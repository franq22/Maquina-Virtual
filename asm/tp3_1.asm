INICIO:      
    mov al, 0b01        ; Configurar lectura en decimal  
    xor eax, eax        ; Limpiar registro para suma total
    xor ebx, ebx        ; Contador de números ingresados
    
LEER:     
    mov edx, DS         ; Dirección de almacenamiento  
    add edx, 4          ; Guardar en la posición 4  
    mov ecx, 0x0401     ; Leer 1 celda de 4 bytes  
    sys 0x1             ; Llamada al sistema para leer número  

    mov ac, [edx]       ; Cargar número leído  
    cmp ac, 0           ; Comparar con cero  
    jn fin_ingreso      ; Si es negativo, termina la entrada  

    add eax, ac         ; Sumar número al total  
    add ebx, 1          ; Incrementar contador de números ingresados  
    jmp leer            ; Leer el siguiente número  

FIN_INGRESO:
    cmp ebx, 0          ; Verificar si se ingresaron números  
    jz 34             ; Si no hay números, terminar ejecución  

    div eax, ebx        ; Calcular promedio (división entera)  

    add edx, 4          ; Dirección para almacenar el promedio  
    mov [edx], eax      ; Guardar promedio en memoria  

    mov al, 0b01        ; Configurar salida en decimal  
    mov ecx, 0x0401     ; 1 celda de 4 bytes  
    sys 0x2             ; Llamada al sistema para imprimir resultado  

stop:     
    stop                ; Finalizar ejecución  
