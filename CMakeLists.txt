cmake_minimum_required(VERSION 3.8)
project(Compiler)

find_package(LLVM REQUIRED CONFIG)
message("Found LLVM ${LLVM_PACKAGE_VERSION}")

include_directories(SYSTEM ${LLVM_INCLUDE_DIRS})
add_definitions(${LLVM_DEFINITIONS})

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -frtti")

llvm_map_components_to_libnames(llvm_libs
    Core
    Support
    Option
    ProfileData
    Remarks
    BitReader
    BitWriter
    MC
    MCParser
    Object
    IRReader
    Demangle
)

add_executable(compiler
    src/Compiler.cpp
    src/Lexer.cpp
    src/Parser.cpp
    src/Sema.cpp
    src/CodeGen.cpp
)

target_link_libraries(compiler ${llvm_libs})
