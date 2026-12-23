cmake_minimum_required(VERSION 3.22)

# Apenas o componente heartbeat (no target linux ele compila so a logica pura).
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../..")
set(COMPONENTS main)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(heartbeat_host_test)
