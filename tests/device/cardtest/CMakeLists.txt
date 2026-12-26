# SPDX-License-Identifier: GPL-2.0-or-later
# Not part of a release: shows on a Maschine+ whether, and how fast, a plug-in can write to the card.
# Copy this folder and plugins/linksend/StemRecorder.* to plugins/cardtest in NI's examples.
lab_add_plugin(NightjarCardTest VERSION 0.0.1
    StemRecorder.cpp
    CardTestPlugin.cpp)
target_compile_options(NightjarCardTest PRIVATE -fvisibility=hidden -fvisibility-inlines-hidden -fno-gnu-unique)
target_link_options(NightjarCardTest PRIVATE -Wl,-Bsymbolic)
target_link_libraries(NightjarCardTest PRIVATE ${CMAKE_DL_LIBS})
