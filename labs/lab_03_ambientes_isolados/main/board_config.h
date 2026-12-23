#pragma once

// Intervalo entre logs periodicos da aplicacao.
#define APP_LOG_INTERVAL_MS 5000

// JSON de exemplo parseado com a dependencia gerenciada espressif/cjson.
#define APP_JSON_SAMPLE \
    "{\"modo\":\"docker-eim\",\"versao\":3,\"detalhes\":{\"build\":\"reproduzivel\"}}"

// Caracteres do SHA-256 do ELF exibidos no boot (o completo tem 64).
#define APP_ELF_SHA_PRINT_LEN 16
