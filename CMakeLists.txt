cmake_minimum_required(VERSION 3.10)

# This project is pure C, which keeps cross-toolchain detection simpler.
project(tinycmd LANGUAGES C)

# Add all .c files in the current directory
file(GLOB SOURCES "*.c" 
                  "src/*.c"
                  "tests/*.c")
                
include_directories("src")

# Add an executable
add_executable(main ${SOURCES})
