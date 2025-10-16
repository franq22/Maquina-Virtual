#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <ctype.h>

#define MAX_PARAMS 16
#define DEFAULT_MEM_SIZE 16384
#define NUM_REGS 16

int mem_size;
uint8_t *memoria;
int32_t registros[NUM_REGS];
int running = 1;
int debug = 0;

const char *reg_names[NUM_REGS] = {
    "CS", "DS", "ES", "SS", "KS", "IP", "SP",
    "BP", "CC", "AC","EAX", "EBX", "ECX", "EDX", "EEX", "EFX"
};
const char *mnemonicos[32] = {
    "SYS", "JMP", "JZ", "JP", "JN", "JNZ", "JNP", "JNN",
    "NOT", NULL, NULL, "PUSH", "POP", "CALL", "RET", "STOP",
    "MOV", "ADD", "SUB", "SWAP", "MUL", "DIV", "CMP", "SHL",
    "SHR", "AND", "OR", "XOR", "LDL", "LDH", "RND", NULL
};

typedef struct {
    uint32_t valor;
    int reg_index; // -1 si no es registro
    int tam;
} Operando;

#define SEG_DESC_ENTRIES 8

typedef struct {
    uint16_t base;
    uint16_t size;
} Segmento;

Segmento tabla_segmentos[SEG_DESC_ENTRIES];

uint32_t leer32_be(uint8_t *ptr) {
    int32_t val = (ptr[0] << 24) | (ptr[1] << 16) |
              (ptr[2] << 8) | ptr[3];
    return val;
}

uint32_t leer16_be(uint8_t *ptr) {
    int32_t val = ((((uint16_t)ptr[0] << 8) | (uint16_t)ptr[1]) << 16 ) >> 16;
    return val;
}

uint32_t leer8_be(uint8_t *ptr) {
    int32_t val = (ptr[0] << 24) >> 24; // Sign extend
    return val;
}

void escribir32_be(uint8_t *ptr, uint32_t val) {
    ptr[0] = (val >> 24) & 0xFF;
    ptr[1] = (val >> 16) & 0xFF;
    ptr[2] = (val >> 8) & 0xFF;
    ptr[3] = val & 0xFF;
}

void escribir16_be(uint8_t *ptr, uint32_t val) {
    ptr[0] = (val >> 8) & 0xFF;
    ptr[1] = val & 0xFF;
}

void escribir8_be(uint8_t *ptr, uint32_t val) {
    ptr[0] = val;
}

Operando leer_operando(uint8_t tipo) {
    Operando op = {0, -1, 0};
    switch (tipo) {
        case 0:
            break;
        case 1: {
            uint8_t byte = memoria[tabla_segmentos[registros[5] >> 16].base + ((registros[5])++ & 0xFFFF)];
            uint8_t cod_reg = byte >> 4;
            uint8_t sec = (byte >> 2) & 0x03;
            op.reg_index = cod_reg;
            op.valor = sec;
            break;
        }
        case 2: {
            int16_t imm = (memoria[tabla_segmentos[registros[5] >> 16].base + ((registros[5])++ & 0xFFFF)] << 8) | memoria[tabla_segmentos[registros[5] >> 16].base + ((registros[5])++ & 0xFFFF)];
            op.valor = (imm << 16) >> 16; 
            break;
        }        
        case 3: {
            int16_t offset = (memoria[tabla_segmentos[registros[5] >> 16].base + ((registros[5])++ & 0xFFFF)] << 8) | memoria[tabla_segmentos[registros[5] >> 16].base + ((registros[5])++ & 0xFFFF)];
            uint8_t cod_reg = memoria[tabla_segmentos[registros[5] >> 16].base + ((registros[5]) & 0xFFFF)] >> 4;
            uint8_t tam = memoria[tabla_segmentos[registros[5] >> 16].base + ((registros[5])++ & 0xFFFF)] & 0x03;
            op.reg_index = cod_reg;
            op.valor = offset;
            op.tam = tam;
            break;
        }
    }
    return op;
}

void imprimir_operando(Operando op, uint8_t tipo) {
    switch (tipo) {
        case 0:
            break;
        case 1:
            if (op.reg_index != -1) {
                const char *base = reg_names[op.reg_index];
                char reg_code = base[1];  
                switch (op.valor) {
                    case 0: printf("%s", base); break;
                    case 1: printf("%cL", reg_code); break;
                    case 2: printf("%cH", reg_code); break;
                    case 3: printf("%cX", reg_code); break;
                }
            }
            break;
        case 2:
            printf("%d", (int32_t)op.valor);
            break;
        case 3:
            if (op.reg_index != -1) {
                const char *base = reg_names[op.reg_index];
                if (op.tam == 0) {
                    printf("l[ %s + %d ]", base, op.valor);
                } else if (op.tam == 2){
                    printf("w[ %s + %d ]", base, op.valor);
                } else if (op.tam == 3){
                    printf("b[ %s + %d ]", base, op.valor);
                }                
            } else {
                if (op.tam == 0) {
                    printf("l[ %d ]", op.valor);
                } else if (op.tam == 2){
                    printf("w[ %d ]", op.valor);
                } else if (op.tam == 3){
                    printf("b[ %d ]", op.valor);
                }
            }
            break;
    }
}


void jz(uint8_t tipo, Operando op) {
    if (registros[8] & 0x40000000) { // Z flag set
        uint32_t destino = 0;
        switch (tipo) {
            case 1:
                if (op.reg_index != -1 &&  op.reg_index != 1) {
                    switch (op.valor) {
                        case 0: destino = registros[op.reg_index] & 0xFFFF; break;
                        case 1: destino = registros[op.reg_index] & 0xFF; break;
                        case 2: destino = (registros[op.reg_index] >> 8) & 0xFF; break;
                        case 3: destino = registros[op.reg_index] & 0xFFFF; break;
                    }
                } else {
                    fprintf(stderr, "Error: registro no valido para salto\n");
                    running = 0;
                    return;
                }
                break;
            case 2:
                destino = op.valor;
                break;
            case 3: {
                uint32_t addr = tabla_segmentos[registros[0] >> 16].base + op.valor;
                if (op.reg_index != -1 && op.reg_index != 1) {
                    addr += registros[op.reg_index] & 0xFFFF;
                }
                if (op.tam == 0 && addr + 3 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer32_be(&memoria[addr]);
                } else if (op.tam == 2 && addr + 1 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer16_be(&memoria[addr]);
                } else if (op.tam == 3 && addr < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer8_be(&memoria[addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr);
                    running = 0;
                    return;
                }
                break;
            }
        }
        if (destino + tabla_segmentos[registros[0] >> 16].base <=
            tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
            registros[5] = registros[0] + destino;
        } else {
            fprintf(stderr, "Error: salto fuera de limites (0x%08X)", destino + tabla_segmentos[registros[0] >> 16].base);
            running = 0;
            return;
        }
    }
}

void jp(uint8_t tipo, Operando op) {
    if (!(registros[8] & 0x80000000) && !(registros[8] & 0x40000000)) { // N=0, Z=0
        uint32_t destino = 0;
        switch (tipo) {
            case 1:
                if (op.reg_index != -1 &&  op.reg_index != 1) {
                    switch (op.valor) {
                        case 0: destino = registros[op.reg_index] & 0xFFFF; break;
                        case 1: destino = registros[op.reg_index] & 0xFF; break;
                        case 2: destino = (registros[op.reg_index] >> 8) & 0xFF; break;
                        case 3: destino = registros[op.reg_index] & 0xFFFF; break;
                    }
                } else {
                    fprintf(stderr, "Error: registro no valido para salto\n");
                    running = 0;
                    return;
                }
                break;
            case 2:
                destino = op.valor;
                break;
            case 3: {
                uint32_t addr = tabla_segmentos[registros[0] >> 16].base + op.valor;
                if (op.reg_index != -1 && op.reg_index != 1) {
                    addr += registros[op.reg_index] & 0xFFFF;
                }
                if (op.tam == 0 && addr + 3 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer32_be(&memoria[addr]);
                } else if (op.tam == 2 && addr + 1 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer16_be(&memoria[addr]);
                } else if (op.tam == 3 && addr < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer8_be(&memoria[addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr);
                    running = 0;
                    return;
                }
                break;
            }
        }
        if (destino + tabla_segmentos[registros[0] >> 16].base <=
            tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
            registros[5] = registros[0] + destino;
        } else {
            fprintf(stderr, "Error: salto fuera de limites (0x%08X)", destino + tabla_segmentos[registros[0] >> 16].base);
            running = 0;
            return;
        }
    }
}

void jump_negativo(uint8_t tipo, Operando op) {
    if (registros[8] & 0x80000000) { // N flag set
        uint32_t destino = 0;
        switch (tipo) {
            case 1:
                if (op.reg_index != -1 &&  op.reg_index != 1) {
                    switch (op.valor) {
                        case 0: destino = registros[op.reg_index] & 0xFFFF; break;
                        case 1: destino = registros[op.reg_index] & 0xFF; break;
                        case 2: destino = (registros[op.reg_index] >> 8) & 0xFF; break;
                        case 3: destino = registros[op.reg_index] & 0xFFFF; break;
                    }
                } else {
                    fprintf(stderr, "Error: registro no valido para salto\n");
                    running = 0;
                    return;
                }
                break;
            case 2:
                destino = op.valor;
                break;
            case 3: {
                uint32_t addr = tabla_segmentos[registros[0] >> 16].base + op.valor;
                if (op.reg_index != -1 && op.reg_index != 1) {
                    addr += registros[op.reg_index] & 0xFFFF;
                }
                if (op.tam == 0 && addr + 3 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer32_be(&memoria[addr]);
                } else if (op.tam == 2 && addr + 1 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer16_be(&memoria[addr]);
                } else if (op.tam == 3 && addr < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer8_be(&memoria[addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr);
                    running = 0;
                    return;
                }
                break;
            }
        }
        if (destino + tabla_segmentos[registros[0] >> 16].base <=
            tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
            registros[5] = registros[0] + destino;
        } else {
            fprintf(stderr, "Error: salto fuera de limites (0x%08X)", destino + tabla_segmentos[registros[0] >> 16].base);
            running = 0;
            return;
        }
    }
}

void jnz(uint8_t tipo, Operando op) {
    if (!(registros[8] & 0x40000000)) {
        uint32_t destino = 0;
        switch (tipo) {
            case 1:
                if (op.reg_index != -1 &&  op.reg_index != 1) {
                    switch (op.valor) {
                        case 0: destino = registros[op.reg_index] & 0xFFFF; break;
                        case 1: destino = registros[op.reg_index] & 0xFF; break;
                        case 2: destino = (registros[op.reg_index] >> 8) & 0xFF; break;
                        case 3: destino = registros[op.reg_index] & 0xFFFF; break;
                    }
                } else {
                    fprintf(stderr, "Error: registro no valido para salto\n");
                    running = 0;
                    return;
                }
                break;
            case 2:
                destino = op.valor;
                break;
            case 3: {
                uint32_t addr = tabla_segmentos[registros[0] >> 16].base + op.valor;
                if (op.reg_index != -1 && op.reg_index != 1) {
                    addr += registros[op.reg_index] & 0xFFFF;
                }
                if (op.tam == 0 && addr + 3 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer32_be(&memoria[addr]);
                } else if (op.tam == 2 && addr + 1 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer16_be(&memoria[addr]);
                } else if (op.tam == 3 && addr < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer8_be(&memoria[addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr);
                    running = 0;
                    return;
                }
                break;
            }
        }
        if (destino + tabla_segmentos[registros[0] >> 16].base <=
            tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
            registros[5] = registros[0] + destino;
        } else {
            fprintf(stderr, "Error: salto fuera de limites (0x%08X)", destino + tabla_segmentos[registros[0] >> 16].base);
            running = 0;
            return;
        }
    }
}

void jnp(uint8_t tipo, Operando op) {
    if (registros[8] & 0x80000000 || registros[8] & 0x40000000) { // N=1 or Z=1
        uint32_t destino = 0;
        switch (tipo) {
            case 1:
                if (op.reg_index != -1 &&  op.reg_index != 1) {
                    switch (op.valor) {
                        case 0: destino = registros[op.reg_index] & 0xFFFF; break;
                        case 1: destino = registros[op.reg_index] & 0xFF; break;
                        case 2: destino = (registros[op.reg_index] >> 8) & 0xFF; break;
                        case 3: destino = registros[op.reg_index] & 0xFFFF; break;
                    }
                } else {
                    fprintf(stderr, "Error: registro no valido para salto\n");
                    running = 0;
                    return;
                }
                break;
            case 2:
                destino = op.valor;
                break;
            case 3: {
                uint32_t addr = tabla_segmentos[registros[0] >> 16].base + op.valor;
                if (op.reg_index != -1 && op.reg_index != 1) {
                    addr += registros[op.reg_index] & 0xFFFF;
                }
                if (op.tam == 0 && addr + 3 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer32_be(&memoria[addr]);
                } else if (op.tam == 2 && addr + 1 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer16_be(&memoria[addr]);
                } else if (op.tam == 3 && addr < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer8_be(&memoria[addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr);
                    running = 0;
                    return;
                }
                break;
            }
        }
        if (destino + tabla_segmentos[registros[0] >> 16].base <=
            tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
            registros[5] = registros[0] + destino;
        } else {
            fprintf(stderr, "Error: salto fuera de limites (0x%08X)", destino + tabla_segmentos[registros[0] >> 16].base);
            running = 0;
            return;
        }
    }
}

void jnn(uint8_t tipo, Operando op) {
    if (!(registros[8] & 0x80000000)) {
        uint32_t destino = 0;
        switch (tipo) {
            case 1:
                if (op.reg_index != -1 &&  op.reg_index != 1) {
                    switch (op.valor) {
                        case 0: destino = registros[op.reg_index] & 0xFFFF; break;
                        case 1: destino = registros[op.reg_index] & 0xFF; break;
                        case 2: destino = (registros[op.reg_index] >> 8) & 0xFF; break;
                        case 3: destino = registros[op.reg_index] & 0xFFFF; break;
                    }
                } else {
                    fprintf(stderr, "Error: registro no valido para salto\n");
                    running = 0;
                    return;
                }
                break;
            case 2:
                destino = op.valor;
                break;
            case 3: {
                uint32_t addr = tabla_segmentos[registros[0] >> 16].base + op.valor;
                if (op.reg_index != -1 && op.reg_index != 1) {
                    addr += registros[op.reg_index] & 0xFFFF;
                }
                if (op.tam == 0 && addr + 3 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer32_be(&memoria[addr]);
                } else if (op.tam == 2 && addr + 1 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer16_be(&memoria[addr]);
                } else if (op.tam == 3 && addr < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                    destino = leer8_be(&memoria[addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr);
                    running = 0;
                    return;
                }
                break;
            }
        }
        if (destino + tabla_segmentos[registros[0] >> 16].base <=
            tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
            registros[5] = registros[0] + destino;
        } else {
            fprintf(stderr, "Error: salto fuera de limites (0x%08X)", destino + tabla_segmentos[registros[0] >> 16].base);
            running = 0;
            return;
        }
    }
}

void jmp(uint8_t tipo, Operando op) {
    uint32_t destino = 0;
    switch (tipo) {
        case 1:
            if (op.reg_index != -1 &&  op.reg_index != 1) {
                switch (op.valor) {
                    case 0: destino = registros[op.reg_index] & 0xFFFF; break;
                    case 1: destino = registros[op.reg_index] & 0xFF; break;
                    case 2: destino = (registros[op.reg_index] >> 8) & 0xFF; break;
                    case 3: destino = registros[op.reg_index] & 0xFFFF; break;
                }
            } else {
                fprintf(stderr, "Error: registro no valido para salto\n");
                running = 0;
                return;
            }
            break;
        case 2:
            destino = op.valor;
            break;
        case 3: {
            uint32_t addr;
            if (op.reg_index != -1) {
                addr = tabla_segmentos[registros[op.reg_index] >> 16].base + (registros[op.reg_index] & 0xFF) + op.valor;
            } else {
                addr = tabla_segmentos[registros[0] >> 16].base + op.valor;
            }
            if (op.tam == 0 && addr + 3 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                destino = leer32_be(&memoria[addr]);
            } else if (op.tam == 2 && addr + 1 < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                destino = leer16_be(&memoria[addr]);
            } else if (op.tam == 3 && addr < tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
                destino = leer8_be(&memoria[addr]);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr);
                running = 0;
                return;
            }
            break;
        }
    }
    if (destino + tabla_segmentos[registros[0] >> 16].base <= tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size) {
        registros[5] = (registros[0] & 0xFFFF0000) + destino;
    } else {
        fprintf(stderr, "Error: salto fuera de limites (0x%08X)", destino + tabla_segmentos[registros[0] >> 16].base);
        running = 0;
    }
}

void mov(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {

    int32_t src_val = 0;

    if (tipoB == 1) {
        if (opB.reg_index != -1) {
            switch (opB.valor) {
                case 0:
                    src_val = registros[opB.reg_index];
                    break;
                case 1:
                    src_val = ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    src_val = (((registros[opB.reg_index] & 0xFF00) >> 8) << 24) >> 24;
                    break;
                case 3:
                    src_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            }
        } else {
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
    } else if (tipoB == 2) {
        src_val = opB.valor;
    } else if (tipoB == 3) {
        uint32_t src_addr;
        if (opB.reg_index != -1) {
            src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
            if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                src_val = leer32_be(&memoria[src_addr]);
            } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                src_val = leer16_be(&memoria[src_addr]);
            } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                src_val = leer8_be(&memoria[src_addr]);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                running = 0;
                return;
            }
        } else {
            src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
            if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                src_val = leer32_be(&memoria[src_addr]);
            } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                src_val = leer16_be(&memoria[src_addr]);
            } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                src_val = leer8_be(&memoria[src_addr]);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                running = 0;
                return;
            }
        }
    } else {
        fprintf(stderr, "Error: operando no permitido como fuente\n");
        running = 0;
        return;
    }

    if (tipoA == 1 && opA.reg_index != -1) {
        uint32_t *dest = &registros[opA.reg_index];

        switch (opA.valor) {
            case 0:
                *dest = src_val;
                break;
            case 1:
                *dest = (*dest & 0xFFFFFF00) | (src_val & 0xFF);
                break;
            case 2:
                *dest = (*dest & 0xFFFF00FF) | ((src_val & 0xFF) << 8);
                break;
            case 3:
                *dest = (*dest & 0xFFFF0000) | (src_val & 0xFFFF);
                break;
        }

    } else if (tipoA == 3) {
        uint32_t addr_a;
        if (opA.reg_index != -1) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                escribir32_be(&memoria[addr_a], src_val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                escribir16_be(&memoria[addr_a], src_val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                escribir8_be(&memoria[addr_a], src_val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else {
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                escribir32_be(&memoria[addr_a], src_val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                escribir16_be(&memoria[addr_a], src_val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                escribir8_be(&memoria[addr_a], src_val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }
    } else {
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
}

void add(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {

    int32_t src_val = 0;
    int32_t val;
    if (tipoB == 1) {
        if (opB.reg_index != -1) {
            switch (opB.valor) {
                case 0:
                    src_val = registros[opB.reg_index];
                    break;
                case 1:
                    src_val = ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    src_val = (((registros[opB.reg_index] & 0xFF00) >> 8) << 24) >> 24;
                    break;
                case 3:
                    src_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            }
        } else {
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
    } else if (tipoB == 2) {
        src_val = opB.valor;
    } else if (tipoB == 3) {
        uint32_t src_addr;
        if (opB.reg_index != -1) {
            src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
            if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                src_val = leer32_be(&memoria[src_addr]);
            } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                src_val = leer16_be(&memoria[src_addr]);
            } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                src_val = leer8_be(&memoria[src_addr]);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                running = 0;
                return;
            }
        } else {
            src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
            if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                src_val = leer32_be(&memoria[src_addr]);
            } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                src_val = leer16_be(&memoria[src_addr]);
            } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                src_val = leer8_be(&memoria[src_addr]);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                running = 0;
                return;
            }
        }
    } else {
        fprintf(stderr, "Error: operando no permitido como fuente\n");
        running = 0;
        return;
    }

    if (tipoA == 1 && opA.reg_index != -1) {
        int32_t *dest = &registros[opA.reg_index];

        switch (opA.valor) {
            case 0:
                *dest = *dest + src_val;
                val = *dest;
                break;
            case 1:
                {
                    uint8_t result = (*dest & 0xFF) + (src_val & 0xFF);
                    val = (int8_t) (result & 0xFF);
                    *dest = (*dest & 0xFFFFFF00) | (val & 0xFF);
                }
                break;
            case 2:
                {
                    uint8_t ah = (*dest & 0xFF00) >> 8;
                    uint8_t result = ah + (src_val & 0xFF);
                    val = (int8_t) (result & 0xFF);
                    *dest = (*dest & 0xFFFF00FF) | ((val << 8) & 0xFF00);
                }
                break;
            case 3:
                {
                    uint16_t result = (*dest & 0xFFFF) + (src_val & 0xFFFF);
                    val = (int16_t) (result & 0xFFFF);
                    *dest = (*dest & 0xFFFF0000) | (val & 0xFFFF);
                }
                break;
        }

    } else if (tipoA == 3) {
        uint32_t addr_a;
        if (opA.reg_index != -1) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer32_be(&memoria[addr_a]);
                val += src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val += src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val += src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else {
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer32_be(&memoria[addr_a]);
                val += src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val += src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val += src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }

    } else {
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
    registros[8] = 0;
    if (val < 0) registros[8] |= 0x80000000;
    if (val == 0) registros[8] |= 0x40000000;
}

void sub(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {

    int32_t src_val = 0;
    int32_t val;
    if (tipoB == 1) {
        if (opB.reg_index != -1) {
            switch (opB.valor) {
                case 0:
                    src_val = registros[opB.reg_index];
                    break;
                case 1:
                    src_val = ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    src_val = (((registros[opB.reg_index] & 0xFF00) >> 8) << 24) >> 24;
                    break;
                case 3:
                    src_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            }
        } else {
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
    } else if (tipoB == 2) {
        src_val = opB.valor;
    } else if (tipoB == 3) {
        uint32_t src_addr;
        if (opB.reg_index != -1) {
            src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
            if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                src_val = leer32_be(&memoria[src_addr]);
            } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                src_val = leer16_be(&memoria[src_addr]);
            } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                src_val = leer8_be(&memoria[src_addr]);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                running = 0;
                return;
            }
        } else {
            src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
            if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                src_val = leer32_be(&memoria[src_addr]);
            } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                src_val = leer16_be(&memoria[src_addr]);
            } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                src_val = leer8_be(&memoria[src_addr]);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                running = 0;
                return;
            }
        }
    } else {
        fprintf(stderr, "Error: operando no permitido como fuente\n");
        running = 0;
        return;
    }

    if (tipoA == 1 && opA.reg_index != -1) {
        int32_t *dest = &registros[opA.reg_index];

        switch (opA.valor) {
            case 0:
                *dest = *dest - src_val;
                val = *dest;
                break;
            case 1:
                {
                    uint8_t result = (*dest & 0xFF) - (src_val & 0xFF);
                    val = (int8_t) (result & 0xFF);
                    *dest = (*dest & 0xFFFFFF00) | val;
                }
                break;
            case 2:
                {
                    uint8_t ah = (*dest & 0xFF00) >> 8;
                    uint8_t result = ah - (src_val & 0xFF);
                    val = (int8_t) (result & 0xFF);
                    *dest = (*dest & 0xFFFF00FF) | (val << 8);
                }
                break;
            case 3:
                {
                    uint16_t result = (*dest & 0xFFFF) - (src_val & 0xFFFF);
                    val = (int16_t) (result & 0xFFFF);
                    *dest = (*dest & 0xFFFF0000) | (val & 0xFFFF);
                }
                break;
        }

    } else if (tipoA == 3) {
        uint32_t addr_a;
        if (opA.reg_index != -1) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer32_be(&memoria[addr_a]);
                val -= src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val -= src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val -= src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else {
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer32_be(&memoria[addr_a]);
                val -= src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val -= src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val -= src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }

    } else {
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
    registros[8] = 0;
    if (val < 0) registros[8] |= 0x80000000;
    if (val == 0) registros[8] |= 0x40000000;
}

void cmp(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {
    
    int32_t src_val = 0;
    int32_t val;
    if (tipoB == 1 ) {
        if (opB.reg_index != -1){
            switch (opB.valor) {
                case 0:
                    src_val = registros[opB.reg_index];
                    break;
                case 1:
                    src_val =  ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    src_val = (((registros[opB.reg_index] & 0xFF00) >> 8)<< 24) >> 24;
                    break;
                case 3:
                    src_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            } 
        }else{
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
        } else if (tipoB == 2 ) {
            src_val = opB.valor;
        }
        else if (tipoB == 3) {
            uint32_t src_addr;
            if (opB.reg_index != -1 ) {
                src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            } else{
                src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            }
        }
        else  {
            fprintf(stderr, "Error: operando no permitido como fuente\n");
            running = 0;
            return;
        }

    if (tipoA == 1 && opA.reg_index != -1) { // Destino es un registro
        int32_t *dest = &registros[opA.reg_index];
        

        switch (opA.valor) {
            case 0: // registro de 4 bytes
                val = *dest - src_val;
                break;
            case 1: // AL
                {
                    uint8_t result = (*dest & 0xFF) - (src_val & 0xFF);
                    val = (int8_t) (result & 0xFF);  // Para CC
                }
                break;
            case 2: // AH
                {
                    uint8_t ah = (*dest & 0xFF00) >> 8;
                    uint8_t result = ah - (src_val & 0xFF);
                    val = (int8_t) (result & 0xFF);  // Para CC
                }
                break;
            case 3: // AX
                {
                    uint16_t result = (*dest & 0xFFFF) - (src_val & 0xFFFF);
                    val = (int16_t) (result & 0xFFFF);  // Para CC
                }
                break;
        }

    } else if (tipoA == 3) { // Destino es memoria
        uint32_t addr_a;
        if (opA.reg_index != -1 ) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val -= src_val;
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val -= src_val;
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val -= src_val;
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else{
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val -= src_val;
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val -= src_val;
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val -= src_val;
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }

    } else  { 
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
    registros[8] = 0;
    if (val < 0) registros[8] |= 0x80000000;
    if (val == 0)         registros[8] |= 0x40000000;
}

void mul(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {
    
    int32_t src_val = 0;
    int32_t val;
    if (tipoB == 1 ) {
        if (opB.reg_index != -1){
            switch (opB.valor) {
                case 0:
                    src_val = registros[opB.reg_index];
                    break;
                case 1:
                    src_val =  ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    src_val = (((registros[opB.reg_index] & 0xFF00) >> 8)<< 24) >> 24;
                    break;
                case 3:
                    src_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            }  
        }else{
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
        } else if (tipoB == 2 ) {
            src_val = opB.valor;
        }
        else if (tipoB == 3) {
            uint32_t src_addr;
            if (opB.reg_index != -1 ) {
                src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            } else{
                src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            }
        }
        else  {
            fprintf(stderr, "Error: operando no permitido como fuente\n");
            running = 0;
            return;
        }

    if (tipoA == 1 && opA.reg_index != -1) { // Destino es un registro
        int32_t *dest = &registros[opA.reg_index];
        

        switch (opA.valor) {
            case 0: // registro de 4 bytes
                *dest = *dest * src_val;
                val = *dest;
                break;
            case 1: // AL
                {
                    uint8_t result = (*dest & 0xFF) * (src_val & 0xFF);
                    val = result & 0xFF;  // Para CC
                    *dest = (*dest & 0xFFFFFF00) | val;
                }
                break;
            case 2: // AH
                {
                    uint8_t ah = (*dest & 0xFF00) >> 8;
                    uint8_t result = ah * (src_val & 0xFF);
                    val = result & 0xFF;  // Para CC
                    *dest = (*dest & 0xFFFF00FF) | (val << 8);
                }
                break;
            case 3: // AX
                {
                    uint16_t result = (*dest & 0xFFFF) * (src_val & 0xFFFF);
                    val = result & 0xFFFF;  // Para CC
                    *dest = (*dest & 0xFFFF0000) | val;
                }
                break;
        }
    } else if (tipoA == 3) { // Destino es memoria
        uint32_t addr_a;
        if (opA.reg_index != -1 ) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val *= src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val *= src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val *= src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else{
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val *= src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val *= src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val *= src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }

    } else  { 
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
    registros[8] = 0;
    if (val < 0) registros[8] |= 0x80000000;
    if (val == 0)         registros[8] |= 0x40000000;
}

void division(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {
    
    int32_t src_val = 0;
    int32_t val;
    int32_t resto = 0;
    if (tipoB == 1 ) {
        if (opB.reg_index != -1){
            switch (opB.valor) {
                case 0:
                    src_val = registros[opB.reg_index];
                    break;
                case 1:
                    src_val =  ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    src_val = (((registros[opB.reg_index] & 0xFF00) >> 8)<< 24) >> 24;
                    break;
                case 3:
                    src_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            }  
        }else{
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
        } else if (tipoB == 2 ) {
            src_val = opB.valor;
        }
        else if (tipoB == 3) {
            uint32_t src_addr;
            if (opB.reg_index != -1 ) {
                src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            } else{
                src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            }
        }
        else  {
            fprintf(stderr, "Error: operando no permitido como fuente\n");
            running = 0;
            return;
        }
    
    if (src_val == 0) {
        fprintf(stderr, "Error: division por cero\n");
        running = 0;
        return;
    }

    if (tipoA == 1 && opA.reg_index != -1) { // Destino es un registro
        int32_t *dest = &registros[opA.reg_index];
        
        switch (opA.valor) {
            case 0: // registro de 4 bytes
                resto = *dest % src_val;
                *dest /= src_val;
                val = *dest;
                break;
            case 1: // AL
                {
                    if ((src_val & 0xFF) == 0) {
                        fprintf(stderr, "Error: division por cero\n");
                        running = 0;
                        return;
                    }
                    uint8_t al_val = (*dest & 0xFF);
                    uint8_t result = al_val / (src_val & 0xFF);
                    resto = al_val % (src_val & 0xFF);
                    val = result & 0xFF;  // Para CC
                    *dest = (*dest & 0xFFFFFF00) | val;
                }
                break;
            case 2: // AH
                {
                    if ((src_val & 0xFF) == 0) {
                        fprintf(stderr, "Error: division por cero\n");
                        running = 0;
                        return;
                    }
                    uint8_t ah = (*dest & 0xFF00) >> 8;
                    uint8_t result = ah / (src_val & 0xFF);
                    resto = ah % (src_val & 0xFF);
                    val = result & 0xFF;  // Para CC
                    *dest = (*dest & 0xFFFF00FF) | (val << 8);
                }
                break;
            case 3: // AX
                {
                    if ((src_val & 0xFFFF) == 0) {
                        fprintf(stderr, "Error: division por cero\n");
                        running = 0;
                        return;
                    }
                    uint16_t ax_val = (*dest & 0xFFFF);
                    uint16_t result = ax_val / (src_val & 0xFFFF);
                    resto = ax_val % (src_val & 0xFFFF);
                    val = result & 0xFFFF;  // Para CC
                    *dest = (*dest & 0xFFFF0000) | val;
                }
                break;
        }
    } else if (tipoA == 3) { // Destino es memoria
        uint32_t addr_a;
        int32_t mem_val;
        if (opA.reg_index != -1 ) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)){ 
                mem_val = leer32_be(&memoria[addr_a]);
                resto = mem_val % src_val;
                val = mem_val / src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                mem_val = leer16_be(&memoria[addr_a]);
                resto = mem_val % src_val;
                val = mem_val / src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                mem_val = leer8_be(&memoria[addr_a]);
                resto = mem_val % src_val;
                val = mem_val / src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else{
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                mem_val = leer32_be(&memoria[addr_a]);
                resto = mem_val % src_val;
                val = mem_val / src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                mem_val = leer16_be(&memoria[addr_a]);
                resto = mem_val % src_val;
                val = mem_val / src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                mem_val = leer8_be(&memoria[addr_a]);
                resto = mem_val % src_val;
                val = mem_val / src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }

    } else  { 
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
    
    // Guardar el resto de la división en registros[9]
    registros[9] = resto;
    
    // Actualizar registro de condición
    registros[8] = 0;
    if (val < 0) registros[8] |= 0x80000000;
    if (val == 0) registros[8] |= 0x40000000;
}

void op_and(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {

    int32_t src_val = 0;
    int32_t val;
    if (tipoB == 1 ) {
        if (opB.reg_index != -1){
            switch (opB.valor) {
                case 0:
                    src_val = registros[opB.reg_index];
                    break;
                case 1:
                    src_val =  ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    src_val = (((registros[opB.reg_index] & 0xFF00) >> 8)<< 24) >> 24;
                    break;
                case 3:
                    src_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            }  
        }else{
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
        } else if (tipoB == 2 ) {
            src_val = opB.valor;
        }
        else if (tipoB == 3) {
            uint32_t src_addr;
            if (opB.reg_index != -1 ) {
                src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                    src_val = (src_val << 16) >> 16;
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                    src_val = (src_val << 24) >> 24;
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            } else{
                src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                    src_val = (src_val << 16) >> 16; 
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                    src_val = (src_val << 24) >> 24;
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            }
        }
        else  {
            fprintf(stderr, "Error: operando no permitido como fuente\n");
            running = 0;
            return;
        }

    if (tipoA == 1 && opA.reg_index != -1) {
        int32_t *dest = &registros[opA.reg_index];

        switch (opA.valor) {
            case 0:
                *dest = *dest & src_val;
                val = *dest;
                break;
            case 1:
                {
                    uint8_t result = (*dest & 0xFF) & (src_val & 0xFF);
                    val = result & 0xFF;
                    *dest = (*dest & 0xFFFFFF00) | val;
                }
                break;
            case 2:
                {
                    uint8_t ah = (*dest & 0xFF00) >> 8;
                    uint8_t result = ah & (src_val & 0xFF);
                    val = result & 0xFF;
                    *dest = (*dest & 0xFFFF00FF) | (val << 8);
                }
                break;
            case 3:
                {
                    uint16_t result = (*dest & 0xFFFF) & (src_val & 0xFFFF);
                    val = result & 0xFFFF;
                    *dest = (*dest & 0xFFFF0000) | val;
                }
                break;
        }

    } else if (tipoA == 3) {
        uint32_t addr_a;
        if (opA.reg_index != -1 ) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val &= src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val &= src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val &= src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else{
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val &= src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val &= src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val &= src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }

    } else  {
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
    registros[8] = 0;
    if (val < 0) registros[8] |= 0x80000000;
    if (val == 0)         registros[8] |= 0x40000000;
}

void op_or(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {

    int32_t src_val = 0;
    int32_t val;
    if (tipoB == 1 ) {
        if (opB.reg_index != -1){
            switch (opB.valor) {
                case 0:
                    src_val = registros[opB.reg_index];
                    break;
                case 1:
                    src_val =  ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    src_val = (((registros[opB.reg_index] & 0xFF00) >> 8)<< 24) >> 24;
                    break;
                case 3:
                    src_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            }  
        }else{
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
        } else if (tipoB == 2 ) {
            src_val = opB.valor;
        }
        else if (tipoB == 3) {
            uint32_t src_addr;
            if (opB.reg_index != -1 ) {
                src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                    src_val = (src_val << 16) >> 16;
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                    src_val = (src_val << 24) >> 24;
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            } else{
                src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                    src_val = (src_val << 16) >> 16; 
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                    src_val = (src_val << 24) >> 24;
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            }
        }
        else  {
            fprintf(stderr, "Error: operando no permitido como fuente\n");
            running = 0;
            return;
        }

    if (tipoA == 1 && opA.reg_index != -1) {
        int32_t *dest = &registros[opA.reg_index];

        switch (opA.valor) {
            case 0:
                *dest = *dest | src_val;
                val = *dest;
                break;
            case 1:
                {
                    uint8_t result = (*dest & 0xFF) | (src_val & 0xFF);
                    val = result & 0xFF;
                    *dest = (*dest & 0xFFFFFF00) | val;
                }
                break;
            case 2:
                {
                    uint8_t ah = (*dest & 0xFF00) >> 8;
                    uint8_t result = ah | (src_val & 0xFF);
                    val = result & 0xFF;
                    *dest = (*dest & 0xFFFF00FF) | (val << 8);
                }
                break;
            case 3:
                {
                    uint16_t result = (*dest & 0xFFFF) | (src_val & 0xFFFF);
                    val = result & 0xFFFF;
                    *dest = (*dest & 0xFFFF0000) | val;
                }
                break;
        }

    } else if (tipoA == 3) {
        uint32_t addr_a;
        if (opA.reg_index != -1 ) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val |= src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val = (val << 16) >> 16; // Asegurar que es un valor de 2 bytes
                val |= src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val = (val << 24) >> 24; // Asegurar que es un valor de 1 byte
                val |= src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else{
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val |= src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val = (val << 16) >> 16; // Asegurar que es un valor de 2 bytes
                val |= src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val = (val << 24) >> 24; // Asegurar que es un valor de 1 byte
                val |= src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }
    } else  {
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
    registros[8] = 0;
    if (val < 0) registros[8] |= 0x80000000;
    if (val == 0)         registros[8] |= 0x40000000;
}

void op_xor(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {

    int32_t src_val = 0;
    int32_t val;
    if (tipoB == 1 ) {
        if (opB.reg_index != -1){
            switch (opB.valor) {
                case 0:
                    src_val = registros[opB.reg_index];
                    break;
                case 1:
                    src_val =  ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    src_val = (((registros[opB.reg_index] & 0xFF00) >> 8)<< 24) >> 24;
                    break;
                case 3:
                    src_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            }  
        }else{
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
        } else if (tipoB == 2) {
            src_val = opB.valor;
        }
        else if (tipoB == 3) {
            uint32_t src_addr;
            if (opB.reg_index != -1 ) {
                src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                    src_val = (src_val << 16) >> 16;
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                    src_val = (src_val << 24) >> 24;
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            } else{
                src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                    src_val = (src_val << 16) >> 16; 
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                    src_val = (src_val << 24) >> 24;
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            }
        }
        else {
            fprintf(stderr, "Error: operando no permitido como fuente\n");
            running = 0;
            return;
        }

    if (tipoA == 1 && opA.reg_index != -1) {
        int32_t *dest = &registros[opA.reg_index];

        switch (opA.valor) {
            case 0:
                *dest = *dest ^ src_val;
                val = *dest;
                break;
            case 1:
                {
                    uint8_t result = (*dest & 0xFF) ^ (src_val & 0xFF);
                    val = result & 0xFF;
                    *dest = (*dest & 0xFFFFFF00) | val;
                }
                break;
            case 2:
                {
                    uint8_t ah = (*dest & 0xFF00) >> 8;
                    uint8_t result = ah ^ (src_val & 0xFF);
                    val = result & 0xFF;
                    *dest = (*dest & 0xFFFF00FF) | (val << 8);
                }
                break;
            case 3:
                {
                    uint16_t result = (*dest & 0xFFFF) ^ (src_val & 0xFFFF);
                    val = result & 0xFFFF;
                    *dest = (*dest & 0xFFFF0000) | val;
                }
                break;
        }

    } else if (tipoA == 3) {
        uint32_t addr_a;
        if (opA.reg_index != -1 ) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val ^= src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val ^= src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val ^= src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else{
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val ^= src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val ^= src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {     
                val = leer8_be(&memoria[addr_a]);
                val ^= src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }

    } else {
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
    registros[8] = 0;
    if (val < 0) registros[8] |= 0x80000000;
    if (val == 0) registros[8] |= 0x40000000;
}

void op_shl(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {
    int32_t src_val = 0;
    int32_t val;
    
    if (tipoB == 1 ) {
        if (opB.reg_index != -1){
            switch (opB.valor) {
                case 0:
                    src_val = registros[opB.reg_index];
                    break;
                case 1:
                    src_val =  ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    src_val = (((registros[opB.reg_index] & 0xFF00) >> 8)<< 24) >> 24;
                    break;
                case 3:
                    src_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            }  
        }else{
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
    } else if (tipoB == 2) {
        src_val = opB.valor;
    }
    else if (tipoB == 3 ) {
        uint32_t src_addr;
            if (opB.reg_index != -1 ) {
                src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                    src_val = (src_val << 16) >> 16;
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                    src_val = (src_val << 24) >> 24;
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            } else{
                src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                    src_val = (src_val << 16) >> 16; 
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                    src_val = (src_val << 24) >> 24;
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            }
    }
    else {
        fprintf(stderr, "Error: operando no permitido como fuente\n");
        running = 0;
        return;
    }

    // Realizar la operación SHL en el destino
    if (tipoA == 1 && opA.reg_index != -1) { // Destino es un registro
        int32_t *dest = &registros[opA.reg_index];
        
        switch (opA.valor) {
            case 0: // registro de 4 bytes
                *dest = *dest << src_val;  
                val = *dest;
                break;
            case 1: // AL
                {
                    uint8_t al = *dest & 0xFF;
                    val = (al << src_val) & 0xFF;  
                    *dest = (*dest & 0xFFFFFF00) | val;  
                }
                break;
            case 2: // AH
                {
                    uint8_t ah = (*dest & 0xFF00) >> 8;  
                    val = (ah << src_val) & 0xFF;  
                    *dest = (*dest & 0xFFFF00FF) | (val << 8);  
                }
                break;
            case 3: // AX
                {
                    uint16_t ax = *dest & 0xFFFF;  
                    val = (ax << src_val) & 0xFFFF;  
                    *dest = (*dest & 0xFFFF0000) | val;  
                }
                break;
        }
    } else if (tipoA == 3) { // Destino es memoria
        uint32_t addr_a;
        if (opA.reg_index != -1 ) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val = val << src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val = val << src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val = val << src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else{
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val = val << src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val = val << src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val = val << src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }
    } else { 
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
    
    // Actualizar registro CC
    registros[8] = 0;
    if (val < 0) registros[8] |= 0x80000000;  // Bit de signo
    if (val == 0) registros[8] |= 0x40000000; // Bit de cero
}

void op_shr(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {
    int32_t src_val = 0;
    int32_t val;
    
    if (tipoB == 1 ) {
        if (opB.reg_index != -1){
            switch (opB.valor) {
                case 0:
                    src_val = registros[opB.reg_index];
                    break;
                case 1:
                    src_val =  ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    src_val = (((registros[opB.reg_index] & 0xFF00) >> 8)<< 24) >> 24;
                    break;
                case 3:
                    src_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            }  
        }else{
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
    } else if (tipoB == 2) {
        src_val = opB.valor;
    }
    else if (tipoB == 3) {
        uint32_t src_addr;
            if (opB.reg_index != -1 ) {
                src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                    src_val = (src_val << 16) >> 16;
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                    src_val = (src_val << 24) >> 24;
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            } else{
                src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                    src_val = (src_val << 16) >> 16; 
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                    src_val = (src_val << 24) >> 24;
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            }
    }
    else {
        fprintf(stderr, "Error: operando no permitido como fuente\n");
        running = 0;
        return;
    }

    // Realizar la operación SHR en el destino
    if (tipoA == 1 && opA.reg_index != -1) { // Destino es un registro
        int32_t *dest = &registros[opA.reg_index];
        
        switch (opA.valor) {
            case 0: // registro de 4 bytes
                *dest = *dest >> src_val;  
                val = *dest;
                break;
            case 1: // AL
                {
                    uint8_t al = *dest & 0xFF;
                    val = (al >> src_val) & 0xFF;  
                    *dest = (*dest & 0xFFFFFF00) | val;  
                }
                break;
            case 2: // AH
                {
                    uint8_t ah = (*dest & 0xFF00) >> 8;  
                    val = (ah >> src_val) & 0xFF;  
                    *dest = (*dest & 0xFFFF00FF) | (val << 8);  
                }
                break;
            case 3: // AX
                {
                    uint16_t ax = *dest & 0xFFFF;  
                    val = (ax >> src_val) & 0xFFFF;  
                    *dest = (*dest & 0xFFFF0000) | val;  
                }
                break;
        }
    } else if (tipoA == 3) { // Destino es memoria
        uint32_t addr_a;
        if (opA.reg_index != -1 ) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val = val >> src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val = val >> src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val = val >> src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else{
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val = val >> src_val;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val = val >> src_val;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val = val >> src_val;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }
    } else { 
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
    
    // Actualizar registro CC
    registros[8] = 0;
    if (val < 0) registros[8] |= 0x80000000;  // Bit de signo
    if (val == 0) registros[8] |= 0x40000000; // Bit de cero
}

void op_ldh(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {
    int32_t src_val = 0;
    int32_t val;
    
    if (tipoB == 1 ) {
        if (opB.reg_index != -1){
            switch (opB.valor) {
                case 0:
                    src_val = registros[opB.reg_index];
                    break;
                case 1:
                    src_val =  ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    src_val = (((registros[opB.reg_index] & 0xFF00) >> 8)<< 24) >> 24;
                    break;
                case 3:
                    src_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            } 
        }else{
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
    } else if (tipoB == 2) {
        src_val = opB.valor;
    }
    else if (tipoB == 3 ) {
        uint32_t src_addr;
            if (opB.reg_index != -1 ) {
                src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                    src_val = (src_val << 16) >> 16;
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                    src_val = (src_val << 24) >> 24;
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            } else{
                src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                    src_val = (src_val << 16) >> 16; 
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                    src_val = (src_val << 24) >> 24;
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            }
    }
    else {
        fprintf(stderr, "Error: operando no permitido como fuente\n");
        running = 0;
        return;
    }

    uint16_t src_lower = src_val & 0xFFFF;

    if (tipoA == 1 && opA.reg_index != -1) { // Destino es un registro
        int32_t *dest = &registros[opA.reg_index];
        
        switch (opA.valor) {
            case 0: // registro de 4 bytes
                *dest = (*dest & 0x0000FFFF) | (src_lower << 16);
                val = *dest;
                break;
            case 1: // AL - no tiene sentido cargar bytes altos en AL
                fprintf(stderr, "Error: LDH no es aplicable para AL\n");
                running = 0;
                return;
            case 2: // AH - no tiene sentido cargar bytes altos en AH
                fprintf(stderr, "Error: LDH no es aplicable para AH\n");
                running = 0;
                return;
            case 3: // AX - no tiene sentido cargar bytes altos en AX
                fprintf(stderr, "Error: LDH no es aplicable para AX\n");
                running = 0;
                return;
        }
    } else if (tipoA == 3) { // Destino es memoria
        uint32_t addr_a;
        if (opA.reg_index != -1 ) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val = (val & 0x0000FFFF) | (src_lower << 16);
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val = (val & 0x0000FFFF) | (src_lower << 16);
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val = (val & 0x0000FFFF) | (src_lower << 16);
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else{
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val = (val & 0x0000FFFF) | (src_lower << 16);
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val = (val & 0x0000FFFF) | (src_lower << 16);
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val = (val & 0x0000FFFF) | (src_lower << 16);
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }
    } else { 
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
}

void op_ldl(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {
    int32_t src_val = 0;
    int32_t val;
    
    if (tipoB == 1 ) {
        if (opB.reg_index != -1){
            switch (opB.valor) {
                case 0:
                    src_val = registros[opB.reg_index];
                    break;
                case 1:
                    src_val =  ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    src_val = (((registros[opB.reg_index] & 0xFF00) >> 8)<< 24) >> 24;
                    break;
                case 3:
                    src_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            }  
        }else{
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
    } else if (tipoB == 2) {
        src_val = opB.valor;
    }
    else if (tipoB == 3 ) {
        uint32_t src_addr;
           if (opB.reg_index != -1 ) {
                src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            } else{
                src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
                if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                    src_val = leer32_be(&memoria[src_addr]);
                } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer16_be(&memoria[src_addr]);
                } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    src_val = leer8_be(&memoria[src_addr]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                    running = 0;
                    return;
                }
            }
    }
    else {
        fprintf(stderr, "Error: operando no permitido como fuente\n");
        running = 0;
        return;
    }

    uint16_t src_lower = src_val & 0xFFFF;

    if (tipoA == 1 && opA.reg_index != -1) { // Destino es un registro
        int32_t *dest = &registros[opA.reg_index];
        
        switch (opA.valor) {
            case 0: // registro de 4 bytes
                *dest = (*dest & 0xFFFF0000) | src_lower;
                break;
            case 1: // AL
                *dest = (*dest & 0xFFFFFF00) | (src_lower & 0xFF);
                break;
            case 2: // AH
                *dest = (*dest & 0xFFFF00FF) | ((src_lower & 0xFF) << 8);
                break;
            case 3: // AX
                *dest = (*dest & 0xFFFF0000) | src_lower;
                break;
        }
    } else if (tipoA == 3) { // Destino es memoria
        uint32_t addr_a;
        if (opA.reg_index != -1 ) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val = (val & 0xFFFF0000) | src_lower;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val = (val & 0xFFFF0000) | src_lower;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val = (val & 0xFFFF0000) | src_lower;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else{
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                val = leer32_be(&memoria[addr_a]);
                val = (val & 0xFFFF0000) | src_lower;
                escribir32_be(&memoria[addr_a], val);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer16_be(&memoria[addr_a]);
                val = (val & 0xFFFF0000) | src_lower;
                escribir16_be(&memoria[addr_a], val);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer8_be(&memoria[addr_a]);
                val = (val & 0xFFFF0000) | src_lower;
                escribir8_be(&memoria[addr_a], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }
    } else { 
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
}

void op_rnd(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {
    int32_t max_val = 0;
    int32_t random_val;
    
    if (tipoB == 1 ) {
        if (opB.reg_index != -1){
            switch (opB.valor) {
                case 0:
                    max_val = registros[opB.reg_index];
                    break;
                case 1:
                    max_val =  ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                    break;
                case 2:
                    max_val = (((registros[opB.reg_index] & 0xFF00) >> 8)<< 24) >> 24;
                    break;
                case 3:
                    max_val = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                    break;
            }  
        }else{
            printf("Error: registro no valido\n");
            running = 0;
            return;
        }
    } else if (tipoB == 2) {
        max_val = opB.valor;
    }
    else if (tipoB == 3 ) {
        uint32_t src_addr;
            if (opB.reg_index != -1 ) {
                src_addr = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
            } else{
                src_addr = tabla_segmentos[registros[1] >> 16].base + opB.valor;
            }
            if (opB.tam == 0 && (src_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                max_val = leer32_be(&memoria[src_addr]);
            } else if (opB.tam == 2 && (src_addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                max_val = leer16_be(&memoria[src_addr]);
            } else if (opB.tam == 3 && (src_addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                max_val = leer8_be(&memoria[src_addr]);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", src_addr);
                running = 0;
                return;
            }
    }
    else {
        fprintf(stderr, "Error: operando no permitido como fuente\n");
        running = 0;
        return;
    }

    // Verificar que el valor máximo sea positivo
    if (max_val <= 0) {
        fprintf(stderr, "Error: el valor maximo debe ser positivo para RND\n");
        running = 0;
        return;
    }

    // Generar número aleatorio entre 0 y max_val
    random_val = rand() % (max_val + 1);

    // Almacenar el número aleatorio en el destino
    if (tipoA == 1 && opA.reg_index != -1) { // Destino es un registro
        int32_t *dest = &registros[opA.reg_index];
        
        switch (opA.valor) {
            case 0: // registro de 4 bytes
                *dest = random_val;
                break;
            case 1: // AL
                *dest = (*dest & 0xFFFFFF00) | (random_val & 0xFF);
                break;
            case 2: // AH
                *dest = (*dest & 0xFFFF00FF) | ((random_val & 0xFF) << 8);
                break;
            case 3: // AX
                *dest = (*dest & 0xFFFF0000) | (random_val & 0xFFFF);
                break;
        }
    } else if (tipoA == 3) { // Destino es memoria
        uint32_t addr = tabla_segmentos[1].base + opA.valor;  // DS + offset
        if (opA.reg_index != -1 ) {
            addr = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
        } else{
            addr = tabla_segmentos[registros[1] >> 16].base + opA.valor;
        }
        if (opA.tam == 0 && (addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
            escribir32_be(&memoria[addr], random_val);
        } else if (opA.tam == 2 && (addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
            escribir16_be(&memoria[addr], random_val);
        } else if (opA.tam == 3 && (addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
            escribir8_be(&memoria[addr], random_val);
        } else {
            fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr);
            running = 0;
            return;
        }
    } else { 
        fprintf(stderr, "Error: operando no permitido como destino\n");
        running = 0;
        return;
    }
}

void op_swap(uint8_t tipoA, uint8_t tipoB, Operando opA, Operando opB) {
    int32_t val_a = 0;
    int32_t val_b = 0;
    int32_t temp;
    
    if ((tipoA != 1 && tipoA != 3) || (tipoB != 1 && tipoB != 3)) {
        fprintf(stderr, "Error: SWAP solo funciona con registros o memoria\n");
        running = 0;
        return;
    }
    
    if (tipoA == 1 ) { // Operando A es un registro
        if (opA.reg_index == -1){
            fprintf(stderr, "Error: registro no valido\n");
            running = 0;
            return;
        }
        switch (opA.valor) {
            case 0:
                val_a = registros[opA.reg_index];
                break;
            case 1:
                val_a =  ((registros[opA.reg_index] & 0xFF) << 24) >> 24;
                break;
            case 2:
                val_a = (((registros[opA.reg_index] & 0xFF00) >> 8)<< 24) >> 24;
                break;
            case 3:
                val_a = ((registros[opA.reg_index] & 0xFFFF) << 16) >> 16;
                break;
        } 
    } else if (tipoA == 3) { // Operando A es memoria
        uint32_t addr_a;
        if (opA.reg_index != -1 ) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)){ 
                val_a = leer32_be(&memoria[addr_a]);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val_a = leer16_be(&memoria[addr_a]);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                val_a = leer8_be(&memoria[addr_a]);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else{
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                val_a = leer32_be(&memoria[addr_a]);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val_a = leer16_be(&memoria[addr_a]);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val_a = leer8_be(&memoria[addr_a]);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }
    }
    
    if (tipoB == 1) { // Operando B es un registro
        if (opB.reg_index == -1){
            fprintf(stderr, "Error: registro no valido\n");
            running = 0;
            return;
        }
        switch (opB.valor) {
            case 0:
                val_b = registros[opB.reg_index];
                break;
            case 1:
                val_b =  ((registros[opB.reg_index] & 0xFF) << 24) >> 24;
                break;
            case 2:
                val_b = (((registros[opB.reg_index] & 0xFF00) >> 8)<< 24) >> 24;
                break;
            case 3:
                val_b = ((registros[opB.reg_index] & 0xFFFF) << 16) >> 16;
                break;
        } 
    } else if (tipoB == 3) { // Operando B es memoria
        uint32_t addr_b;
            if (opB.reg_index != -1 ) {
                addr_b = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
                if (opB.tam == 0 && (addr_b + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)){ 
                    val_b = leer32_be(&memoria[addr_b]);
                } else if (opB.tam == 2 && (addr_b + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    val_b = leer16_be(&memoria[addr_b]);
                } else if (opB.tam == 3 && (addr_b < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    val_b = leer8_be(&memoria[addr_b]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_b);
                    running = 0;
                    return;
                }
            } else{
                addr_b = tabla_segmentos[registros[1] >> 16].base + opB.valor;
                if (opB.tam == 0 && (addr_b + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                    val_b = leer32_be(&memoria[addr_b]);
                } else if (opB.tam == 2 && (addr_b + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    val_b = leer16_be(&memoria[addr_b]);
                } else if (opB.tam == 3 && (addr_b < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    val_b = leer8_be(&memoria[addr_b]);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_b);
                    running = 0;
                    return;
                }
            }
    }
    
    temp = val_a;
    
    if (tipoA == 1 ) { // Operando A es un registro
        if (opA.reg_index == -1){
            fprintf(stderr, "Error: registro no valido\n");
            running = 0;
            return;
        }
        int32_t *dest_a = &registros[opA.reg_index];
        
        switch (opA.valor) {
            case 0: // registro de 4 bytes
                *dest_a = val_b;
                break;
            case 1: // AL
                *dest_a = (*dest_a & 0xFFFFFF00) | (val_b & 0xFF);
                break;
            case 2: // AH
                *dest_a = (*dest_a & 0xFFFF00FF) | ((val_b & 0xFF) << 8);
                break;
            case 3: // AX
                *dest_a = (*dest_a & 0xFFFF0000) | (val_b & 0xFFFF);
                break;
        }
    } else if (tipoA == 3) { // Operando A es memoria
        uint32_t addr_a;
        if (opA.reg_index != -1 ) {
            addr_a = tabla_segmentos[registros[opA.reg_index] >> 16].base + (registros[opA.reg_index] & 0xFFFF) + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)){ 
                escribir32_be(&memoria[addr_a], val_b);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                escribir16_be(&memoria[addr_a], val_b);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[opA.reg_index] >> 16].base + tabla_segmentos[registros[opA.reg_index] >> 16].size)) {
                escribir8_be(&memoria[addr_a], val_b);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        } else{
            addr_a = tabla_segmentos[registros[1] >> 16].base + opA.valor;
            if (opA.tam == 0 && (addr_a + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                escribir32_be(&memoria[addr_a], val_b);
            } else if (opA.tam == 2 && (addr_a + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                escribir16_be(&memoria[addr_a], val_b);
            } else if (opA.tam == 3 && (addr_a < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                escribir8_be(&memoria[addr_a], val_b);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_a);
                running = 0;
                return;
            }
        }
    }
    
    if (tipoB == 1 && opB.reg_index != -1) { // Operando B es un registro
        int32_t *dest_b = &registros[opB.reg_index];
        
        switch (opB.valor) {
            case 0: // registro de 4 bytes
                *dest_b = temp;
                break;
            case 1: // AL
                *dest_b = (*dest_b & 0xFFFFFF00) | (temp & 0xFF);
                break;
            case 2: // AH
                *dest_b = (*dest_b & 0xFFFF00FF) | ((temp & 0xFF) << 8);
                break;
            case 3: // AX
                *dest_b = (*dest_b & 0xFFFF0000) | (temp & 0xFFFF);
                break;
        }
    } else if (tipoB == 3) { // Operando B es memoria
        uint32_t addr_b;
            if (opB.reg_index != -1 ) {
                addr_b = tabla_segmentos[registros[opB.reg_index] >> 16].base + (registros[opB.reg_index] & 0xFFFF) + opB.valor;
                if (opB.tam == 0 && (addr_b + 3 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)){ 
                    escribir32_be(&memoria[addr_b], temp);
                } else if (opB.tam == 2 && (addr_b + 1 < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    escribir16_be(&memoria[addr_b], temp);
                } else if (opB.tam == 3 && (addr_b < tabla_segmentos[registros[opB.reg_index] >> 16].base + tabla_segmentos[registros[opB.reg_index] >> 16].size)) {
                    escribir8_be(&memoria[addr_b], temp);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_b);
                    running = 0;
                    return;
                }
            } else{
                addr_b = tabla_segmentos[registros[1] >> 16].base + opB.valor;
                if (opB.tam == 0 && (addr_b + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                    escribir32_be(&memoria[addr_b], temp);
                } else if (opB.tam == 2 && (addr_b + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    escribir16_be(&memoria[addr_b], temp);
                } else if (opB.tam == 3 && (addr_b < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                    escribir8_be(&memoria[addr_b], temp);
                } else {
                    fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr_b);
                    running = 0;
                    return;
                }
            }
    }
}

void op_not(uint8_t tipo, Operando op) {
    int32_t val;
    
    // Verificar que el operando sea válido (registro o memoria)
    if (tipo == 1 ) { // Operando es un registro
        if (op.reg_index == -1) {
            fprintf(stderr, "Error: registro no valido\n");
            running = 0;
            return;
        }
        int32_t *dest = &registros[op.reg_index];
        
        switch (op.valor) {
            case 0: // registro de 4 bytes
                val = ~(*dest);  
                *dest = val;
                break;
            case 1: // AL
                val = ~(*dest) & 0xFF;  
                *dest = (*dest & 0xFFFFFF00) | val;  
                break;
            case 2: // AH
                val = (~(*dest >> 8) & 0xFF);  
                *dest = (*dest & 0xFFFF00FF) | (val << 8);  
                break;
            case 3: // AX
                val = ~(*dest) & 0xFFFF;  
                *dest = (*dest & 0xFFFF0000) | val;  
                break;
        }
    } else if (tipo == 3) { // Operando es memoria
        uint32_t addr;
        if (op.reg_index != -1 ) {
            addr = tabla_segmentos[registros[op.reg_index] >> 16].base + (registros[op.reg_index] & 0xFFFF) + op.valor;
            if (op.tam == 0 && (addr + 3 < tabla_segmentos[registros[op.reg_index] >> 16].base + tabla_segmentos[registros[op.reg_index] >> 16].size)){ 
                val = leer32_be(&memoria[addr]);
                val = ~val;  // Negación bit a bit
                escribir32_be(&memoria[addr], val);
            } else if (op.tam == 2 && (addr + 1 < tabla_segmentos[registros[op.reg_index] >> 16].base + tabla_segmentos[registros[op.reg_index] >> 16].size)) {
                val = leer16_be(&memoria[addr]);
                val = ~val;  // Negación bit a bit
                escribir16_be(&memoria[addr], val);
            } else if (op.tam == 3 && (addr < tabla_segmentos[registros[op.reg_index] >> 16].base + tabla_segmentos[registros[op.reg_index] >> 16].size)) {
                val = leer8_be(&memoria[addr]);
                val = ~val;  // Negación bit a bit
                escribir8_be(&memoria[addr], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr);
                running = 0;
                return;
            }
        } else{
            addr = tabla_segmentos[registros[1] >> 16].base + op.valor;
            if (op.tam == 0 && (addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                val = leer32_be(&memoria[addr]);
                val = ~val;  // Negación bit a bit
                escribir32_be(&memoria[addr], val);
            } else if (op.tam == 2 && (addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer16_be(&memoria[addr]);
                val = ~val;  // Negación bit a bit
                escribir16_be(&memoria[addr], val);
            } else if (op.tam == 3 && (addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer8_be(&memoria[addr]);
                val = ~val;  // Negación bit a bit
                escribir8_be(&memoria[addr], val);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr);
                running = 0;
                return;
            }
        }
    } else {
        fprintf(stderr, "Error: operando no valido para NOT\n");
        running = 0;
        return;
    }
    
    // Actualizar registro CC
    registros[8] = 0;
    if (val < 0) registros[8] |= 0x80000000;  // Bit de signo
    if (val == 0) registros[8] |= 0x40000000; // Bit de cero
}

void op_push(uint8_t tipo, Operando op) {
    int32_t val = 0;

    // Obtener el valor del operando
    if (tipo == 1) { // registro
        if (op.reg_index == -1) {
            fprintf(stderr, "Error: registro no valido\n");
            running = 0;
            return;
        }
        switch (op.valor) {
            case 0: val = registros[op.reg_index]; break; // entero completo
            case 1: val = ((registros[op.reg_index] & 0xFF) << 24) >> 24; break; // AL
            case 2: val = (((registros[op.reg_index] >> 8) & 0xFF) << 24) >> 24; break; // AH
            case 3: val = ((registros[op.reg_index] & 0xFFFF) << 16) >> 16; break; // AX
        }
    } else if (tipo == 2) { // inmediato
        val = op.valor;
    } else if (tipo == 3) { // memoria
        uint32_t addr;
        if (op.reg_index != -1) {
            addr = tabla_segmentos[registros[op.reg_index] >> 16].base + (registros[op.reg_index] & 0xFFFF) + op.valor;
            if (op.tam == 0 && (addr + 3 < tabla_segmentos[registros[op.reg_index] >> 16].base + tabla_segmentos[registros[op.reg_index] >> 16].size)){ 
                val = leer32_be(&memoria[addr]);
            } else if (op.tam == 2 && (addr + 1 < tabla_segmentos[registros[op.reg_index] >> 16].base + tabla_segmentos[registros[op.reg_index] >> 16].size)) {
                val = leer16_be(&memoria[addr]);
            } else if (op.tam == 3 && (addr < tabla_segmentos[registros[op.reg_index] >> 16].base + tabla_segmentos[registros[op.reg_index] >> 16].size)) {
                val = leer8_be(&memoria[addr]);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr);
                running = 0;
                return;
            }
        } else {
            addr = tabla_segmentos[registros[1] >> 16].base + op.valor;
            if (op.tam == 0 && (addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                val = leer32_be(&memoria[addr]);
            } else if (op.tam == 2 && (addr + 1 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer16_be(&memoria[addr]);
            } else if (op.tam == 3 && (addr < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)) {
                val = leer8_be(&memoria[addr]);
            } else {
                fprintf(stderr, "Error: lectura de memoria fuera de limites (0x%08X)", addr);
                running = 0;
                return;
            }
        }
    } else {
        fprintf(stderr, "Error: tipo de operando no soportado para PUSH\n");
        running = 0;
        return;
    }

    // Paso 1: Decrementar SP
    registros[6] -= 4;

    // Paso 2: Verificar overflow
    if (tabla_segmentos[registros[3] >> 16].base + (((registros[6] & 0xFFFF) << 16) >> 16)< tabla_segmentos[registros[3] >> 16].base) {
        printf( "STACK OVERFLOW\n");
        running = 0;
        return;
    }

    // Paso 3 a 5: Guardar en big endian en la pila
    uint32_t addr = tabla_segmentos[registros[6] >> 16].base + (registros[6] & 0xFFFF);
    escribir32_be(&memoria[addr], val);

}

void op_pop(uint8_t tipo, Operando op) {
    uint32_t addr = tabla_segmentos[registros[6] >> 16].base + (registros[6] & 0xFFFF);
    if (addr + 3 >= tabla_segmentos[registros[3] >> 16].base + tabla_segmentos[registros[3] >> 16].size) {
    fprintf(stderr, "STACK UNDERFLOW\n");
    running = 0;
    return;
}

    int32_t val;
    val = leer32_be(&memoria[addr]);

    if (tipo == 1 && op.reg_index != -1) {
        switch (op.valor) {
            case 0: registros[op.reg_index] = val; break;
            case 1: registros[op.reg_index] = (registros[op.reg_index] & 0xFFFFFF00) | (val & 0xFF); break;
            case 2: registros[op.reg_index] = (registros[op.reg_index] & 0xFFFF00FF) | ((val & 0xFF) << 8); break;
            case 3: registros[op.reg_index] = (registros[op.reg_index] & 0xFFFF0000) | (val & 0xFFFF); break;
        }
    } else if (tipo == 3) {
        uint32_t dest_addr;
        if (op.reg_index != -1) {
            dest_addr = tabla_segmentos[registros[op.reg_index] >> 16].base + (registros[op.reg_index] & 0xFFFF) + op.valor;
            if (op.tam == 0 && (dest_addr + 3 < tabla_segmentos[registros[op.reg_index] >> 16].base + tabla_segmentos[registros[op.reg_index] >> 16].size)){ 
                escribir32_be(&memoria[dest_addr], val);
            } else {
                fprintf(stderr, "Error: escritura de memoria fuera de limites (0x%08X)", addr);
                running = 0;
                return;
            }
        } else {
            dest_addr = tabla_segmentos[registros[1] >> 16].base + op.valor;
            if (op.tam == 0 && (dest_addr + 3 < tabla_segmentos[registros[1] >> 16].base + tabla_segmentos[registros[1] >> 16].size)){ 
                escribir32_be(&memoria[dest_addr], val);
            } else {
                fprintf(stderr, "Error: escritura de memoria fuera de limites (0x%08X)", dest_addr);
                running = 0;
                return;
            }
        }
    } else {
        fprintf(stderr, "Error: destino no valido para POP\n");
        running = 0;
        return;
    }

    registros[6] += 4;
}

void op_call(uint8_t tipo, Operando op) {
    Operando ip_op = {0, 5, 0}; // Inicializar ip_op
    op_push(1, ip_op);
    jmp(tipo, op);
}

void op_ret(){
    Operando ip_op = {0, 5, 0}; // Inicializar ip_op
    op_pop(1, ip_op);
}

void op_sys(int num) {
    uint8_t modo = registros[10] & 0xFF;        // AL
    uint8_t celdas = registros[12] & 0xF;      // CL
    uint8_t tamanio = (registros[12] >> 8) & 0xF; // CH
    uint32_t base = registros[13] & 0xFFFF;              // EDX

        uint32_t dir = base + tabla_segmentos[registros[13] >> 16].base; 

        if (num == 1) { // READ
        for (int i = 0; i < celdas; i++) {
        uint32_t dir = base + (i * tamanio) + tabla_segmentos[registros[13] >> 16].base;
            printf("[%04X]: ", dir);
            int32_t dato;

            if (modo  & 0x10) {
                char bin[33];
                scanf("%s", bin);
                dato = (int32_t)strtol(bin, NULL, 2);  // lectura de binario como string
            }
            else if (modo & 0x08) scanf("%x", &dato);     // hexadecimal
            else if (modo & 0x04) scanf("%o", &dato);     // octal
            else if (modo & 0x02) dato = getchar();        // caracter (ASCII)
            else if (modo & 0x01) scanf("%d", &dato);                      // decimal
            
            if (dir + tamanio - 1 < (tabla_segmentos[registros[13] >> 16].base + tabla_segmentos[registros[13] >> 16].size) && dir >= tabla_segmentos[registros[13] >> 16].base) {
                if (tamanio == 4) {
                    escribir32_be(&memoria[dir], dato);
                } else if (tamanio == 2) {
                    escribir16_be(&memoria[dir], dato);
                } else if (tamanio == 1) {
                    escribir8_be(&memoria[dir], dato);
                }
            } else {
                fprintf(stderr, "Error: escritura fuera de rango (0x%X)\n", dir);
                running = 0;
                return;
            }
        }
        } else if (num == 2) { // WRITE
            for (int i = 0; i < celdas; i++) {
            
            uint32_t dir = base + (i * tamanio) + tabla_segmentos[registros[13] >> 16].base;
            if (dir + tamanio - 1 < (tabla_segmentos[registros[13] >> 16].base + tabla_segmentos[registros[13] >> 16].size) && dir >= tabla_segmentos[registros[13] >> 16].base) {
                int32_t dato = 0;
                if (tamanio == 4) {
                    dato = leer32_be(&memoria[dir]);
                } else if (tamanio == 2) {
                    dato = leer16_be(&memoria[dir]);
                } else if (tamanio == 1) {
                    dato = leer8_be(&memoria[dir]);
                }

                if (tamanio == 1) dato = (int8_t)(dato & 0xF);
                else if (tamanio == 2) dato = (int16_t)(dato & 0xFF);
        
                printf("[%04X]: ", dir);
                if (modo & 0x10) { // binario
                    int bits = tamanio * 8; 
                    printf("0b");
                    for (int j = bits - 1; j >= 0; j--) {
                        printf("%d", (dato >> j) & 1);
                    }
                }
                if (modo & 0x08) printf("%X ", dato);    // hexadecimal
                if (modo & 0x04) printf("%o ", dato);    // octal
                if (modo & 0x02) {                    // caracter
                    char c = (char)(dato & 0xFF);
                    if (isprint(c)) printf("char: %c ", c);
                    else printf(".\n");
                }
                if (modo & 0x01) printf("%d ", dato);                     //  decimal  
                printf("\n");     
            } else {
                fprintf(stderr, "Error: lectura fuera de rango (0x%X)\n", dir);
                running = 0;
                return;
            }
        }
        } else if (num == 3) { // STRING READ
            uint32_t dir = (registros[13] & 0xFFFF) + tabla_segmentos[registros[13] >> 16].base; // EDX
            int16_t limite = registros[12] & 0xFFFF; // CX
            char buffer[1024];

            if (limite == -1 || limite > 1023) limite = 1023;

            fgets(buffer, limite + 1, stdin);  // +1 para incluir el null terminator

            size_t len = strnlen(buffer, limite + 1);
            if (dir + len < tabla_segmentos[registros[13] >> 16].base + tabla_segmentos[registros[13] >> 16].size  && dir >= tabla_segmentos[registros[13] >> 16].base) {
                // Escribir byte por byte el string
                for (size_t j = 0; j < len; j++) {
                    escribir8_be(&memoria[dir + j], buffer[j]);
                }
                escribir8_be(&memoria[dir + len - 1], 0); // Null terminator
            } else {
                fprintf(stderr, "Error: escritura fuera de rango (0x%X)", dir);
                running = 0;
                return;
            }

        } else if (num == 4) { // STRING WRITE
            uint32_t dir = (registros[13] & 0xFFFF) + tabla_segmentos[registros[13] >> 16].base; // EDX
            if (dir >= tabla_segmentos[registros[13] >> 16].base + tabla_segmentos[registros[13] >> 16].size || dir < tabla_segmentos[registros[13] >> 16].base) {
                fprintf(stderr, "Error: lectura fuera de rango (0x%X)", dir);
                running = 0;
                return;
            }
            int cant = 0;
            while (dir < tabla_segmentos[registros[13] >> 16].base + tabla_segmentos[registros[13] >> 16].size  && cant < 256) {
                uint8_t byte = leer8_be(&memoria[dir]);
                if (byte == 0) break;
                putchar(byte);
                dir++;
                cant++;
            }

        } else if (num == 7) { // CLEAR SCREEN
            #ifdef _WIN32
                system("cls");
            #else
                system("clear");
            #endif

        } else if (num == 0xF) { // BREAKPOINT
                FILE *fp = fopen("imagen.vmi", "wb");
                if (!fp) {
                    fprintf(stderr, "Error: no se pudo abrir archivo \n");
                    running = 0;
                    return;
                }

                // 1. Header: "VMI25", version 1, tamaño de memoria en KiB
                fwrite("VMI25", 1, 5, fp);
                uint8_t version = 1;
                fwrite(&version, 1, 1, fp);
                uint16_t tam_kib = mem_size / 1024;
                fwrite(&tam_kib, sizeof(uint16_t), 1, fp);

                // 2. Registros (16 x int32_t)
                for (int i = 0; i < 16; i++) {
                    uint8_t buf[4];
                    buf[0] = (registros[i] >> 24) & 0xFF;
                    buf[1] = (registros[i] >> 16) & 0xFF;
                    buf[2] = (registros[i] >> 8) & 0xFF;
                    buf[3] = registros[i] & 0xFF;
                    fwrite(buf, 1, 4, fp);
                }

                // 3. Tabla de segmentos (8 x Segmento)
                for (int i = 0; i < 8; i++) {
                    uint8_t buf[2];
                    buf[0] = (tabla_segmentos[i].base >> 8) & 0xFF;
                    buf[1] = tabla_segmentos[i].base & 0xFF;
                    fwrite(buf, 1, 2, fp);
                    buf[0] = (tabla_segmentos[i].size >> 8) & 0xFF;
                    buf[1] = tabla_segmentos[i].size & 0xFF;
                    fwrite(buf, 1, 2, fp);
                }

                // 4. Memoria principal
                fwrite(memoria, 1, mem_size, fp);

                fclose(fp);
        } else {
                    fprintf(stderr, "Error: tipo SYS no soportado (%d)\n", num);
                    running = 0;
                    return;
                }
            
}

void decodificar_ejecutar(uint8_t *mem, uint32_t fin_codigo) {
    srand(time(NULL));

    while (running && (tabla_segmentos[registros[5] >> 16].base + ( (registros[5]) & 0xFFFF ) ) < fin_codigo) {
        uint32_t current_pc = tabla_segmentos[registros[0] >> 16].base + ((registros[5]) & 0xFFFF);
        uint8_t byte1 = memoria[tabla_segmentos[registros[0] >> 16].base + ((registros[5])++ & 0xFFFF)];
        uint8_t tipoB = (byte1 >> 6) & 0x03;
        uint8_t tipoA = (byte1 >> 4) & 0x03;
        uint8_t opcode = byte1 & 0x1F;

        Operando opB = leer_operando(tipoB);
        Operando opA = leer_operando(tipoA);

        if (debug) {
            uint32_t inst_start = current_pc;
            uint32_t inst_end = tabla_segmentos[registros[5] >> 16].base + ((registros[5]) & 0xFFFF);
            printf("[%04X]", inst_start);
        
            for (uint32_t i = inst_start; i < inst_end; i++) {
                printf(" %02X", memoria[i]);
            }
        
            printf(" | %-4s ", mnemonicos[opcode] ? mnemonicos[opcode] : "???");
        
            if (tipoA != 0) {
                imprimir_operando(opA, tipoA);
                if (tipoB != 0) {
                    printf(", ");
                    imprimir_operando(opB, tipoB);
                }
            } else if (tipoB != 0) {
                imprimir_operando(opB, tipoB);
            }
            
        
            printf("\n");

        }
        
        switch (opcode) {
            case 0x00: op_sys(opB.valor); break;
            case 0x01: jmp(tipoB, opB); continue;
            case 0x02: jz(tipoB, opB); continue;
            case 0x03: jp(tipoB, opB); continue;
            case 0x04: jump_negativo(tipoB, opB); continue;
            case 0x05: jnz(tipoB, opB); continue;
            case 0x06: jnp(tipoB, opB); continue;
            case 0x07: jnn(tipoB, opB); continue;
            case 0x08: op_not(tipoB, opB); break;
            case 0x0B: op_push(tipoB, opB); break;
            case 0x0C: op_pop(tipoB, opB); break;
            case 0x0D: op_call(tipoB, opB); continue; 
            case 0x0E: op_ret(); continue;
            case 0x0F: running = 0; break;
            case 0x10: mov(tipoA, tipoB, opA, opB ); break;
            case 0x11: add(tipoA, tipoB, opA, opB ); break;
            case 0x12: sub(tipoA, tipoB, opA, opB ); break;
            case 0x13: op_swap(tipoA, tipoB, opA, opB ); break;
            case 0x14: mul(tipoA, tipoB, opA, opB ); break;
            case 0x15: division(tipoA, tipoB, opA, opB ); break;
            case 0x16: cmp(tipoA, tipoB, opA, opB ); break;
            case 0x17: op_shl(tipoA, tipoB, opA, opB ); break;
            case 0x18: op_shr(tipoA, tipoB, opA, opB ); break;
            case 0x19: op_and(tipoA, tipoB, opA, opB ); break;
            case 0x1A: op_or(tipoA, tipoB, opA, opB ); break;
            case 0x1B: op_xor(tipoA, tipoB, opA, opB ); break;
            case 0x1C: op_ldl(tipoA, tipoB, opA, opB ); break;
            case 0x1D: op_ldh(tipoA, tipoB, opA, opB ); break;
            case 0x1E: op_rnd(tipoA, tipoB, opA, opB ); break;
            default:
                printf("Instruccion desconocida: 0x%02X\n", opcode);
                running = 0;
                break;
        }
    }
}

void cargar_vmi(const char *archivo_vmi) {
    FILE *f = fopen(archivo_vmi, "rb");
    if (!f) {
        printf("Error al abrir archivo VMI");
        exit(1);
    }

    uint8_t header[8];
    if (fread(header, 1, 8, f) != 8 || memcmp(header, "VMI25", 5) != 0 || header[5] != 1) {
        printf("Error: archivo VMI invalido\n");
        fclose(f);
        exit(1);
    }

    uint16_t mem_kib = (header[6] << 8) | header[7];
    size_t tam_mem = mem_kib * 1024;
    memoria = malloc(tam_mem);
    
    if (!memoria) {
        printf( "Error al asignar memoria VMI\n");
        fclose(f);
        exit(1);
    }


    for (int i = 0; i < 16; i++) {
        uint8_t buf[4];
        fread(buf, 1, 4, f);
        registros[i] = (buf[0] << 24) | (buf[1] << 16) | (buf[2] << 8) | buf[3];
    }


    for (int i = 0; i < 8; i++) {
        uint8_t buf[2];
        fread(buf, 1, 2, f);
        tabla_segmentos[i].base = (buf[0] << 8) | buf[1];
        fread(buf, 1, 2, f);
        tabla_segmentos[i].size = (buf[0] << 8) | buf[1];
    }


    fread(memoria, 1, tam_mem, f);   
    fclose(f);
}

int main(int argc, char *argv[]) {
    char *archivo_vmx = NULL;
    char *archivo_vmi = NULL;
    char *raw_params[MAX_PARAMS];
    int version = 1;
    int param_offset = 0;
    int params[MAX_PARAMS];
    int param_count = 0;

    mem_size = DEFAULT_MEM_SIZE;
    int i = 1;
    while ( i < argc ) {
        if (strncmp(argv[i], "m=", 2) == 0) {
            mem_size = atoi(argv[i] + 2) * 1024;
        } else if (strcmp(argv[i], "-d") == 0) {
            debug = 1;
        } else if (strcmp(argv[i], "-p") == 0) {
            param_offset = i + 1;
            i++;
            while (param_offset < argc && param_count < MAX_PARAMS) {
                raw_params[param_count++] = argv[param_offset++];
                i++;
            }
        } else if (strstr(argv[i], ".vmx")) {
            archivo_vmx = argv[i];
        } else if (strstr(argv[i], ".vmi")) {
            archivo_vmi = argv[i];
        }
        i++; 
    }


    if (!archivo_vmx && !archivo_vmi) {
        fprintf(stderr, "Error: se requiere al menos un archivo .vmx o vmi para ejecutar.\n");
        return 1;
    } 
    if (archivo_vmx){
    FILE *f = fopen(archivo_vmx, "rb");
    if (!f) {
        perror("Error al abrir el archivo");
        return 1;
    }

    uint8_t header[18];
    if (fread(header, 1, 6, f) != 6) {
        fprintf(stderr, "Error: archivo muy pequeño para contener cabecera valida.\n");
        fclose(f);
        return 1;
    }

    if (memcmp(header, "VMX25", 5) != 0) {
        fprintf(stderr, "Error: identificador invalido (se esperaba VMX25).\n");
        fclose(f);
        return 1;
    }

    version = header[5];

    if (version == 1) {
        if (fread(header + 6, 1, 2, f) != 2) {
            fprintf(stderr, "Error: encabezado incompleto para version 1.\n");
            fclose(f);
            return 1;
        }

        uint16_t tam_codigo = (header[6] << 8) | header[7];
        memoria = calloc(1, mem_size);
        if (!memoria) {
            fprintf(stderr, "Error: no se pudo asignar memoria.\n");
            fclose(f);
            return 1;
        }
        if (tam_codigo + 8 > mem_size) {
            fprintf(stderr, "Error: codigo demasiado grande para la memoria disponible.\n");
            fclose(f);
            return 1;
        }
        if (fread(memoria, 1, tam_codigo, f) != tam_codigo) {
            fprintf(stderr, "Error: no se pudo leer el código completo.\n");
            fclose(f);
            return 1;
        }
        tabla_segmentos[0].base = 0; // CODE
        tabla_segmentos[0].size = tam_codigo;
        tabla_segmentos[1].base = tam_codigo; // DATA
        tabla_segmentos[1].size = mem_size - tam_codigo;
        registros[0] = 0x00000000;
        registros[5] = registros[0];
        registros[1] =  0x00010000;
        decodificar_ejecutar(memoria, tam_codigo);
    } else if (version == 2) {
        if (fread(header + 6, 1, 12, f) != 12) {
            fprintf(stderr, "Error: encabezado incompleto para version 2.\n");
            fclose(f);
            return 1;
        }
        
        uint16_t tam_codigo = (header[6] << 8) | header[7];
        uint16_t tam_data  = (header[8] << 8) | header[9];
        uint16_t tam_extra = (header[10] << 8) | header[11];
        uint16_t tam_stack = (header[12] << 8) | header[13];
        uint16_t tam_const = (header[14] << 8) | header[15];
        uint16_t entry     = (header[16] << 8) | header[17];

        uint32_t offset = 0;
        uint32_t cant = 0;

        // PARAM
        uint16_t tam_param = 0;
        int param_offsets[MAX_PARAMS];
        int param_str_total = 0;
        int32_t punt_param = -1;
        if (param_count > 0) {
            for (int i = 0; i < param_count; i++) {
                param_offsets[i] = param_str_total;
                param_str_total += strlen(raw_params[i]) + 1;
            }
            
            punt_param = param_str_total;
            tam_param = param_str_total + 4 * param_count;
        }

        uint32_t total_size = tam_param + tam_const + tam_codigo + tam_data + tam_extra + tam_stack;
        if (total_size > mem_size) {
            fprintf(stderr, "Error: segmentos exceden el tamaño de memoria.\n");
            fclose(f);
            return 1;
        }
        if (archivo_vmi){
            cargar_vmi(archivo_vmi);
            if (sizeof(memoria) < total_size) {
                fprintf(stderr, "Error: segmentos exceden el tamaño de memoria.\n");
                fclose(f);
                return 1;
            }
        }else{
            memoria = calloc(1, total_size);
            mem_size = total_size;
        }
        
        if (!memoria) {
            fprintf(stderr, "Error: no se pudo asignar memoria.\n");
            fclose(f);
            return 1;
        }
        
        if (param_count > 0) {
                tabla_segmentos[0].base = offset;
                tabla_segmentos[0].size = tam_param;

                // copiar strings usando escribir8_be
                for (int i = 0; i < param_count; i++) {
                    const char* str = raw_params[i];
                    for (int j = 0; str[j] != '\0'; j++) {
                        escribir8_be(&memoria[param_offsets[i] + j], str[j]);
                    }
                    escribir8_be(&memoria[param_offsets[i] + strlen(str)], '\0');
                }

                // copiar punteros al final usando escribir32_be
                for (int i = 0; i < param_count; i++) {
                    uint32_t ptr = (0 << 16) | param_offsets[i]; 
                    escribir32_be(&memoria[param_str_total + i * 4], ptr);
                }

                offset += tam_param;
                cant++; 
            }  

        // CONST
        if (tam_const > 0) {
            tabla_segmentos[cant].base = offset;
            tabla_segmentos[cant].size = tam_const;
            offset += tam_const;
            registros[4] = cant << 16;
            cant++;
        } else {
            registros[4] = 0xFFFFFFFF; // KS
        }

        

        // CODE
        tabla_segmentos[cant].base = offset;
        tabla_segmentos[cant].size = tam_codigo;
        registros[0] = cant << 16;
        registros[5] = registros[0] + entry; // IP
        cant++;
        if (fread(memoria + offset, 1, tam_codigo, f) != tam_codigo) {
            fprintf(stderr, "Error: no se pudo leer el segmento CODE.\n");
            fclose(f);
            return 1;
        }
        offset += tam_codigo;

        if (tam_const > 0){
            if (fread(memoria + tabla_segmentos[ registros[4] >> 16].base, 1, tam_const, f) != tam_const) {
                fprintf(stderr, "Error: no se pudo leer el segmento CONST.\n");
                fclose(f);
                return 1;
            }
        }
                
        // DATA
        if (tam_data > 0) {
            tabla_segmentos[cant].base = offset;
            tabla_segmentos[cant].size = tam_data;
            offset += tam_data;
            registros[1] = cant << 16; // DS
            cant++;
        } else {
            registros[1] = 0xFFFFFFFF; // DS
        }
        
        // EXTRA
        if (tam_extra > 0) {
            tabla_segmentos[cant].base = offset;
            tabla_segmentos[cant].size = tam_extra;
            offset += tam_extra;
            registros[2] = cant << 16; // ES
            cant++;
        } else {
            registros[2] = 0xFFFFFFFF; // ES
        }

        // STACK
        if (tam_stack > 0) {
            tabla_segmentos[cant].base = offset;
            tabla_segmentos[cant].size = tam_stack;
            offset += tam_stack;
            registros[3] = cant << 16; // SS
            registros[6] = registros[3] + tam_stack; // SP
            registros[7] = registros[3]; // BP
            cant++;
        } else {
            registros[3] = 0xFFFFFFFF; // SS
        }

        op_push(2, (Operando){punt_param, -1, 0}); 
        op_push(2, (Operando){param_count, -1, 0}); 
        op_push(2, (Operando){-1, -1, 0});      

        decodificar_ejecutar(memoria, tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size);
    } else {
        fprintf(stderr, "Error: version de VMX no soportada: %d\n", version);
        fclose(f);
        return 1;
    }
    fclose(f);
    } else {
        
        printf("Cargando archivo VMI...\n");
        cargar_vmi(archivo_vmi);
        decodificar_ejecutar(memoria, tabla_segmentos[registros[0] >> 16].base + tabla_segmentos[registros[0] >> 16].size);
    }
    free(memoria);
    return 0;
}
