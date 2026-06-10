# Perse Controller Firmware - Root CMakeLists.txt
# PlatformIO handles target selection, sdkconfig, compile definitions,
# and EXCLUDE_COMPONENTS via platformio.ini environments.

cmake_minimum_required(VERSION 3.16)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(Perse-Ctrl)
