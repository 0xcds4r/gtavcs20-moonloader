#include "MoonLoaderPlugin.hpp"
#include "vcsplugin.h"

extern "C" __declspec(dllexport) int VCSPLUGIN_Init(const VCSPLUGIN_Context* context)
{
    return moonloader::MoonLoaderPlugin::Instance().Initialize(
        context, reinterpret_cast<const void*>(&VCSPLUGIN_Init));
}
