# SPDX-FileCopyrightText: 2024 Nicolai Electronics
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
cmake_minimum_required(VERSION 3.10)
# The port kit's components, from the submodule at port-kit/.
set(EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/port-kit/components)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(application)

# The busiest functions run from PSRAM (components/nblood/hot/). Their bytes
# go into the app's read-only data right after the link, before the image.
get_property(bl_hot_script GLOBAL PROPERTY BL_HOT_SCRIPT)
get_property(bl_hot_fill GLOBAL PROPERTY BL_HOT_FILL)
idf_build_get_property(exe EXECUTABLE)
idf_build_get_property(python PYTHON)
target_link_options(${exe} PRIVATE "-T" "${bl_hot_script}")
set_property(TARGET ${exe} APPEND PROPERTY LINK_DEPENDS ${bl_hot_script} ${bl_hot_fill})
add_custom_command(TARGET ${exe} POST_BUILD COMMAND ${python} ${bl_hot_fill} $<TARGET_FILE:${exe}> VERBATIM)
