// SPDX-License-Identifier: GPL-2.0-or-later
// Part of plugin_test.cpp: both plug-ins in one program, so without their factories.
#define GetPluginFactory receiveFactory
#include "../../linkreceive/LinkReceivePlugin.cpp"
Steinberg::FUnknown *newReceive() { return linkreceive::Plugin::createInstance(nullptr); }
