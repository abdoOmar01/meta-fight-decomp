cmake_minimum_required(VERSION 3.20)
project(meta-fight C)

set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

file(GLOB ROMS "${CMAKE_SOURCE_DIR}/*.nes")
list(GET ROMS 0 FIRST_ROM)
set(ROM "${FIRST_ROM}" CACHE FILEPATH "Path to the MetaFight (English v1.0) iNES ROM")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)

set(GEN "${CMAKE_SOURCE_DIR}/gen")
set(GEN_SOURCES ${GEN}/dispatch.c)
foreach(b RANGE 7)
  list(APPEND GEN_SOURCES ${GEN}/bank${b}.c)
endforeach()

file(GLOB TOOL_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tools/*.py)
file(GLOB OVERRIDE_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.c)
file(GLOB COVERAGE_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/coverage*.txt)

add_custom_command(
  OUTPUT ${GEN_SOURCES} ${GEN}/funcs.h ${GEN}/symbols.h ${GEN}/vars.h
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/recomp.py --rom ${ROM} --out ${GEN} --src ${CMAKE_SOURCE_DIR}/src
  DEPENDS ${TOOL_SOURCES} ${OVERRIDE_SOURCES} ${COVERAGE_FILES} ${CMAKE_SOURCE_DIR}/config/meta-fight.yaml ${ROM}
  COMMENT "Recompiling 6502 code from the ROM"
  VERBATIM)

# the game's data: from assets/ if that exists, see tools/assets.py
set(ASSETS "${CMAKE_SOURCE_DIR}/assets" CACHE PATH "Folder with the unpacked data of the game")
file(GLOB_RECURSE ASSET_FILES CONFIGURE_DEPENDS ${ASSETS}/*.tmx ${ASSETS}/*.yaml ${ASSETS}/*.txt ${ASSETS}/graphics/*.png)
set(ASSET_LIST "${CMAKE_BINARY_DIR}/asset_files.txt")     # changes when a file goes away
file(CONFIGURE OUTPUT ${ASSET_LIST} CONTENT "${ASSETS};${ASSET_FILES}\n")
file(GLOB ASSET_TOOLS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tools/editable/*.py)
set(ROM_DATA "${CMAKE_BINARY_DIR}/rom_data.c")
set(PACKED "${CMAKE_BINARY_DIR}/packed.nes")
add_custom_command(
  OUTPUT ${ROM_DATA} ${PACKED}
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/assets.py build ${ROM_DATA} ${PACKED} ${ROM} ${ASSETS}
  DEPENDS ${ASSET_LIST} ${ASSET_FILES} ${ASSET_TOOLS} ${CMAKE_SOURCE_DIR}/tools/assets.py ${CMAKE_SOURCE_DIR}/tools/rom.py ${ROM}
  COMMENT "Packing the game's data"
  VERBATIM)

# scenery behind the walls of the rooms
add_custom_command(
  OUTPUT ${GEN}/scenery.c
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/scenery.py ${GEN}/scenery.c ${PACKED}
  DEPENDS ${CMAKE_SOURCE_DIR}/tools/scenery.py ${CMAKE_SOURCE_DIR}/tools/rooms.py ${PACKED}
  VERBATIM)

add_executable(meta-fight
  runtime/main.c runtime/cpu.c runtime/ppu.c runtime/apu.c runtime/state.c runtime/mmc1.c runtime/wide.c runtime/grow.c runtime/settings.c runtime/decomp.c
  ${OVERRIDE_SOURCES}
  ${GEN_SOURCES} ${ROM_DATA} ${GEN}/scenery.c)

target_include_directories(meta-fight PRIVATE runtime ${GEN} ${SDL2_INCLUDE_DIRS})
target_compile_options(meta-fight PRIVATE "$<$<COMPILE_LANGUAGE:C>:-Wall;-Wno-unused-label;-Wno-unused-parameter>")
# generated code has very large functions; -O1 keeps compile time sane
set_source_files_properties(${GEN_SOURCES} ${ROM_DATA} PROPERTIES COMPILE_OPTIONS "-O1")

# the tank as the icon
if(WIN32)
  enable_language(RC)
  set(ICON "${CMAKE_BINARY_DIR}/meta-fight.ico")
  add_custom_command(
    OUTPUT ${ICON}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/icon.py ${ICON} ${PACKED}
    DEPENDS ${CMAKE_SOURCE_DIR}/tools/icon.py ${CMAKE_SOURCE_DIR}/tools/rom.py ${CMAKE_SOURCE_DIR}/runtime/ppu.c ${PACKED}
    COMMENT "Drawing the icon"
    VERBATIM)
  target_sources(meta-fight PRIVATE runtime/meta-fight.rc)
  target_include_directories(meta-fight PRIVATE ${CMAKE_BINARY_DIR})
  set_source_files_properties(runtime/meta-fight.rc PROPERTIES OBJECT_DEPENDS ${ICON})
endif()

option(STATIC_SDL "Link SDL2 statically" ON)
if(STATIC_SDL)
  string(REPLACE "-mwindows" "" SDL_LIBS "${SDL2_STATIC_LDFLAGS}")
  string(REPLACE "-lSDL2main" "" SDL_LIBS "${SDL_LIBS}")
  separate_arguments(SDL_LIBS)
  target_link_libraries(meta-fight PRIVATE -static ${SDL_LIBS})
else()
  target_link_libraries(meta-fight PRIVATE ${SDL2_LINK_LIBRARIES})
endif()

option(WIN32_GUI "Build as a Windows GUI app (no console window)" ON)
if(WIN32_GUI)
  target_link_options(meta-fight PRIVATE -mwindows)
endif()

option(TEST_COVERAGE "Count executed lines of src/, for tools/tested.py" OFF)
if(TEST_COVERAGE)
  set_source_files_properties(${OVERRIDE_SOURCES} PROPERTIES COMPILE_OPTIONS "--coverage;-O0")
  set_source_files_properties(runtime/main.c PROPERTIES COMPILE_DEFINITIONS COUNTERS="${CMAKE_BINARY_DIR}/runs")
  target_link_options(meta-fight PRIVATE --coverage)
endif()
