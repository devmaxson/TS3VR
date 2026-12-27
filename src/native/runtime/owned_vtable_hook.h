#pragma once
#include <windows.h>

namespace ts3vr {
enum class OwnedHookRestore { Unchanged, Restored, Unowned, Failed };

// Reset may restore D3D9's original shader dispatch entries in place. Reclaim
// only that exact original entry; never capture our hook as its own original,
// chain through a previous generation, or overwrite another owner's hook.
inline OwnedHookRestore restore_owned_vtable_entry(
    void** entry, void* original, void* hook) noexcept {
    if (!entry || !original || !hook || original == hook)
        return OwnedHookRestore::Failed;
    if (*entry == hook) return OwnedHookRestore::Unchanged;
    if (*entry != original) return OwnedHookRestore::Unowned;
    DWORD protection = 0;
    if (!VirtualProtect(entry, sizeof(*entry), PAGE_EXECUTE_READWRITE, &protection))
        return OwnedHookRestore::Failed;
    void* const previous = InterlockedCompareExchangePointer(entry, hook, original);
    DWORD ignored = 0;
    const bool protected_again = VirtualProtect(entry, sizeof(*entry), protection, &ignored) != FALSE;
    if (previous == original)
        FlushInstructionCache(GetCurrentProcess(), entry, sizeof(*entry));
    if (!protected_again) return OwnedHookRestore::Failed;
    if (previous == original) return OwnedHookRestore::Restored;
    return previous == hook ? OwnedHookRestore::Unchanged : OwnedHookRestore::Unowned;
}
} // namespace ts3vr
