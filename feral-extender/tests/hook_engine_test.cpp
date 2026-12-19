#include "hook_engine.h"

#include <sys/mman.h>
#include <unistd.h>

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

// A small RWX code page containing a clean 17-byte SysV x86_64 function so
// InstallRawDetour can be exercised deterministically under Rosetta 2 without
// depending on compiler frame-size optimization choices.
uint8_t* MakeSampleFunction(int addend) {
  void* page = ::mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  assert(page != MAP_FAILED);
  auto* p = static_cast<uint8_t*>(page);
  // 55                      push %rbp
  // 48 89 e5                mov  %rsp, %rbp
  // 48 81 ec 40 00 00 00    sub  $0x40, %rsp
  // 90 90 90 90             nop x4          (total 14+3 = 17 bytes clean)
  // 89 f8                   mov  %edi, %eax
  // 05 <addend32>           add  $addend, %eax
  // 48 81 c4 40 00 00 00    add  $0x40, %rsp
  // 5d                      pop  %rbp
  // c3                      retq
  const uint8_t prologue[] = {
      0x55, 0x48, 0x89, 0xE5, 0x48, 0x81, 0xEC, 0x40, 0x00, 0x00, 0x00, 0x90, 0x90, 0x90, 0x90,
      0x89, 0xF8, 0x05};
  std::memcpy(p, prologue, sizeof(prologue));
  std::memcpy(p + sizeof(prologue), &addend, sizeof(addend));
  const uint8_t epilogue[] = {0x48, 0x81, 0xC4, 0x40, 0x00, 0x00, 0x00, 0x5D, 0xC3};
  std::memcpy(p + sizeof(prologue) + sizeof(addend), epilogue, sizeof(epilogue));
  assert(::mprotect(page, 4096, PROT_READ | PROT_EXEC) == 0);
  return p;
}

using SampleFn = int (*)(int);
SampleFn g_orig_sample = nullptr;
int g_detour_hits = 0;

int SampleDetour(int x) {
  ++g_detour_hits;
  return g_orig_sample(x) * 2;
}

int VtableTargetOrig(int a, int b) { return a + b; }
using VtableFn = int (*)(int, int);
VtableFn g_orig_vt = nullptr;

int VtableTargetDetour(int a, int b) {
  return g_orig_vt(a, b) + 100;
}

}  // namespace

int main() {
  using namespace mfmtw::feral;

  // 1. Test real x86_64 inline detour + trampoline call-through.
  uint8_t* code = MakeSampleFunction(5);
  auto fn = reinterpret_cast<SampleFn>(code);
  assert(fn(10) == 15);

  // Prefix check + detour via slide=0 helper
  const bool installed = InstallRawDetour(code, 15, reinterpret_cast<void*>(&SampleDetour),
                                          reinterpret_cast<void**>(&g_orig_sample), "sample");
  assert(installed);
  assert(g_orig_sample != nullptr);
  assert(fn(10) == 30);
  assert(g_detour_hits == 1);
  assert(g_orig_sample(10) == 15);

  // 2. Test PatchVtableSlot on a strictly read-only aligned page.
  const size_t ps = static_cast<size_t>(::sysconf(_SC_PAGESIZE));
  void* vt_page = ::mmap(nullptr, ps, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  assert(vt_page != MAP_FAILED);
  auto** slots = static_cast<void**>(vt_page);
  slots[0] = reinterpret_cast<void*>(&VtableTargetOrig);
  assert(::mprotect(vt_page, ps, PROT_READ) == 0);

  // Mismatch must be rejected without modifying the slot.
  assert(!PatchRawVtableSlot(&slots[0], reinterpret_cast<const void*>(0x1234),
                             reinterpret_cast<void*>(&VtableTargetDetour),
                             reinterpret_cast<void**>(&g_orig_vt), "vt_mismatch"));
  assert(slots[0] == reinterpret_cast<void*>(&VtableTargetOrig));

  // Matching expected target succeeds and restores read protection.
  assert(PatchRawVtableSlot(&slots[0], reinterpret_cast<const void*>(&VtableTargetOrig),
                            reinterpret_cast<void*>(&VtableTargetDetour),
                            reinterpret_cast<void**>(&g_orig_vt), "vt_ok"));
  auto vt_call = reinterpret_cast<VtableFn>(slots[0]);
  assert(vt_call(3, 4) == 107);

  // 3. Test ScopedPatchVerifyOnly (no mutations when verifying, rejects mismatches).
  InitHookEngine(0, 0x100000000ULL, 0x100010000ULL);
  uint8_t* code2 = MakeSampleFunction(9);
  const uint64_t code2_va = reinterpret_cast<uint64_t>(code2);
  const uint8_t match_prefix[4] = {0x55, 0x48, 0x89, 0xE5};
  const uint8_t repl[4] = {0x90, 0x90, 0x90, 0x90};
  void* tramp2 = nullptr;
  void* vt_orig2 = nullptr;
  {
    ScopedPatchVerifyOnly verify_guard;
    assert(PatchBytes(code2_va, match_prefix, repl, 4, "verify_patch_ok"));
    assert(!PatchBytes(code2_va, repl, repl, 4, "verify_patch_bad"));
    assert(InstallDetour(code2_va, 15, match_prefix, sizeof(match_prefix),
                         reinterpret_cast<void*>(&SampleDetour), &tramp2, "verify_detour_ok"));
    assert(PatchRawVtableSlot(&slots[0], reinterpret_cast<const void*>(&VtableTargetDetour),
                              reinterpret_cast<void*>(&VtableTargetOrig), &vt_orig2,
                              "verify_vt_ok"));
  }
  // Verify nothing was mutated: fn2 still returns 10 + 9, tramp2/vt_orig2 unset, slots[0] unchanged.
  assert(tramp2 == nullptr);
  assert(vt_orig2 == nullptr);
  assert(slots[0] == reinterpret_cast<void*>(&VtableTargetDetour));
  assert(reinterpret_cast<SampleFn>(code2)(10) == 19);

  // 4. Test PatchBytes mismatch rejection (uses InitHookEngine slide=0).
  const uint8_t wrong_expected[4] = {0xAA, 0xBB, 0xCC, 0xDD};
  const uint64_t code_va = reinterpret_cast<uint64_t>(code);
  assert(!PatchBytes(code_va, wrong_expected, repl, 4, "mismatch_test"));

  // 5. Non-target process detection returns false cleanly.
  assert(!IsKnownFeralBinary());

  std::puts("hook_engine_test: all assertions passed");
  return 0;
}
