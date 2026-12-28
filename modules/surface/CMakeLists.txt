add_library(surface_adapter STATIC surface.cpp height_map.cpp)
target_link_libraries(surface_adapter PUBLIC graph Qt6::Core)
target_compile_features(surface_adapter PRIVATE cxx_std_20)
