# Logica pura: sem hardware nem FreeRTOS, compila tambem no target linux.
idf_component_register(
    SRCS "botao_logica.c" "curva_brilho.c"
    INCLUDE_DIRS "include"
)

if(IDF_TARGET STREQUAL "linux")
    # No host a libm (powf) e uma biblioteca separada.
    target_link_libraries(${COMPONENT_LIB} PRIVATE m)
endif()
