# Compiles the game and the platform code (src/port) into object files. Do not run
# it by hand: "tools/link_check.py --aurora" sets up MSVC, runs it, and links the
# object files with Aurora to the program.

cmake_minimum_required(VERSION 3.25)
project(wii-sports-native LANGUAGES C CXX)

if(NOT MSVC)
    message(FATAL_ERROR "Only MSVC is set up so far")
endif()

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_definitions(
    _USE_MATH_DEFINES
    _CRT_SECURE_NO_WARNINGS
    VERSION_RSPE01_01
    BUILD_VERSION=1
    PACK_SPORTS
    NDEBUG
    NONMATCHING
    NW4R_PRODUCT
    NW4R_VERSION=20070608
    NW4R_BIG_ENDIAN
    EGG_RELEASE
    RP_PRODUCT
    REVOLUTION)

add_compile_options(
    /W0
    # The source is UTF-8. Without this, MSVC reads it in the code page of Windows
    # and breaks the Japanese and full-width text
    /utf-8
    # LINE() in include/decomp/assertion.h needs a preprocessor that follows the
    # standard
    /Zc:preprocessor
    # A pointer stored in 32 bits is an error, as in tools/clang_check.py, and so
    # is a 32-bit number that becomes a pointer (4312). Small numbers in a void*
    # go through std::intptr_t
    /we4302 /we4311 /we4312
    # Messages name the source files. Without this, they show where the folder is on
    # the PC that built it
    "/d1trimfile:$<SHELL_PATH:${CMAKE_SOURCE_DIR}/>"
    $<$<COMPILE_LANGUAGE:CXX>:/permissive>
    # Without this, lang.h takes the compiler for C++98
    $<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>)

include_directories(include include/Pack)

# These folders have to come after the ones of the system: include/nw4r/math.h
# would hide the math.h of the system. CMake adds the list below last.
file(GLOB_RECURSE late_dirs LIST_DIRECTORIES true
    "${CMAKE_SOURCE_DIR}/include/egg/*"
    "${CMAKE_SOURCE_DIR}/include/revolution/BTE/*")
list(FILTER late_dirs EXCLUDE REGEX "\\.[A-Za-z]+$")
set(system_dirs "$ENV{INCLUDE}")
if(NOT system_dirs)
    message(FATAL_ERROR "Run this in a developer prompt of Visual Studio")
endif()
file(TO_CMAKE_PATH "${system_dirs}" system_dirs)
foreach(lang C CXX)
    set(CMAKE_${lang}_STANDARD_INCLUDE_DIRECTORIES
        ${system_dirs}
        "${CMAKE_SOURCE_DIR}/include/nw4r"
        "${CMAKE_SOURCE_DIR}/include/egg"
        "${CMAKE_SOURCE_DIR}/include/revolution/BTE"
        ${late_dirs})
endforeach()

# Copies of code that is also in another file. The original build does not use
# them either.
set(unused_files
    "${CMAKE_SOURCE_DIR}/src/Pack/RPGraphics/RPGrpModelMisc.cpp"
    "${CMAKE_SOURCE_DIR}/src/nw4r/ef/ef_drawstrategybuilder.cpp"
    "${CMAKE_SOURCE_DIR}/src/nw4r/ef/ef_emform.cpp")

# Adds the files of one source folder as a set of object files
function(add_source_folder name folder)
    file(GLOB_RECURSE files CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/src/${folder}/*.cpp"
        "${CMAKE_SOURCE_DIR}/src/${folder}/*.c")
    list(REMOVE_ITEM files ${unused_files})
    add_library(${name} OBJECT ${files})
endfunction()

add_source_folder(RPUtility Pack/RPUtility)
add_source_folder(RPBowScene Pack/RPSports/RPBowScene)

# The rest of the source. It is a target of its own, so that a check of Bowling
# alone stays short. tools/link_check.py builds it with --others and --aurora.
set(other_folders
    Pack/RPAudio
    Pack/RPGraphics
    Pack/RPKernel
    Pack/RPSystem
    Pack/RPSports/RPBoxScene
    Pack/RPSports/RPBsbScene
    Pack/RPSports/RPGolScene
    Pack/RPSports/RPSportsCommon
    Pack/RPSports/RPTnsScene
    RVLFaceLib
    egg
    homebuttonMiniLib
    nw4r
    port
    revolution)
add_library(program OBJECT EXCLUDE_FROM_ALL src/main.cpp)
add_custom_target(other_source)
add_dependencies(other_source program)
foreach(folder IN LISTS other_folders)
    get_filename_component(name "${folder}" NAME)
    add_source_folder(${name} "${folder}")
    set_target_properties(${name} PROPERTIES EXCLUDE_FROM_ALL ON)
    add_dependencies(other_source ${name})
endforeach()

# Links Bowling without a main and without the rest of the game. This fails on
# purpose: the linker's errors are the list of what Bowling needs from outside.
add_library(bowling_link_check SHARED EXCLUDE_FROM_ALL
    $<TARGET_OBJECTS:RPUtility>
    $<TARGET_OBJECTS:RPBowScene>)
set_target_properties(bowling_link_check PROPERTIES LINKER_LANGUAGE CXX)
target_link_options(bowling_link_check PRIVATE /INCREMENTAL:NO)
