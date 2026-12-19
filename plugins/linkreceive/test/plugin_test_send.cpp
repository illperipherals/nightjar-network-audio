// SPDX-License-Identifier: GPL-2.0-or-later
// Part of plugin_test.cpp: both plug-ins in one program, so without their factories.
#define GetPluginFactory sendFactory
#include "../../linksend/LinkSendPlugin.cpp"
Steinberg::FUnknown *newSend() { return linksend::Plugin::createInstance(nullptr); }
