cmake_minimum_required(VERSION 3.16)
project(jomakv LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)   # build/compile_commands.json, for the editor
add_compile_options(-Wall -Wextra)

find_package(Threads REQUIRED)

add_library(jomakv_core
    src/sys/Descriptor.cpp
    src/sys/syserror_handler.cpp
    
)
add_executable(main src/sys/main.cpp)
target_link_libraries(main PRIVATE jomakv_core)
target_include_directories(jomakv_core PUBLIC src)
target_link_libraries(jomakv_core PUBLIC Threads::Threads)

# The server: ./jomad [-p port] [-w workers] [-q queue capacity]
add_executable(jomad server/jomad.cpp)
target_link_libraries(jomad PRIVATE jomakv_core)

# The client: ./joma [-h host] [-p port] [COMMAND ...]
add_executable(joma client/joma.cpp)
target_link_libraries(joma PRIVATE jomakv_core)

# Tests: build, then run with `ctest --test-dir <build folder> --output-on-failure`
enable_testing()
add_executable(test_layer_0 tests/test_layer_0.cpp)
target_link_libraries(test_layer_0 PRIVATE jomakv_core)
add_test(NAME layer_0 COMMAND test_layer_0)

add_executable(test_layer_1 tests/test_layer_1.cpp)
target_link_libraries(test_layer_1 PRIVATE jomakv_core)
target_compile_definitions(test_layer_1 PRIVATE JOMAD="$<TARGET_FILE:jomad>")
add_dependencies(test_layer_1 jomad)
add_test(NAME layer_1 COMMAND test_layer_1)
# A slowed-down Channel to watch: ./demo_channel [workers] [capacity] [items] [produce_ms] [work_ms]
add_executable(demo_channel tests/demo_channel.cpp)
target_link_libraries(demo_channel PRIVATE jomakv_core)