# Logica pura: sem hardware nem FreeRTOS, compila tambem no target linux.
idf_component_register(
    SRCS "estatistica.c" "pareamento.c"
    INCLUDE_DIRS "include"
)

if(IDF_TARGET STREQUAL "linux")
    # No host a libm (sqrt) e uma biblioteca separada.
    target_link_libraries(${COMPONENT_LIB} PRIVATE m)
endif()
