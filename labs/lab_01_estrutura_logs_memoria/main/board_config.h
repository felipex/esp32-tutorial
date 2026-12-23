#pragma once

// Intervalo entre amostras periódicas de heap.
#define APP_HEAP_INTERVAL_MS 5000

// Buffer temporário usado para demonstrar o efeito no heap.
#define APP_HEAP_DEMO_BUFFER_SIZE 4096

// A cada N ciclos, executa a alocação temporária.
#define APP_HEAP_DEMO_EVERY_N_CYCLES 5

// Caracteres do SHA-256 do ELF exibidos no boot (o completo tem 64).
#define APP_ELF_SHA_PRINT_LEN 16
