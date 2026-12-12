cmake_minimum_required(VERSION 3.10)
project(vending_machine C)

set(CMAKE_C_STANDARD 99)

add_executable(vending_machine vending_machine.c)

# Visual Studio 컴파일러에서 한글(UTF-8 소스)이 깨지지 않도록 설정
if (MSVC)
    target_compile_options(vending_machine PRIVATE /utf-8)
endif ()
