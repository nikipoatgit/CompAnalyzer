enable_language(ASM)

file(GLOB FIRMWARE_SOURCES CONFIGURE_DEPENDS
	Core/Src/*.c
	Core/Startup/startup_stm32f407vgtx.s
	Drivers/STM32F4xx_HAL_Driver/Src/*.c)

add_executable(firmware ${FIRMWARE_SOURCES} ports/stm32f407/hal_stm32f407.c)
set_target_properties(firmware PROPERTIES OUTPUT_NAME CompAnalyzer SUFFIX .elf)
target_compile_definitions(firmware PRIVATE USE_HAL_DRIVER STM32F407xx)
target_include_directories(firmware PRIVATE Core/Inc)
target_include_directories(firmware SYSTEM PRIVATE
	Drivers/STM32F4xx_HAL_Driver/Inc
	Drivers/CMSIS/Device/ST/STM32F4xx/Include
	Drivers/CMSIS/Include)
set_source_files_properties(ports/stm32f407/hal_stm32f407.c PROPERTIES
	COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
target_link_libraries(firmware PRIVATE core m)
target_link_options(firmware PRIVATE
	-T${CMAKE_SOURCE_DIR}/STM32F407VGTX_FLASH.ld
	--specs=nano.specs --specs=nosys.specs
	-Wl,--gc-sections -Wl,-Map=CompAnalyzer.map)
set_target_properties(firmware PROPERTIES
	LINK_DEPENDS ${CMAKE_SOURCE_DIR}/STM32F407VGTX_FLASH.ld)
add_custom_command(TARGET firmware POST_BUILD
	COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:firmware> CompAnalyzer.hex
	COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:firmware> CompAnalyzer.bin
	COMMAND ${CMAKE_SIZE} $<TARGET_FILE:firmware>)
