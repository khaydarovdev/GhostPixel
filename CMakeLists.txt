# GhostPixel - Team TriLogy
#
#   cmake -S . -B build
#   cmake --build build
#   ctest --test-dir build        (on Windows add: -C Debug)

cmake_minimum_required(VERSION 3.14)
project(GhostPixel LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The core: everything the console app and the website share.
add_library(ghostpixel_core STATIC
    src/bmp.cpp
    src/cipher.cpp
    src/stego.cpp
    src/detect.cpp
)
target_include_directories(ghostpixel_core PUBLIC src)

# The console app (menu: hide, reveal, detect, challenge).
add_executable(ghostpixel src/main.cpp src/ui.cpp)
target_link_libraries(ghostpixel PRIVATE ghostpixel_core)

# Unit tests.
enable_testing()
add_executable(ghostpixel_tests tests/test_ghostpixel.cpp)
target_link_libraries(ghostpixel_tests PRIVATE ghostpixel_core)
add_test(NAME ghostpixel_tests COMMAND ghostpixel_tests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

if(MSVC)
    target_compile_options(ghostpixel_core PRIVATE /W4)
    target_compile_definitions(ghostpixel_core PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(ghostpixel PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(ghostpixel_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
