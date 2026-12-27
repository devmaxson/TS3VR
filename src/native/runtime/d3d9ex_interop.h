#pragma once

#include <d3d9.h>

namespace ts3vr {

bool d3d9ex_interop_create(IDirect3DDevice9* device, UINT adapter);
void d3d9ex_interop_release();

}  // namespace ts3vr
