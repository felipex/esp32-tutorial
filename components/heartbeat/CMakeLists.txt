if(IDF_TARGET STREQUAL "linux")
    # No host so a logica pura e compilada (testes de unidade, sem hardware).
    idf_component_register(
        SRCS "heartbeat_pattern.c"
        INCLUDE_DIRS "include"
    )
else()
    # REQUIRES (publico): heartbeat.h expoe led_driver_handle_t.
    idf_component_register(
        SRCS "heartbeat.c" "heartbeat_pattern.c"
        INCLUDE_DIRS "include"
        REQUIRES led_driver
    )
endif()
