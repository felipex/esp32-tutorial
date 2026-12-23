cmake_minimum_required(VERSION 3.22)

# Apenas o componente sys_monitor (no target linux ele compila so o calculo puro).
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../..")
set(COMPONENTS main)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(sys_monitor_host_test)
