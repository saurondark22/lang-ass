cmake_minimum_required(VERSION 3.21)
project(lang-ass LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Widgets DBus Network)

add_executable(lang-ass main.cpp shortcut.cpp shortcut.h)
target_link_libraries(lang-ass PRIVATE Qt6::Widgets Qt6::DBus Qt6::Network)

add_subdirectory(fixture EXCLUDE_FROM_ALL)
