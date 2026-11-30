cmake_minimum_required(VERSION 3.16)
project(mitty_hub CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(Threads REQUIRED)

add_library(hubcore
        src/json.cpp
        src/hub.cpp
        src/api.cpp
        src/http.cpp
        src/static_site.cpp
        src/sim.cpp)
target_include_directories(hubcore PUBLIC src)
target_link_libraries(hubcore PUBLIC Threads::Threads)

add_executable(mitty-hub src/main.cpp)
target_link_libraries(mitty-hub PRIVATE hubcore)

enable_testing()
add_executable(hub-tests tests/test_hub.cpp)
target_link_libraries(hub-tests PRIVATE hubcore)
add_test(NAME hub-tests COMMAND hub-tests)

