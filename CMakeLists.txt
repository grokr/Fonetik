# CMake build for the 2026 port (used by .github/workflows/cmake-single-platform.yml).
# The original was a Visual Studio 2008 DLL project; see README-PORT.md.
cmake_minimum_required(VERSION 3.16)
project(Fonetik CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB SPELLR_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/*.cpp)
# Not part of the port's build (see the Makefile for the reasons).
list(REMOVE_ITEM SPELLR_SOURCES
  ${CMAKE_SOURCE_DIR}/dllmain.cpp
  ${CMAKE_SOURCE_DIR}/MetaphoneIndex.cpp
  ${CMAKE_SOURCE_DIR}/MetaphoneBuilder.cpp
  ${CMAKE_SOURCE_DIR}/spellr_main.cpp)

add_library(spellr_core STATIC ${SPELLR_SOURCES})
target_include_directories(spellr_core PUBLIC ${CMAKE_SOURCE_DIR})
# _DOUBLE: scores are doubles (the weights in parameters.ini are fractions).
# BENCHMARK_TESTING_MODE: the speller implementations embed the benchmark harness.
target_compile_definitions(spellr_core PUBLIC _DOUBLE BENCHMARK_TESTING_MODE)

add_executable(fonetik spellr_main.cpp)
target_link_libraries(fonetik PRIVATE spellr_core)

enable_testing()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND AND EXISTS /usr/share/dict/words)
  add_test(NAME build_data
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/build_data.py /usr/share/dict/words ${CMAKE_BINARY_DIR}/data)
  add_test(NAME correct_word
           COMMAND fonetik --home ${CMAKE_BINARY_DIR}/data necessary)
  set_tests_properties(correct_word PROPERTIES DEPENDS build_data PASS_REGULAR_EXPRESSION "necessary: \\(correct\\)")
  add_test(NAME suggests_fix
           COMMAND fonetik --home ${CMAKE_BINARY_DIR}/data --algorithms DictionaryIndex:LinearSimilarity recieve)
  set_tests_properties(suggests_fix PROPERTIES DEPENDS build_data PASS_REGULAR_EXPRESSION "recieve: receive")
endif()
