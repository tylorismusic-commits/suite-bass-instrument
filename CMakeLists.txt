cmake_minimum_required(VERSION 3.16)
project(suite_bass VERSION 0.2.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
include(GNUInstallDirs)
enable_testing()

set(CLAP_DIR "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}/clap"
    CACHE PATH "Directory where the CLAP bundle is installed")
set(LV2_DIR "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}/lv2"
    CACHE PATH "Directory where the LV2 bundle is installed")

find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)
pkg_check_modules(FREETYPE REQUIRED IMPORTED_TARGET freetype2)
pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11)

add_library(suite_panel STATIC src/ui/panel.cpp)
target_include_directories(suite_panel PUBLIC src)
target_link_libraries(suite_panel PUBLIC PkgConfig::CAIRO PkgConfig::FREETYPE)

# libsfizz (BSD-2) renders the SFZ library. Build it static; we only need the
# C API.
set(SFIZZ_SHARED OFF CACHE BOOL "" FORCE)
set(SFIZZ_JACK OFF CACHE BOOL "" FORCE)
set(SFIZZ_RENDER OFF CACHE BOOL "" FORCE)
set(SFIZZ_TESTS OFF CACHE BOOL "" FORCE)
set(SFIZZ_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(SFIZZ_DEMOS OFF CACHE BOOL "" FORCE)
set(SFIZZ_DEVTOOLS OFF CACHE BOOL "" FORCE)
set(ENABLE_LTO OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/sfizz EXCLUDE_FROM_ALL)

add_executable(suite_ui_preview test/ui_preview.cpp)
target_link_libraries(suite_ui_preview PRIVATE suite_panel)

add_test(NAME suite_ui_preview
         COMMAND suite_ui_preview
         WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

# CLAP instrument.
set(SUITE_CLAP_INCLUDES
  "${CMAKE_SOURCE_DIR}/src"
  "${CMAKE_SOURCE_DIR}/third_party/clap/include"
  "${CMAKE_SOURCE_DIR}/third_party/sfizz/src")
add_library(suite_bass_clap MODULE src/clap/suite_bass_clap.cpp src/ui/panel.cpp)
target_include_directories(suite_bass_clap PRIVATE ${SUITE_CLAP_INCLUDES})
target_link_libraries(suite_bass_clap PRIVATE
  sfizz_static PkgConfig::CAIRO PkgConfig::FREETYPE PkgConfig::X11
  Threads::Threads ${CMAKE_DL_LIBS})
set_target_properties(suite_bass_clap PROPERTIES
  PREFIX "" OUTPUT_NAME "SuiteBass" SUFFIX ".clap"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/clap")

add_executable(suite_lv2_host_test test/lv2_host_test.cpp)
target_include_directories(suite_lv2_host_test PRIVATE
  "${CMAKE_SOURCE_DIR}/src" "${CMAKE_SOURCE_DIR}/third_party/clap/include")
target_link_libraries(suite_lv2_host_test PRIVATE ${CMAKE_DL_LIBS} Threads::Threads)
add_test(NAME suite_bass_lv2_host
         COMMAND suite_lv2_host_test $<TARGET_FILE:suite_bass_lv2>
         WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

add_executable(suite_engine_test test/test_engine.cpp)
target_include_directories(suite_engine_test PRIVATE
  "${CMAKE_SOURCE_DIR}/src" "${CMAKE_SOURCE_DIR}/third_party/sfizz/src")
target_link_libraries(suite_engine_test PRIVATE sfizz_static Threads::Threads)
add_test(NAME suite_engine COMMAND suite_engine_test)

add_executable(suite_bass_clap_host test/clap_host_test.cpp)
target_include_directories(suite_bass_clap_host PRIVATE
  "${CMAKE_SOURCE_DIR}/src"
  "${CMAKE_SOURCE_DIR}/third_party/clap/include")
target_link_libraries(suite_bass_clap_host PRIVATE PkgConfig::X11 ${CMAKE_DL_LIBS} Threads::Threads)
add_test(NAME suite_bass_clap_host
         COMMAND suite_bass_clap_host $<TARGET_FILE:suite_bass_clap>
         WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

# LV2 instrument and UI.
set(SUITE_LV2_BUNDLE "${CMAKE_BINARY_DIR}/lv2/suite-bass.lv2")
add_library(suite_bass_lv2 MODULE src/suite_bass_lv2.cpp)
target_include_directories(suite_bass_lv2 PRIVATE ${SUITE_CLAP_INCLUDES})
target_link_libraries(suite_bass_lv2 PRIVATE
  sfizz_static Threads::Threads)
set_target_properties(suite_bass_lv2 PROPERTIES
  PREFIX "" OUTPUT_NAME "suite_bass" LIBRARY_OUTPUT_DIRECTORY "${SUITE_LV2_BUNDLE}")

add_library(suite_bass_lv2_ui MODULE src/ui/lv2_ui.cpp src/ui/panel.cpp)
target_include_directories(suite_bass_lv2_ui PRIVATE ${SUITE_CLAP_INCLUDES})
target_link_libraries(suite_bass_lv2_ui PRIVATE
  PkgConfig::CAIRO PkgConfig::FREETYPE PkgConfig::X11 Threads::Threads)
set_target_properties(suite_bass_lv2_ui PROPERTIES
  PREFIX "" OUTPUT_NAME "suite_bass_ui" LIBRARY_OUTPUT_DIRECTORY "${SUITE_LV2_BUNDLE}")

add_executable(suite_fretboard_test test/fretboard_test.cpp)
target_link_libraries(suite_fretboard_test PRIVATE suite_panel)
add_test(NAME suite_fretboard COMMAND suite_fretboard_test)

add_executable(suite_ttl_gen tools/gen_ttl.cpp)
target_include_directories(suite_ttl_gen PRIVATE "${CMAKE_SOURCE_DIR}/src")
add_custom_target(suite_ttl ALL
  COMMAND ${CMAKE_COMMAND} -E make_directory
          "${CMAKE_SOURCE_DIR}/lv2/suite-bass.lv2"
  COMMAND suite_ttl_gen --root "${CMAKE_SOURCE_DIR}"
  DEPENDS suite_ttl_gen
  COMMENT "Generating LV2 TTL")

foreach(tgt suite_bass_clap suite_bass_lv2 suite_bass_lv2_ui)
  add_dependencies(${tgt} suite_ttl)
endforeach()

add_custom_command(TARGET suite_bass_lv2 POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${CMAKE_SOURCE_DIR}/lv2/suite-bass.lv2/suite_bass.ttl"
          "${CMAKE_SOURCE_DIR}/lv2/suite-bass.lv2/manifest.ttl"
          "${CMAKE_SOURCE_DIR}/assets/fonts/Jost-ExtraBold.ttf"
          "${CMAKE_SOURCE_DIR}/assets/fonts/OFL.txt"
          "${CMAKE_SOURCE_DIR}/assets/fonts/Rasa-Bold.ttf"
          "${CMAKE_SOURCE_DIR}/assets/fonts/Rasa-OFL.txt"
          "${CMAKE_SOURCE_DIR}/assets/bass/blue_bass.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/black_bass.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/blue_shadow.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/black_shadow.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/blue_rim.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/black_rim.png"
          "${SUITE_LV2_BUNDLE}/")
add_custom_command(TARGET suite_bass_lv2_ui POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${CMAKE_SOURCE_DIR}/lv2/suite-bass.lv2/suite_bass.ttl"
          "${CMAKE_SOURCE_DIR}/lv2/suite-bass.lv2/manifest.ttl"
          "${CMAKE_SOURCE_DIR}/assets/fonts/Jost-ExtraBold.ttf"
          "${CMAKE_SOURCE_DIR}/assets/fonts/OFL.txt"
          "${CMAKE_SOURCE_DIR}/assets/fonts/Rasa-Bold.ttf"
          "${CMAKE_SOURCE_DIR}/assets/fonts/Rasa-OFL.txt"
          "${CMAKE_SOURCE_DIR}/assets/bass/blue_bass.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/black_bass.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/blue_shadow.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/black_shadow.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/blue_rim.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/black_rim.png"
          "${SUITE_LV2_BUNDLE}/")

# Install and distribution.
install(FILES "$<TARGET_FILE:suite_bass_clap>" DESTINATION "${CLAP_DIR}")
install(DIRECTORY "${CMAKE_BINARY_DIR}/clap/SuiteBass.resources"
        DESTINATION "${CLAP_DIR}")
install(FILES
  "${SUITE_LV2_BUNDLE}/suite_bass.so"
  "${SUITE_LV2_BUNDLE}/suite_bass_ui.so"
  "${SUITE_LV2_BUNDLE}/suite_bass.ttl"
  "${SUITE_LV2_BUNDLE}/manifest.ttl"
  "${SUITE_LV2_BUNDLE}/Jost-ExtraBold.ttf"
  "${SUITE_LV2_BUNDLE}/OFL.txt"
  "${SUITE_LV2_BUNDLE}/Rasa-Bold.ttf"
  "${SUITE_LV2_BUNDLE}/Rasa-OFL.txt"
  "${SUITE_LV2_BUNDLE}/blue_bass.png"
  "${SUITE_LV2_BUNDLE}/black_bass.png"
  "${SUITE_LV2_BUNDLE}/blue_shadow.png"
  "${SUITE_LV2_BUNDLE}/black_shadow.png"
  "${SUITE_LV2_BUNDLE}/blue_rim.png"
  "${SUITE_LV2_BUNDLE}/black_rim.png"
  DESTINATION "${LV2_DIR}/suite-bass.lv2")

add_custom_target(dist
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/dist"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${CMAKE_SOURCE_DIR}/README.md"
          "${CMAKE_SOURCE_DIR}/LICENSE"
          "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
          "${CMAKE_BINARY_DIR}/"
  COMMAND ${CMAKE_COMMAND} -E tar czf
          "dist/suite-bass-${PROJECT_VERSION}-linux-x86_64.tar.gz"
          README.md LICENSE THIRD_PARTY_NOTICES.md
          clap/SuiteBass.clap clap/SuiteBass.resources
          lv2/suite-bass.lv2
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
  DEPENDS suite_bass_clap suite_bass_lv2 suite_bass_lv2_ui
  COMMENT "Packing suite-bass-${PROJECT_VERSION}")

add_custom_command(TARGET suite_bass_clap POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory
          "$<TARGET_FILE_DIR:suite_bass_clap>/SuiteBass.resources"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${CMAKE_SOURCE_DIR}/assets/fonts/Jost-ExtraBold.ttf"
          "${CMAKE_SOURCE_DIR}/assets/fonts/OFL.txt"
          "${CMAKE_SOURCE_DIR}/assets/fonts/Rasa-Bold.ttf"
          "${CMAKE_SOURCE_DIR}/assets/fonts/Rasa-OFL.txt"
          "${CMAKE_SOURCE_DIR}/assets/bass/blue_bass.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/black_bass.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/blue_shadow.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/black_shadow.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/blue_rim.png"
          "${CMAKE_SOURCE_DIR}/assets/bass/black_rim.png"
          "$<TARGET_FILE_DIR:suite_bass_clap>/SuiteBass.resources/")
