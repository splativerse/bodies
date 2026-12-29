cmake_minimum_required(VERSION 3.16)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(lithos CXX)
    option(BODIES_TESTS "Build the tests" ON)
    enable_testing()
    find_package(Python3 COMPONENTS Interpreter)
endif()

add_library(bodies_lithos STATIC EXCLUDE_FROM_ALL lithos.cpp geometry.cpp)
target_include_directories(bodies_lithos PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_features(bodies_lithos PUBLIC cxx_std_17)
# A fused multiply-add can switch which simplex contains a boundary point.
# Keep the same rounding as separate v1 operations even with -march=native.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    target_compile_options(bodies_lithos PRIVATE -ffp-contract=off)
endif()

if(BODIES_TESTS)
    add_executable(lithos_test test.cpp)
    target_link_libraries(lithos_test PRIVATE bodies_lithos)
    add_test(NAME lithos-controls COMMAND lithos_test)
    add_test(NAME lithos-geometry COMMAND lithos_test --geometry)
    add_test(NAME lithos-abrasion COMMAND lithos_test --abrasion)
    if(Python3_Interpreter_FOUND AND Python3_VERSION VERSION_GREATER_EQUAL 3.9)
        add_test(NAME lithos-recipe COMMAND ${Python3_EXECUTABLE} -B
                 ${CMAKE_CURRENT_SOURCE_DIR}/test.py $<TARGET_FILE:lithos_test>)
        add_test(NAME lithos-surfaces COMMAND ${Python3_EXECUTABLE} -B
                 ${CMAKE_CURRENT_SOURCE_DIR}/test.py $<TARGET_FILE:lithos_test> --meshes)
    endif()
endif()
