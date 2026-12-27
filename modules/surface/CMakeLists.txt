add_library(surface_adapter STATIC surface.cpp)
target_link_libraries(surface_adapter PUBLIC graph Qt6::Core)
