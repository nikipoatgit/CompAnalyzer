# Every tests/test_*.c is one executable and one ctest entry.
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS test_*.c)

foreach(source ${TEST_SOURCES})
	get_filename_component(name ${source} NAME_WE)
	add_executable(${name} ${source})
	target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
	target_compile_options(${name} PRIVATE -Wall -Wextra)
	target_link_libraries(${name} PRIVATE host_port core m)
	add_test(NAME ${name} COMMAND ${name})
	set_tests_properties(${name} PROPERTIES TIMEOUT 120)
endforeach()
