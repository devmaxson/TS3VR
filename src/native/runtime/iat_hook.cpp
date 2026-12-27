#include "iat_hook.h"

#include <cstring>

namespace ts3vr {

bool patch_import(
    HMODULE image,
    const char* imported_module,
    const char* imported_function,
    void* replacement,
    void** original) {
    if (!image) {
        return false;
    }
    auto* base = reinterpret_cast<unsigned char*>(image);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return false;
    }
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return false;
    }
    const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!directory.VirtualAddress) {
        return false;
    }
    auto* descriptor = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress);
    for (; descriptor->Name; ++descriptor) {
        const char* module_name = reinterpret_cast<const char*>(base + descriptor->Name);
        if (_stricmp(module_name, imported_module) != 0) {
            continue;
        }
        auto* names = descriptor->OriginalFirstThunk
            ? reinterpret_cast<IMAGE_THUNK_DATA32*>(base + descriptor->OriginalFirstThunk)
            : reinterpret_cast<IMAGE_THUNK_DATA32*>(base + descriptor->FirstThunk);
        auto* addresses = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + descriptor->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++addresses) {
            if (IMAGE_SNAP_BY_ORDINAL32(names->u1.Ordinal)) {
                continue;
            }
            auto* import = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            if (std::strcmp(reinterpret_cast<const char*>(import->Name), imported_function) != 0) {
                continue;
            }
            DWORD old_protection = 0;
            if (!VirtualProtect(&addresses->u1.Function, sizeof(addresses->u1.Function), PAGE_READWRITE, &old_protection)) {
                return false;
            }
            if (original) {
                *original = reinterpret_cast<void*>(addresses->u1.Function);
            }
            InterlockedExchange(reinterpret_cast<volatile LONG*>(&addresses->u1.Function), reinterpret_cast<LONG>(replacement));
            DWORD ignored = 0;
            VirtualProtect(&addresses->u1.Function, sizeof(addresses->u1.Function), old_protection, &ignored);
            FlushInstructionCache(GetCurrentProcess(), &addresses->u1.Function, sizeof(addresses->u1.Function));
            return true;
        }
    }
    return false;
}

bool patch_vtable_slot(void* object, size_t slot, void* replacement, void** original) {
    if (!object) {
        return false;
    }
    auto*** object_as_vtable = reinterpret_cast<void***>(object);
    void** entry = &((*object_as_vtable)[slot]);
    DWORD old_protection = 0;
    if (!VirtualProtect(entry, sizeof(*entry), PAGE_EXECUTE_READWRITE, &old_protection)) {
        return false;
    }
    if (original && !*original) {
        *original = *entry;
    }
    InterlockedExchangePointer(entry, replacement);
    DWORD ignored = 0;
    VirtualProtect(entry, sizeof(*entry), old_protection, &ignored);
    FlushInstructionCache(GetCurrentProcess(), entry, sizeof(*entry));
    return true;
}

}  // namespace ts3vr
