if(IDF_TARGET STREQUAL "linux")
    # No host so o calculo puro e compilado (testes de unidade, sem hardware).
    idf_component_register(
        SRCS "sys_monitor_calc.c"
        INCLUDE_DIRS "include"
    )
else()
    idf_component_register(
        SRCS "sys_monitor.c" "sys_monitor_calc.c"
        INCLUDE_DIRS "include"
        PRIV_REQUIRES esp_timer
    )
endif()
