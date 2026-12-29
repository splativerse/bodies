add_library(bodies_regolith INTERFACE)
target_include_directories(bodies_regolith INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_features(bodies_regolith INTERFACE cxx_std_17)

if(BODIES_TESTS)
    add_executable(regolith_test test.cpp)
    target_link_libraries(regolith_test PRIVATE bodies_regolith)
    add_test(NAME regolith COMMAND regolith_test)
endif()
