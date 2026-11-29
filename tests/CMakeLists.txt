# The engine's tests, without JUCE:  cmake -S tests -B build-tests && cmake --build build-tests && build-tests/core_tests
cmake_minimum_required(VERSION 3.22)
project(T0X1CTests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_executable(core_tests core_tests.cpp ../core/Model.cpp ../core/Engine.cpp ../core/Gen.cpp ../core/Text.cpp ../core/Factory.cpp)
if(NOT MSVC)
    target_compile_options(core_tests PRIVATE -Wall -Wextra -O2)
endif()
