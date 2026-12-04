cmake_minimum_required(VERSION 3.16)
project(jomakv LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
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