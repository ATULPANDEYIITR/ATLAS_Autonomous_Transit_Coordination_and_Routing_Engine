cmake_minimum_required(VERSION 3.20)

project(ATLAS VERSION 1.1.0 DESCRIPTION "Autonomous Transit Coordination and Routing Engine" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(atlas_core INTERFACE)
target_include_directories(atlas_core INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
if(MSVC)
    target_compile_options(atlas_core INTERFACE /W4 /permissive-)
else()
    target_compile_options(atlas_core INTERFACE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

add_executable(atlas main.cpp)
target_link_libraries(atlas PRIVATE atlas_core)

include(CTest)
if(BUILD_TESTING)
    add_executable(atlas_tests tests/test_atlas.cpp)
    target_link_libraries(atlas_tests PRIVATE atlas_core)
    add_test(NAME atlas_unit_tests COMMAND atlas_tests)
    set_tests_properties(atlas_unit_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()

install(TARGETS atlas RUNTIME DESTINATION bin)
install(DIRECTORY include/ DESTINATION include)
