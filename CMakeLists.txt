cmake_minimum_required(VERSION 3.12)
project(perspecta_see C)

# Always emit compile_commands.json for clangd / clang-tidy.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Layout: src/main.c plus one folder per module:
#   src/<module>/<module>.c
#   src/<module>/include/<module>.h
file(GLOB PERSPECTA_SOURCES CONFIGURE_DEPENDS "src/*.c" "src/*/*.c")
file(GLOB PERSPECTA_INCLUDE_DIRS CONFIGURE_DEPENDS "src/*/include")

add_executable(perspecta ${PERSPECTA_SOURCES})
target_include_directories(perspecta PRIVATE ${PERSPECTA_INCLUDE_DIRS})

if(MSVC)
    target_compile_options(perspecta PRIVATE /W4)
else()
    target_compile_options(perspecta PRIVATE -Wall -Wextra -Wpedantic)
endif()
