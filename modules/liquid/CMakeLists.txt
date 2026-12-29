add_library(bodies_liquid INTERFACE)
target_include_directories(bodies_liquid INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_features(bodies_liquid INTERFACE cxx_std_17)

if(BODIES_TESTS)
    add_executable(shelf_test test.cpp)
    target_link_libraries(shelf_test PRIVATE bodies_liquid)
    add_test(NAME liquid-shelf COMMAND shelf_test)
endif()
