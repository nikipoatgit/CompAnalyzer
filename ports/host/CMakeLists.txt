# PC build: simulated board, terminal simulator, self-test of the models.
option(HOST_SANITIZE "Build everything for the host with ASan and UBSan" ON)
set(HOST_WARNINGS -Wall -Wextra -Wshadow -Wstrict-prototypes)

# PUBLIC, so that the application itself and whatever links it are checked.
if(HOST_SANITIZE)
	set(flags -fsanitize=address,undefined,float-cast-overflow
		-fno-sanitize-recover=all)
	target_compile_options(core PUBLIC ${flags} -fno-omit-frame-pointer)
	target_link_options(core PUBLIC ${flags})
endif()

add_library(host_port STATIC hal_host.c lcd_emulator.c host_app.c)
target_include_directories(host_port PUBLIC .)
target_compile_options(host_port PRIVATE ${HOST_WARNINGS})
# The object files of core have to be linked by every executable itself.
target_link_libraries(host_port PUBLIC core m)

add_executable(companalyzer_sim sim_main.c)
target_compile_options(companalyzer_sim PRIVATE ${HOST_WARNINGS})
target_link_libraries(companalyzer_sim PRIVATE host_port core m)

add_executable(host_selftest host_selftest.c)
target_include_directories(host_selftest PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_compile_options(host_selftest PRIVATE ${HOST_WARNINGS})
target_link_libraries(host_selftest PRIVATE host_port core m)
add_test(NAME host_selftest COMMAND host_selftest)
