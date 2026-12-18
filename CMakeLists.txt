cmake_minimum_required(VERSION 3.21)
project(secops LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Sql Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB secops_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM secops_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(secops_core STATIC ${secops_sources})
target_include_directories(secops_core PUBLIC src)
target_link_libraries(secops_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Sql)
target_compile_options(secops_core PUBLIC -Wall -Wextra)

# Everything the app shows was written by strangers, so it is built to stop
# rather than carry on when memory is misused, whatever the distribution's
# compiler does by default: stack protectors, checked standard containers,
# a read-only relocation table with nothing left to resolve later, and no
# executable stack. -DSECOPS_HARDENING=OFF builds without them.
option(SECOPS_HARDENING "Build with stack, container and linker hardening" ON)
# For the tests: every misuse of memory and every undefined operation stops
# the test that made it. Not for a build anyone runs; it takes the place of
# the hardening, which the sanitizers do not go with.
option(SECOPS_SANITIZE "Build with the address and undefined-behavior sanitizers" OFF)
# For bin/fuzz: the same sanitizers, and libFuzzer's view of which code an
# input reached. Clang only.
option(SECOPS_FUZZ "Build the parsers' fuzzer, with Clang" OFF)
if(SECOPS_FUZZ)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "SECOPS_FUZZ needs Clang for libFuzzer: configure with CXX=clang++, as bin/fuzz does")
  endif()
  target_compile_options(secops_core PUBLIC
    -fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
  target_link_options(secops_core PUBLIC -fsanitize=address,undefined)
elseif(SECOPS_SANITIZE)
  target_compile_options(secops_core PUBLIC -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
  target_link_options(secops_core PUBLIC -fsanitize=address,undefined)
elseif(SECOPS_HARDENING)
  include(CheckCXXCompilerFlag)
  include(CheckPIESupported)
  check_pie_supported()
  set(CMAKE_POSITION_INDEPENDENT_CODE ON)
  foreach(flag -fstack-protector-strong -fstack-clash-protection -fcf-protection)
    string(MAKE_C_IDENTIFIER "secops_has${flag}" has_flag)
    check_cxx_compiler_flag(${flag} ${has_flag})
    if(${has_flag})
      target_compile_options(secops_core PUBLIC ${flag})
    endif()
  endforeach()
  target_compile_definitions(secops_core PUBLIC _GLIBCXX_ASSERTIONS)
  # Fortified libc calls need an optimized build, and a distribution's own
  # flags may already ask for them at a level of its choosing.
  if(NOT CMAKE_BUILD_TYPE STREQUAL "Debug" AND NOT "${CMAKE_CXX_FLAGS} $ENV{CPPFLAGS}" MATCHES "_FORTIFY_SOURCE")
    target_compile_options(secops_core PUBLIC -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2)
  endif()
  target_link_options(secops_core PUBLIC LINKER:-z,relro LINKER:-z,now LINKER:-z,noexecstack)
endif()

add_executable(secops src/main.cpp src/resources.qrc)
target_link_libraries(secops PRIVATE secops_core)

# One binary per area. Each carries the resources, since the window test loads
# the real Main.qml, and is registered, or ctest would pass without running it.
enable_testing()
foreach(test secops_tests store_tests parse_tests fetcher_tests rowmodel_tests backend_tests appearance_tests
        launcher_tests notices_tests instance_tests)
  add_executable(${test} tests/${test}.cpp src/resources.qrc)
  target_link_libraries(${test} PRIVATE secops_core Qt6::Test)
  add_test(NAME ${test} COMMAND ${test})
  set_tests_properties(${test} PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endforeach()

if(SECOPS_FUZZ)
  add_executable(parse_fuzz fuzz/parse_fuzz.cpp)
  target_link_libraries(parse_fuzz PRIVATE secops_core)
  target_link_options(parse_fuzz PRIVATE -fsanitize=fuzzer)
endif()

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS secops RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/secops.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/secops.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/secops)
# The background fetch, for `systemctl --user enable --now secops-fetch.timer`.
install(FILES share/secops-fetch.timer DESTINATION ${CMAKE_INSTALL_DATADIR}/systemd/user)
install(CODE "set(secops_source \"${CMAKE_SOURCE_DIR}\")
set(secops_bindir \"${CMAKE_INSTALL_BINDIR}\")
set(secops_datadir \"${CMAKE_INSTALL_DATADIR}\")")
install(SCRIPT share/install-service.cmake)
