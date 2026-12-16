cmake_minimum_required(VERSION 3.16)
project(sdsu_course_planner LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_executable(course_planner src/main.cpp)
if(MSVC)
    target_compile_options(course_planner PRIVATE /W4 /utf-8)
else()
    target_compile_options(course_planner PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(WIN32)
    target_link_libraries(course_planner PRIVATE ws2_32)
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME planner_workflows COMMAND ${Python3_EXECUTABLE}
        -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests -p test_*.py -v)
    set_tests_properties(planner_workflows PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        ENVIRONMENT "PLANNER_BINARY=$<TARGET_FILE:course_planner>;PYTHONDONTWRITEBYTECODE=1")
endif()
