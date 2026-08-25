cmake_minimum_required(VERSION 3.0.0)
set(PROJECT_NAME cgra-compiler)
project(${PROJECT_NAME} VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_BUILD_TYPE "Release")
# set(CMAKE_BUILD_TYPE "Debug")

file(GLOB_RECURSE CORE_SRCS ${CMAKE_SOURCE_DIR}/src/*.cpp)
list(REMOVE_ITEM CORE_SRCS
    ${CMAKE_SOURCE_DIR}/src/main.cpp
    ${CMAKE_SOURCE_DIR}/src/tram_grail_main.cpp
)
add_library(tram-core STATIC ${CORE_SRCS})
target_include_directories(tram-core PUBLIC ${CMAKE_SOURCE_DIR}/include)

add_executable(${PROJECT_NAME} ${CMAKE_SOURCE_DIR}/src/main.cpp)
target_link_libraries(${PROJECT_NAME} tram-core)

add_executable(tram-grail ${CMAKE_SOURCE_DIR}/src/tram_grail_main.cpp)
target_link_libraries(tram-grail tram-core)

include(CTest)
if(BUILD_TESTING)
    get_filename_component(TRAM_SOURCE_DIR ${CMAKE_SOURCE_DIR}/.. ABSOLUTE)
    add_executable(tram-design-test ${CMAKE_SOURCE_DIR}/test/tram_design_test.cpp)
    target_link_libraries(tram-design-test tram-core)
    target_compile_definitions(
        tram-design-test PRIVATE TRAM_SOURCE_DIR="${TRAM_SOURCE_DIR}"
    )
    add_test(NAME tram-design-test COMMAND tram-design-test)
endif()

