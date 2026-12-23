cmake_minimum_required(VERSION 3.22)

# Versao fixa: sem ela o IDF usa `git describe`, que nao existe no contexto Docker.
set(PROJECT_VER "1.1.0")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(lab_03_ambientes_isolados)
