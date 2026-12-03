cmake_minimum_required(VERSION 3.16)
project(mitty_hub C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(Threads REQUIRED)
# Homebrew keeps OpenSSL out of the default search path.
if(APPLE AND NOT OPENSSL_ROOT_DIR)
  execute_process(COMMAND brew --prefix openssl@3 OUTPUT_VARIABLE OPENSSL_ROOT_DIR
                  OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
find_package(OpenSSL REQUIRED COMPONENTS Crypto)

add_library(hubcore
        src/json.cpp
        src/hub.cpp
        src/api.cpp
        src/http.cpp
        src/static_site.cpp
        src/sim.cpp
        src/rule_check.cpp
        src/automations.cpp
        src/bud_frame.cc
        src/bud_session.cc
        src/att_client.cc
        src/ble_linux.cc)
target_include_directories(hubcore PUBLIC src)
target_link_libraries(hubcore PUBLIC Threads::Threads OpenSSL::Crypto)

add_executable(mitty-hub src/main.cpp)
target_link_libraries(mitty-hub PRIVATE hubcore)

enable_testing()
add_executable(hub-tests tests/test_hub.cpp)
target_link_libraries(hub-tests PRIVATE hubcore)
add_test(NAME hub-tests COMMAND hub-tests)

# Built with the bud's own codec, to check the two sides agree.
add_executable(bud-frame-test tests/bud_frame_test.cc ../buds/src/protocol/mitty_message.c)
target_link_libraries(bud-frame-test PRIVATE hubcore)
add_test(NAME bud-frame-test COMMAND bud-frame-test)

add_executable(bud-session-test tests/bud_session_test.cc)
target_link_libraries(bud-session-test PRIVATE hubcore)
add_test(NAME bud-session-test COMMAND bud-session-test)

add_executable(att-client-test tests/att_client_test.cc)
target_link_libraries(att-client-test PRIVATE hubcore)
add_test(NAME att-client-test COMMAND att-client-test)

# --- React dashboard (optional) -------------------------------------------
set(MITTY_DASHBOARD_DIR "${CMAKE_SOURCE_DIR}/../frontend/mitty-dashboard"
        CACHE PATH "Folder with the dashboard's package.json")
option(MITTY_BUILD_DASHBOARD "Build the React dashboard together with the hub" OFF)

if(MITTY_BUILD_DASHBOARD)
  find_program(NPM_EXECUTABLE npm)
  if(NOT NPM_EXECUTABLE)
    message(FATAL_ERROR "npm was not found. Install Node.js or turn off MITTY_BUILD_DASHBOARD.")
  endif()

  file(GLOB_RECURSE DASHBOARD_SOURCES CONFIGURE_DEPENDS
          "${MITTY_DASHBOARD_DIR}/src/*" "${MITTY_DASHBOARD_DIR}/public/*")

  # Install packages only when package-lock.json changes.
  add_custom_command(
          OUTPUT "${MITTY_DASHBOARD_DIR}/node_modules/.package-lock.json"
          COMMAND ${NPM_EXECUTABLE} ci
          WORKING_DIRECTORY "${MITTY_DASHBOARD_DIR}"
          DEPENDS "${MITTY_DASHBOARD_DIR}/package-lock.json"
          COMMENT "Installing dashboard packages"
          VERBATIM)

  # Rebuild dist/ when the sources or config change.
  add_custom_command(
          OUTPUT "${MITTY_DASHBOARD_DIR}/dist/index.html"
          COMMAND ${NPM_EXECUTABLE} run build:hub
          WORKING_DIRECTORY "${MITTY_DASHBOARD_DIR}"
          DEPENDS "${MITTY_DASHBOARD_DIR}/node_modules/.package-lock.json"
          "${MITTY_DASHBOARD_DIR}/package.json"
          "${MITTY_DASHBOARD_DIR}/index.html"
          "${MITTY_DASHBOARD_DIR}/vite.config.ts"
          "${MITTY_DASHBOARD_DIR}/.env.hub"
          ${DASHBOARD_SOURCES}
          COMMENT "Building the dashboard"
          VERBATIM)

  # ALL puts it in the default build. Without it, a custom target only builds when you ask for it.
  add_custom_target(dashboard ALL DEPENDS "${MITTY_DASHBOARD_DIR}/dist/index.html")
  add_dependencies(mitty-hub dashboard)
endif()
