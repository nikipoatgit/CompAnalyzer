# Two builds from one tree:
#   host (default)  unit tests and the terminal simulator
#   firmware        cmake --preset firmware   (needs arm-none-eabi-gcc)
# STM32CubeIDE does not use this file; it builds from .cproject.
cmake_minimum_required(VERSION 3.21)
project(CompAnalyzer C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The portable application. It must never include anything from ST.
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS compAnal/src/*.c LiquidCrystal/src/*.c)
add_library(core OBJECT ${CORE_SOURCES})
target_include_directories(core PUBLIC compAnal/inc LiquidCrystal/inc hal/inc)
target_compile_options(core PRIVATE -Wall -Wextra -Wpedantic -Wshadow
	-Wconversion -Wdouble-promotion -Wstrict-prototypes -Wmissing-prototypes
	-Werror)

if(CMAKE_SYSTEM_NAME STREQUAL "Generic")
	include(ports/stm32f407/firmware.cmake)
else()
	enable_testing()
	add_subdirectory(ports/host)
	add_subdirectory(tests)
endif()
