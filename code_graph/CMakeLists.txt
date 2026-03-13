cmake_minimum_required(VERSION 3.20)

project(code_graph VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)
find_package(mgclient REQUIRED CONFIG)
find_package(nlohmann_json REQUIRED CONFIG)

function(code_graph_resolve_target out_var)
    foreach(candidate IN LISTS ARGN)
        if(TARGET "${candidate}")
            set(${out_var} "${candidate}" PARENT_SCOPE)
            return()
        endif()
    endforeach()

    string(JOIN ", " supported_targets ${ARGN})
    message(FATAL_ERROR "Unable to find any of the expected CMake targets: ${supported_targets}")
endfunction()

code_graph_resolve_target(CODE_GRAPH_MGCLIENT_TARGET
    mgclient::mgclient
    mgclient
)

set(CODE_GRAPH_SOURCES
    src/clang_json_compiler.cpp
    src/compilation_database.cpp
    src/main.cpp
    src/memgraph_writer.cpp
    src/project_graph_extractor.cpp
)

add_executable(code_graph ${CODE_GRAPH_SOURCES})
target_include_directories(code_graph PRIVATE include)
target_link_libraries(code_graph PRIVATE
    Threads::Threads
    ${CODE_GRAPH_MGCLIENT_TARGET}
    nlohmann_json::nlohmann_json
)

install(TARGETS code_graph RUNTIME DESTINATION bin)
