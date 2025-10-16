\\DATA 10

main:
    ; Paso 1: Cargar dirección base del Param Segment
    MOV edx, 0           ; EDX = offset 0 (inicio)

    ; Paso 2: Cargar dirección del primer parámetro
    MOV cx, w[edx+10]   ; Leer puntero (offset) del primer string (asumimos máx 2 strings: 10 bytes para strings, 2 punteros)

    ; Paso 3: EDX = dirección absoluta del string
    ADD edx, cx          ; EDX = SS + offset leído → dirección del string real

    ; Paso 4: imprimir string en pantalla
    SYS 0x04              ; SYS 4 = STRING WRITE

    STOP
