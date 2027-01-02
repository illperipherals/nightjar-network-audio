# SPDX-License-Identifier: GPL-2.0-or-later
# Nightjar Send contains Ableton Link (GPLv2+): the built plug-in is GPLv2+.
set(LINK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../link" CACHE PATH "Ableton Link checkout, tag Link-5.0b4")
if(EXISTS /opt/link/AbletonLinkConfig.cmake)
    set(LINK_DIR /opt/link)
endif()
include(${LINK_DIR}/cmake_include/ConfigureAbletonLink.cmake)
ConfigureAbletonLink(${LINK_DIR})

lab_add_plugin(NightjarSend VERSION 0.10.0
    LinkSender.cpp
    SoundColor.cpp
    StemRecorder.cpp
    LinkSendPlugin.cpp)
target_link_libraries(NightjarSend PRIVATE Ableton::Link ${CMAKE_DL_LIBS})
# Maschine has its own copy of Link in the same process. Nothing of this copy may be visible to, or
# replaced by, the host's: hidden symbols, no process-wide unique symbols, local binding.
target_compile_options(NightjarSend PRIVATE -fvisibility=hidden -fvisibility-inlines-hidden -fno-gnu-unique)
target_link_options(NightjarSend PRIVATE -Wl,-Bsymbolic
    -Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map)
