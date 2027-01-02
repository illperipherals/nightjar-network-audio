# SPDX-License-Identifier: GPL-2.0-or-later
# Nightjar Receive contains Ableton Link (GPLv2+): the built plug-in is GPLv2+.
set(LINK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../link" CACHE PATH "Ableton Link checkout, tag Link-5.0b4")
if(EXISTS /opt/link/AbletonLinkConfig.cmake)
    set(LINK_DIR /opt/link)
endif()
include(${LINK_DIR}/cmake_include/ConfigureAbletonLink.cmake)
if(NOT TARGET Ableton::Link)
    ConfigureAbletonLink(${LINK_DIR})
endif()

lab_add_plugin(NightjarReceive VERSION 0.10.0
    LinkReceiver.cpp
    LinkReceivePlugin.cpp)
target_link_libraries(NightjarReceive PRIVATE Ableton::Link)
# Maschine has its own copy of Link in the same process. Nothing of this copy may be visible to, or
# replaced by, the host's: hidden symbols, no process-wide unique symbols, local binding.
target_compile_options(NightjarReceive PRIVATE -fvisibility=hidden -fvisibility-inlines-hidden -fno-gnu-unique)
target_link_options(NightjarReceive PRIVATE -Wl,-Bsymbolic
    -Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map)
