#pragma once

#include <cstddef>
#include <cstdint>

namespace mfmtw::feral {

struct HookStats {
  int installed = 0;
  int failed = 0;
};

// While alive on the current thread, Patch*/Install* functions validate all
// preconditions, expected bytes, RIP targets, and fixup bounds without mutating
// target code, vtables, trampolines, or output pointers.
class ScopedPatchVerifyOnly {
 public:
  ScopedPatchVerifyOnly();
  ~ScopedPatchVerifyOnly();
  ScopedPatchVerifyOnly(const ScopedPatchVerifyOnly&) = delete;
  ScopedPatchVerifyOnly& operator=(const ScopedPatchVerifyOnly&) = delete;

 private:
  bool prev_;
};

void InitHookEngine(uintptr_t main_slide, uintptr_t text_start, uintptr_t text_end);
uintptr_t MainSlide();
uintptr_t TextStart();
uintptr_t TextEnd();

inline uintptr_t GameAddr(uint64_t static_va) {
  return static_cast<uintptr_t>(static_va) + MainSlide();
}

template <typename T>
inline T* GamePtr(uint64_t static_va) {
  return reinterpret_cast<T*>(GameAddr(static_va));
}

template <typename Fn>
inline Fn GameFn(uint64_t static_va) {
  return reinterpret_cast<Fn>(GameAddr(static_va));
}

bool IsKnownFeralBinary();

struct RipRelFixup {
  uint8_t disp_offset;
  uint8_t insn_end_offset;
};

// Allocates read/write zeroed data memory within +-1.5 GB of the main __TEXT
// segment so 32-bit RIP-relative leaq/movq displacements can reach it.
void* AllocNearDataSlab(size_t size);

// Copies executable stub bytes into a near RX code slab within +-1.5 GB of
// main __TEXT and invalidates instruction caches.
void* EmitNearCode(const void* code, size_t len);

bool WriteMemory(uintptr_t addr, const void* data, size_t len, bool make_exec);

bool PatchBytes(uint64_t static_va, const uint8_t* expected, const uint8_t* replacement,
                size_t len, const char* label);

bool PatchRipDisp32(uint64_t insn_va, size_t disp_offset, size_t insn_len,
                    const uint8_t* expected_prefix, size_t prefix_len,
                    uint64_t expected_target_va, uint64_t new_target_va,
                    const char* label);

bool PatchRipDisp32ToAddr(uint64_t insn_va, size_t disp_offset, size_t insn_len,
                          const uint8_t* expected_prefix, size_t prefix_len,
                          uint64_t expected_target_va, uintptr_t new_target_addr,
                          const char* label);

bool PatchVtableSlot(uint64_t vtable_slot_va, uint64_t expected_target_va,
                     void* detour_fn, void** orig_out, const char* label);

bool PatchRawVtableSlot(void** slot_addr, const void* expected_target,
                        void* detour_fn, void** orig_out, const char* label);

bool InstallDetour(uint64_t static_va, size_t stolen_len,
                   const uint8_t* expected_prefix, size_t prefix_len,
                   void* detour_fn, void** trampoline_out, const char* label);

bool InstallDetourRelocated(uint64_t static_va, size_t stolen_len,
                            const uint8_t* expected_prefix, size_t prefix_len,
                            const RipRelFixup* fixups, size_t fixup_count,
                            void* detour_fn, void** trampoline_out,
                            const char* label);

bool InstallRawDetour(void* target_addr, size_t stolen_len, void* detour_fn,
                      void** trampoline_out, const char* label = nullptr);

bool InstallCallPatch(uint64_t static_va, size_t insn_len, const uint8_t* expected,
                      const void* stub_code, size_t stub_len, const char* label);

bool InstallMidFunctionJump(uint64_t static_va, size_t stolen_len,
                            const uint8_t* expected, void* target_fn,
                            const char* label);

}  // namespace mfmtw::feral
