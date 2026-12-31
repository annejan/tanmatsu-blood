# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# NBlood, the port of Blood to the EDuke32 Build engine, as an ESP-IDF
# component.
#
# NBlood/ is the unchanged upstream (a git submodule). The configure step
# copies the folders that this build needs to the build folder and changes
# the copies (the patch list below). Not built:
#  - build/src/sdlayer.cpp, softsurface.cpp: port/bl_layer.cpp
#  - build/src/loguru.cpp: port/bl_log.cpp
#  - build/src/smmalloc*.cpp: port/bl_memory.cpp
#  - audiolib/src/driver_sdl.cpp: port/bl_audio.cpp
#  - audiolib/src/opl3.cpp: ../dbopl
#  - audiolib/src/driver_sf2.cpp (sound fonts): port/bl_stubs.cpp
#  - build/src/mmulti.cpp, communityapi.cpp: port/bl_stubs.cpp
#  - OpenGL, Polymer, imgui, the map editor, network play. flac.cpp, vorbis.cpp
#    and xmp.cpp are empty without their HAVE_ defines
#  - the "modern map" extensions (nnext*, aicdud, aipatrol): 320 KB of code
#    and 1.9 MB of memory for maps that the original game does not have

set(NB_SRC ${CMAKE_CURRENT_LIST_DIR}/NBlood/source)
set(NB ${CMAKE_CURRENT_BINARY_DIR}/source) # the copies

if(NOT EXISTS ${NB_SRC}/blood/src/blood.cpp)
    message(FATAL_ERROR "NBlood is missing. Run: git submodule update --init")
endif()

set(blood_names
    actor ai aibat aibeast aiboneel aiburn aicaleb aicerber aicult aigarg aighost aigilbst aihand aihound aiinnoc aipod
    airat aispid aitchern aizomba aizombf asound barf blood callback choke common config controls credits db demo dude
    endgame eventq fire fx gamemenu gameutil getopt gfx gib globals gui inifile iob levels loadsave map2d menu messages
    mirrors misc network osdcmd player qav qheap replace resource screen sectorfx seq sfx sound tile trig triggers view
    warp weapon)
set(build_names
    2d a-c baselayer cache1d clip colmatch common compat cpuid crc32 defs engine fix16 hash hightile klzw
    kplib md4 mhk mutex osd palette pngwrite pragmas screenshot screentext scriptfile sjson smalltextfont textfont tiles
    timer vfs)
set(build_c_names lz4 miniz miniz_tdef miniz_tinfl xxhash)
set(audio_names
    driver_adlib drivers flac formats fx_man gmtimbre midi mix mixst multivoc music pitch vorbis xa xmp)
set(mact_names animlib control joystick keyboard scriplib)
set(smacker_names BitReader FileStream HuffmanVLC LogError SmackerDecoder)

set(nb_srcs)
foreach(group "blood;blood/src" "build;build/src" "audio;audiolib/src" "mact;mact/src" "smacker;libsmackerdec/src")
    list(GET group 0 list_name)
    list(GET group 1 dir)
    foreach(name ${${list_name}_names})
        list(APPEND nb_srcs ${NB}/${dir}/${name}.cpp)
    endforeach()
endforeach()
foreach(name ${build_c_names})
    list(APPEND nb_srcs ${NB}/build/src/${name}.c)
endforeach()

set(port_srcs
    port/bl_audio.cpp
    port/bl_autorun.cpp
    port/bl_files.c
    port/bl_game.cpp
    port/bl_hot.c
    port/bl_hot_image.c
    port/bl_input.c
    port/bl_layer.cpp
    port/bl_log.cpp
    port/bl_memory.cpp
    port/bl_music.c
    port/bl_presses.cpp
    port/bl_stubs.cpp
    port/bl_tanmatsu.cpp
    port/bl_volume.c
)

set(copied_dirs blood/src build/src build/include audiolib/src audiolib/include mact/src mact/include
    libsmackerdec/src libsmackerdec/include imgui/include hmpplay/include)

set(nb_incs port/shim)
foreach(dir build/include mact/include audiolib/include glad/include voidwrap/include imgui/include
        libsmackerdec/include hmpplay/include blood/src build/src)
    list(APPEND nb_incs ${NB}/${dir})
endforeach()

# ESP-IDF reads this file twice; the first pass must make nothing.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(NB_PATCHED "")

    # nb_patch(<file> <old> <new> ...): each old text must be there exactly
    # once. After a submodule update that moves it, the configure step stops
    # here. "@SEMI@" stands for a semicolon.
    function(nb_patch rel)
        file(READ ${NB_SRC}/${rel} text)
        # By number: a list of the arguments would lose the empty ones.
        math(EXPR odd "${ARGC} % 2")
        if(NOT odd)
            message(FATAL_ERROR "${rel}: an old text without a new one")
        endif()
        set(i 1)
        while(i LESS ARGC)
            set(old "${ARGV${i}}")
            math(EXPR i "${i} + 1")
            set(new "${ARGV${i}}")
            math(EXPR i "${i} + 1")
            string(REPLACE "@SEMI@" ";" old "${old}")
            string(REPLACE "@SEMI@" ";" new "${new}")
            string(FIND "${text}" "${old}" first)
            string(FIND "${text}" "${old}" last REVERSE)
            if(first EQUAL -1 OR NOT first EQUAL last)
                message(FATAL_ERROR "${rel}: the text to change is not there exactly once: ${old}")
            endif()
            string(REPLACE "${old}" "${new}" text "${text}")
        endwhile()
        string(PREPEND text "// Changed at build time for tanmatsu-blood: see components/nblood/CMakeLists.txt there.\n#line 1\n")
        # Only when it differs: an unchanged copy is not compiled again.
        set(out ${NB}/${rel})
        set(have "")
        if(EXISTS ${out})
            file(READ ${out} have)
        endif()
        if(NOT "${have}" STREQUAL "${text}")
            file(WRITE ${out} "${text}")
        endif()
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${NB_SRC}/${rel})
        list(APPEND NB_PATCHED ${rel})
        set(NB_PATCHED "${NB_PATCHED}" PARENT_SCOPE)
    endfunction()

    include(${CMAKE_CURRENT_LIST_DIR}/patches.cmake)

    foreach(dir ${copied_dirs})
        file(GLOB names RELATIVE ${NB_SRC} ${NB_SRC}/${dir}/*.*)
        foreach(rel ${names})
            if(NOT rel IN_LIST NB_PATCHED AND NOT IS_DIRECTORY ${NB_SRC}/${rel})
                # Copies only when the contents differ.
                configure_file(${NB_SRC}/${rel} ${NB}/${rel} COPYONLY)
            endif()
        endforeach()
    endforeach()
    # Headers in folders of their own (glad/, KHR/).
    foreach(dir glad/include voidwrap/include)
        file(COPY ${NB_SRC}/${dir}/ DESTINATION ${NB}/${dir})
    endforeach()
endif()

idf_component_register(
    SRCS ${nb_srcs} ${port_srcs}
    INCLUDE_DIRS port
    PRIV_INCLUDE_DIRS ${nb_incs}
    PRIV_REQUIRES badge-bsp esp_mm esp_timer esp_pm fatfs sdmmc
                  tpk_display tpk_audio tpk_sdlog tpk_crashlog tpk_badge_hid tpk_profiler dbopl
    LDFRAGMENTS linker.lf
)
if(CMAKE_BUILD_EARLY_EXPANSION)
    return()
endif()

set(PORT ${CMAKE_CURRENT_LIST_DIR}/port)
set(engine_cpp_port port/bl_audio.cpp port/bl_game.cpp port/bl_layer.cpp port/bl_log.cpp port/bl_presses.cpp port/bl_stubs.cpp port/bl_tanmatsu.cpp)

set_property(SOURCE port/bl_audio.cpp APPEND PROPERTY INCLUDE_DIRECTORIES ${NB}/audiolib/src)

# As upstream's Common.mak, for the parts that this build has. ESP-IDF turns
# jump tables off for its own code that runs without the flash cache.
set(nb_defs
    B_LITTLE_ENDIAN=1 B_BIG_ENDIAN=0 NDEBUG NOASM NETCODE_DISABLE RENDERTYPESDL=1 SDL_TARGET=2
    app_main=blood_app_main)
set_property(SOURCE ${nb_srcs} ${engine_cpp_port} APPEND PROPERTY COMPILE_DEFINITIONS ${nb_defs})
set_property(SOURCE ${nb_srcs} ${engine_cpp_port} APPEND PROPERTY COMPILE_OPTIONS
    -include ${PORT}/bl_prefix.h
    -funsigned-char -fno-strict-aliasing -fjump-tables -ftree-switch-conversion -O2
    $<$<COMPILE_LANGUAGE:C>:-std=gnu11>
    $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++14>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-threadsafe-statics>)
# getpwuid(): port/bl_stubs.cpp.
set_property(SOURCE ${NB}/build/src/compat.cpp APPEND PROPERTY COMPILE_OPTIONS -include pwd.h)
# Upstream's code is not ours to fix: no warnings for it.
set_property(SOURCE ${nb_srcs} ${engine_cpp_port} APPEND PROPERTY COMPILE_OPTIONS -w)
set_property(SOURCE port/bl_input.c port/bl_files.c port/bl_memory.cpp port/bl_music.c APPEND PROPERTY COMPILE_OPTIONS -O2)

# Names without a slash, missing files and reads: port/bl_files.c. exit():
# port/bl_tanmatsu.cpp.
foreach(sym open close read lseek fopen opendir stat access unlink rename mkdir exit fflush
            sdmmc_read_sectors sdmmc_write_sectors)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=${sym}")
endforeach()

# The busiest functions run from PSRAM: hot/functions.txt as input sections of
# hot/hot.ld.in. The project's CMakeLists.txt adds the script to the app's
# link, ahead of ESP-IDF's own, and runs hot/fill_image.py after it.
set(BL_HOT_KB 288)
target_compile_definitions(${COMPONENT_LIB} PRIVATE BL_HOT_KB=${BL_HOT_KB})
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/hot/functions.txt)
file(STRINGS hot/functions.txt hot_lines REGEX "^[a-z]")
set(BL_HOT_INPUT "")
foreach(line ${hot_lines})
    string(REGEX REPLACE "^.* " "" name "${line}")
    string(REGEX REPLACE " .*$" "" from "${line}")
    if(from STREQUAL "maths")
        set(from "*libc.a:libm_*")
    else()
        set(from "*lib${from}.a:*")
    endif()
    # With the compiler's copies of it (.isra.0, .constprop.0, .part.0)
    string(APPEND BL_HOT_INPUT
        "        ${from}(.text.${name} .text.${name}.isra.* .text.${name}.constprop.* .text.${name}.part.* .rodata.${name})\n")
endforeach()
configure_file(hot/hot.ld.in ${CMAKE_CURRENT_BINARY_DIR}/hot.ld @ONLY)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,-u,bl_hot_load" "-Wl,-u,bl_hot_image")
set_property(GLOBAL PROPERTY BL_HOT_SCRIPT ${CMAKE_CURRENT_BINARY_DIR}/hot.ld)
set_property(GLOBAL PROPERTY BL_HOT_FILL ${CMAKE_CURRENT_LIST_DIR}/hot/fill_image.py)

if(BLOOD_RELEASE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BLOOD_RELEASE=1)
endif()
