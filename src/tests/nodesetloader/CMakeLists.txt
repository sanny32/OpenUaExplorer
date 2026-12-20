cmake_minimum_required(VERSION 3.22)
project(nodeset_loader_test LANGUAGES CXX)

set(OUASIM_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../../OpenUaSim/src" CACHE PATH "OpenUaSim source tree")
find_package(Qt6 REQUIRED COMPONENTS Core Network)
add_subdirectory("${OUASIM_SOURCE_DIR}" sim EXCLUDE_FROM_ALL)
add_executable(nodeset_loader main.cpp)
target_compile_features(nodeset_loader PRIVATE cxx_std_17)
target_link_libraries(nodeset_loader PRIVATE ouasim_core Qt6::Network)
