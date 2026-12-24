idf_component_register(
    SRCS "app_main.c" "aquisicao.c" "calibracao.c" "leitura_continua.c" "leitura_oneshot.c"
         "sinal_teste.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES amostras esp_adc esp_driver_dac esp_timer
)
