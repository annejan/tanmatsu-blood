# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The DOSBox OPL2/OPL3 emulator (dosbox/dbopl.cpp, GPL-2.0-or-later, The
# DOSBox Team) under the names of NBlood's own one (opl3.cpp, Nuked OPL3),
# for the MIDI music. dosbox/ and common/ are unchanged copies from
# libADLMIDI 117a2d7 (src/chips/dosbox/, src/chips/common/): see REUSE.toml.
#
# Nuked OPL3 takes 335 million instructions for a second of music, which is
# all that a core has. This one takes 27 to 41 million at 22050 Hz (counted
# with an instruction simulator on Blood's songs).
idf_component_register(
    SRCS opl3_dbopl.cpp dosbox/dbopl.cpp
    PRIV_INCLUDE_DIRS .
    PRIV_REQUIRES heap
    LDFRAGMENTS linker.lf)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -w)
