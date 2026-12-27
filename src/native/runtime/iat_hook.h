#pragma once

#include <windows.h>

namespace ts3vr {

bool patch_import(
    HMODULE image,
    const char* imported_module,
    const char* imported_function,
    void* replacement,
    void** original);

bool patch_vtable_slot(void* object, size_t slot, void* replacement, void** original);

}  // namespace ts3vr
