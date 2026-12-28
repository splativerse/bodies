add_executable(debris-ray main.cpp)
target_compile_features(debris-ray PRIVATE cxx_std_20)
target_link_libraries(debris-ray PRIVATE stars Qt6::Core)
if(BODIES_TESTS AND Python3_FOUND)
    add_test(NAME debris-ray COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/ray_test.py
             $<TARGET_FILE:system> $<TARGET_FILE:debris-ray> $<TARGET_FILE:looks>)
endif()
