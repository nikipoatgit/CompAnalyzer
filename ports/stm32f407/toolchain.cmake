# arm-none-eabi-gcc from PATH, or from -DARM_TOOLCHAIN_DIR=/path/to/bin
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES ARM_TOOLCHAIN_DIR)

find_program(ARM_GCC arm-none-eabi-gcc HINTS ${ARM_TOOLCHAIN_DIR} $ENV{ARM_TOOLCHAIN_DIR} REQUIRED)
get_filename_component(ARM_BIN ${ARM_GCC} DIRECTORY)
set(CMAKE_C_COMPILER ${ARM_GCC})
set(CMAKE_ASM_COMPILER ${ARM_GCC})
set(CMAKE_OBJCOPY ${ARM_BIN}/arm-none-eabi-objcopy)
set(CMAKE_SIZE ${ARM_BIN}/arm-none-eabi-size)

set(CMAKE_C_FLAGS_INIT "-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -ffunction-sections -fdata-sections")
set(CMAKE_ASM_FLAGS_INIT "-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -x assembler-with-cpp")
