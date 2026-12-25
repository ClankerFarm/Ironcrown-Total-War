#include "hook_engine.h"

#include <libkern/OSCacheControl.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <mutex>

namespace mfmtw::feral {

namespace {

uintptr_t g_main_slide = 0;
uintptr_t g_text_start = 0;
uintptr_t g_text_end = 0;

std::mutex g_hook_mu;

struct TrampolineSlab {
  uint8_t* base = nullptr;
  size_t capacity = 0;
  size_t used = 0;
};

constexpr size_t kSlabBytes = 65536;
TrampolineSlab g_slab{};
TrampolineSlab g_near_code_slab{};
thread_local bool g_patch_verify_only = false;

size_t PageSize() {
  static const size_t ps = static_cast<size_t>(::sysconf(_SC_PAGESIZE));
  return ps > 0 ? ps : 4096;
}

uintptr_t AlignUp(uintptr_t val, size_t align) {
  return (val + align - 1u) & ~(align - 1u);
}

uintptr_t AlignDown(uintptr_t val, size_t align) {
  return val & ~(align - 1u);
}

void WriteAbsJump14(uint8_t* dst, uintptr_t target) {
  // FF 25 00 00 00 00 <uint64_t abs_target> -> jmpq *0(%rip)
  dst[0] = 0xFF;
  dst[1] = 0x25;
  dst[2] = 0x00;
  dst[3] = 0x00;
  dst[4] = 0x00;
  dst[5] = 0x00;
  const uint64_t addr64 = static_cast<uint64_t>(target);
  std::memcpy(dst + 6, &addr64, sizeof(addr64));
}

bool IsNearMainText(uintptr_t addr, size_t len) {
  if (g_text_start == 0 || g_text_end <= g_text_start) return true;
  const uintptr_t lo = addr;
  const uintptr_t hi = addr + len;
  auto fits = [](uintptr_t from, uintptr_t to) {
    const int64_t diff = static_cast<int64_t>(to) - static_cast<int64_t>(from);
    return diff >= -0x78000000LL && diff <= 0x78000000LL;
  };
  return fits(g_text_start, lo) && fits(g_text_start, hi) &&
         fits(g_text_end, lo) && fits(g_text_end, hi);
}

void* AllocNearVmLocked(size_t alloc_size) {
  const size_t ps = PageSize();
  const size_t aligned_sz = AlignUp(alloc_size, ps);
  uintptr_t anchor_start = g_text_start;
  uintptr_t anchor_end = g_text_end;
  if (anchor_start == 0 || anchor_end <= anchor_start) {
    const uintptr_t self_addr = reinterpret_cast<uintptr_t>(&IsKnownFeralBinary);
    anchor_start = AlignDown(self_addr, 0x10000u);
    anchor_end = anchor_start + 0x10000u;
  }

  // Probe upward from anchor_end + 64 MB up to anchor_start + 1.5 GB.
  const uintptr_t up_start = AlignUp(anchor_end + 0x04000000ULL, 0x10000ULL);
  const uintptr_t up_limit = anchor_start + 0x60000000ULL;
  for (uintptr_t cand = up_start; cand + aligned_sz <= up_limit; cand += 0x100000ULL) {
    mach_vm_address_t addr = static_cast<mach_vm_address_t>(cand);
    kern_return_t kr = mach_vm_allocate(mach_task_self(), &addr, aligned_sz, VM_FLAGS_FIXED);
    if (kr == KERN_SUCCESS) {
      return reinterpret_cast<void*>(addr);
    }
  }

  // Fallback: probe downward within 1.5 GB (staying safely above __PAGEZERO).
  const uintptr_t down_start = anchor_start > 0x00200000ULL ? AlignDown(anchor_start - 0x00200000ULL, 0x10000ULL) : 0;
  const uintptr_t down_min = anchor_start > 0x60000000ULL ? (anchor_start - 0x60000000ULL) : 0x00100000ULL;
  for (uintptr_t cand = down_start; cand >= down_min && cand > aligned_sz; cand -= 0x100000ULL) {
    mach_vm_address_t addr = static_cast<mach_vm_address_t>(cand);
    kern_return_t kr = mach_vm_allocate(mach_task_self(), &addr, aligned_sz, VM_FLAGS_FIXED);
    if (kr == KERN_SUCCESS) {
      return reinterpret_cast<void*>(addr);
    }
    if (cand < down_min + 0x100000ULL) break;
  }

  std::fprintf(stderr, "[ironcrown-feral] hook_engine: AllocNearVmLocked failed (size=0x%zx)\n", aligned_sz);
  return nullptr;
}

bool EnsureNearCodeSlabCapacity(size_t needed) {
  const size_t aligned = (needed + 15u) & ~size_t(15u);
  if (g_near_code_slab.base != nullptr &&
      g_near_code_slab.used + aligned <= g_near_code_slab.capacity &&
      IsNearMainText(reinterpret_cast<uintptr_t>(g_near_code_slab.base + g_near_code_slab.used),
                     aligned)) {
    return true;
  }
  const size_t alloc_size = aligned > kSlabBytes ? AlignUp(aligned, PageSize()) : kSlabBytes;
  void* mem = AllocNearVmLocked(alloc_size);
  if (!mem) return false;
  g_near_code_slab.base = static_cast<uint8_t*>(mem);
  g_near_code_slab.capacity = alloc_size;
  g_near_code_slab.used = 0;
  return true;
}

void* EmitNearCodeLocked(const void* code, size_t len) {
  if (!code || len == 0) return nullptr;
  if (!EnsureNearCodeSlabCapacity(len)) return nullptr;
  if (::mprotect(g_near_code_slab.base, g_near_code_slab.capacity, PROT_READ | PROT_WRITE) != 0) {
    std::fprintf(stderr, "[ironcrown-feral] hook_engine: mprotect RW on near code slab failed\n");
    return nullptr;
  }
  uint8_t* dst = g_near_code_slab.base + g_near_code_slab.used;
  std::memcpy(dst, code, len);
  g_near_code_slab.used += (len + 15u) & ~size_t(15u);
  if (::mprotect(g_near_code_slab.base, g_near_code_slab.capacity, PROT_READ | PROT_EXEC) != 0) {
    std::fprintf(stderr, "[ironcrown-feral] hook_engine: mprotect RX on near code slab failed\n");
    return nullptr;
  }
  ::sys_icache_invalidate(dst, len);
  return dst;
}

bool EnsureSlabCapacity(size_t needed) {
  const size_t aligned = (needed + 15u) & ~size_t(15u);
  if (g_slab.base != nullptr && g_slab.used + aligned <= g_slab.capacity) {
    return true;
  }
  const size_t alloc_size = aligned > kSlabBytes ? ((aligned + PageSize() - 1) & ~(PageSize() - 1)) : kSlabBytes;
  void* mem = ::mmap(nullptr, alloc_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  if (mem == MAP_FAILED) {
    std::fprintf(stderr, "[ironcrown-feral] hook_engine: mmap trampoline slab failed\n");
    return false;
  }
  g_slab.base = static_cast<uint8_t*>(mem);
  g_slab.capacity = alloc_size;
  g_slab.used = 0;
  return true;
}

void* BuildTrampolineLocked(const void* target_addr, size_t stolen_len,
                            const RipRelFixup* fixups, size_t fixup_count,
                            const char* tag) {
  const size_t total_len = stolen_len + 14;
  uint8_t buf[128];
  if (total_len > sizeof(buf)) return nullptr;

  std::memcpy(buf, target_addr, stolen_len);
  WriteAbsJump14(buf + stolen_len, reinterpret_cast<uintptr_t>(target_addr) + stolen_len);

  if (fixups != nullptr && fixup_count > 0) {
    // Must land in a near slab so rel32 operands remain within +-2 GB.
    if (!EnsureNearCodeSlabCapacity(total_len)) return nullptr;
    if (::mprotect(g_near_code_slab.base, g_near_code_slab.capacity, PROT_READ | PROT_WRITE) != 0) {
      std::fprintf(stderr, "[ironcrown-feral] hook %s: mprotect RW on near slab failed\n", tag);
      return nullptr;
    }
    uint8_t* dst = g_near_code_slab.base + g_near_code_slab.used;
    for (size_t i = 0; i < fixup_count; ++i) {
      const auto& f = fixups[i];
      if (f.disp_offset + 4u > stolen_len || f.insn_end_offset > stolen_len) {
        ::mprotect(g_near_code_slab.base, g_near_code_slab.capacity, PROT_READ | PROT_EXEC);
        std::fprintf(stderr, "[ironcrown-feral] hook %s: bad RIP fixup offsets (%u/%u, stolen=%zu)\n",
                     tag, f.disp_offset, f.insn_end_offset, stolen_len);
        return nullptr;
      }
      int32_t old_disp = 0;
      std::memcpy(&old_disp, buf + f.disp_offset, sizeof(old_disp));
      const int64_t target_abs =
          static_cast<int64_t>(reinterpret_cast<uintptr_t>(target_addr) + f.insn_end_offset) +
          static_cast<int64_t>(old_disp);
      const int64_t new_disp64 =
          target_abs - static_cast<int64_t>(reinterpret_cast<uintptr_t>(dst) + f.insn_end_offset);
      const int32_t new_disp = static_cast<int32_t>(new_disp64);
      if (static_cast<int64_t>(new_disp) != new_disp64) {
        ::mprotect(g_near_code_slab.base, g_near_code_slab.capacity, PROT_READ | PROT_EXEC);
        std::fprintf(stderr, "[ironcrown-feral] hook %s: RIP fixup overflow\n", tag);
        return nullptr;
      }
      std::memcpy(buf + f.disp_offset, &new_disp, sizeof(new_disp));
    }
    std::memcpy(dst, buf, total_len);
    g_near_code_slab.used += (total_len + 15u) & ~size_t(15u);
    if (::mprotect(g_near_code_slab.base, g_near_code_slab.capacity, PROT_READ | PROT_EXEC) != 0) {
      std::fprintf(stderr, "[ironcrown-feral] hook %s: mprotect RX on near slab failed\n", tag);
      return nullptr;
    }
    ::sys_icache_invalidate(dst, total_len);
    return dst;
  }

  if (!EnsureSlabCapacity(total_len)) return nullptr;

  if (::mprotect(g_slab.base, g_slab.capacity, PROT_READ | PROT_WRITE) != 0) {
    std::fprintf(stderr, "[ironcrown-feral] hook_engine: mprotect RW on slab failed\n");
    return nullptr;
  }

  uint8_t* dst = g_slab.base + g_slab.used;
  std::memcpy(dst, buf, total_len);
  g_slab.used += (total_len + 15u) & ~size_t(15u);

  if (::mprotect(g_slab.base, g_slab.capacity, PROT_READ | PROT_EXEC) != 0) {
    std::fprintf(stderr, "[ironcrown-feral] hook_engine: mprotect RX on slab failed\n");
    return nullptr;
  }
  ::sys_icache_invalidate(dst, total_len);
  return dst;
}

bool QueryRegionProtection(uintptr_t addr, vm_prot_t* out_prot) {
  mach_vm_address_t region_addr = static_cast<mach_vm_address_t>(addr);
  mach_vm_size_t region_size = 0;
  vm_region_basic_info_data_64_t info{};
  mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
  mach_port_t obj_name = MACH_PORT_NULL;
  kern_return_t kr = mach_vm_region(
      mach_task_self(), &region_addr, &region_size, VM_REGION_BASIC_INFO_64,
      reinterpret_cast<vm_region_info_t>(&info), &count, &obj_name);
  if (obj_name != MACH_PORT_NULL) {
    mach_port_deallocate(mach_task_self(), obj_name);
  }
  if (kr != KERN_SUCCESS) return false;
  *out_prot = info.protection;
  return true;
}

bool InstallRawDetourLocked(void* target_addr, size_t stolen_len,
                            const RipRelFixup* fixups, size_t fixup_count,
                            void* detour_fn, void** trampoline_out, const char* label) {
  const char* tag = label ? label : "raw_detour";
  if (!target_addr || !detour_fn || stolen_len < 14) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: invalid args (len=%zu)\n", tag, stolen_len);
    return false;
  }

  void* tramp = nullptr;
  if (trampoline_out != nullptr) {
    tramp = BuildTrampolineLocked(target_addr, stolen_len, fixups, fixup_count, tag);
    if (!tramp) {
      std::fprintf(stderr, "[ironcrown-feral] hook %s: failed to allocate trampoline\n", tag);
      return false;
    }
    *trampoline_out = tramp;
  }

  uint8_t patch[64];
  if (stolen_len > sizeof(patch)) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: stolen_len %zu too large\n", tag, stolen_len);
    return false;
  }
  WriteAbsJump14(patch, reinterpret_cast<uintptr_t>(detour_fn));
  for (size_t i = 14; i < stolen_len; ++i) {
    patch[i] = 0x90;
  }

  if (!WriteMemory(reinterpret_cast<uintptr_t>(target_addr), patch, stolen_len, true)) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: WriteMemory failed at %p\n", tag, target_addr);
    return false;
  }
  return true;
}

}  // namespace

ScopedPatchVerifyOnly::ScopedPatchVerifyOnly() : prev_(g_patch_verify_only) {
  g_patch_verify_only = true;
}

ScopedPatchVerifyOnly::~ScopedPatchVerifyOnly() {
  g_patch_verify_only = prev_;
}

namespace {

bool g_known_binary = false;

// Reads bytes that Ironcrown detours later, so it is only valid before any hook is installed.
bool TextMatchesKnownBinary() {
  if (g_text_start == 0 || g_text_end <= g_text_start) return false;

  constexpr uint64_t kNightFightVa = 0x1008af450ULL;
  constexpr uint64_t kSetBattleSpeedVa = 0x100508250ULL;
  const uintptr_t nf_addr = GameAddr(kNightFightVa);
  const uintptr_t sp_addr = GameAddr(kSetBattleSpeedVa);
  if (nf_addr < g_text_start || nf_addr + 16 > g_text_end) return false;
  if (sp_addr < g_text_start || sp_addr + 16 > g_text_end) return false;

  static constexpr uint8_t kExpectedNightFight[12] = {
      0x55, 0x48, 0x89, 0xe5, 0x48, 0x8b, 0x87, 0xc0, 0x00, 0x00, 0x00, 0x83};
  static constexpr uint8_t kExpectedSetBattleSpeed[12] = {
      0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x89, 0xfb, 0x0f, 0x57, 0xc9};

  return std::memcmp(reinterpret_cast<const void*>(nf_addr), kExpectedNightFight,
                     sizeof(kExpectedNightFight)) == 0 &&
         std::memcmp(reinterpret_cast<const void*>(sp_addr), kExpectedSetBattleSpeed,
                     sizeof(kExpectedSetBattleSpeed)) == 0;
}

}  // namespace

void InitHookEngine(uintptr_t main_slide, uintptr_t text_start, uintptr_t text_end) {
  g_main_slide = main_slide;
  g_text_start = text_start;
  g_text_end = text_end;
  g_known_binary = TextMatchesKnownBinary();
}

uintptr_t MainSlide() { return g_main_slide; }
uintptr_t TextStart() { return g_text_start; }
uintptr_t TextEnd() { return g_text_end; }

void* AllocNearDataSlab(size_t size) {
  if (size == 0) return nullptr;
  std::lock_guard<std::mutex> lock(g_hook_mu);
  void* mem = AllocNearVmLocked(size);
  if (mem) {
    std::memset(mem, 0, size);
  }
  return mem;
}

void* EmitNearCode(const void* code, size_t len) {
  std::lock_guard<std::mutex> lock(g_hook_mu);
  return EmitNearCodeLocked(code, len);
}

bool IsKnownFeralBinary() { return g_known_binary; }

bool WriteMemory(uintptr_t addr, const void* data, size_t len, bool make_exec) {
  if (addr == 0 || data == nullptr || len == 0) return false;

  const size_t ps = PageSize();
  const uintptr_t page_start = addr & ~(ps - 1);
  const uintptr_t page_end = (addr + len + ps - 1) & ~(ps - 1);
  const mach_vm_size_t page_span = static_cast<mach_vm_size_t>(page_end - page_start);

  vm_prot_t orig_prot = make_exec ? (VM_PROT_READ | VM_PROT_EXECUTE) : VM_PROT_READ;
  const bool have_orig = QueryRegionProtection(page_start, &orig_prot);

  kern_return_t kr = mach_vm_protect(
      mach_task_self(), static_cast<mach_vm_address_t>(page_start), page_span, FALSE,
      VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY);
  if (kr != KERN_SUCCESS) {
    // Retry without VM_PROT_COPY for anonymous/private mappings that already allow COW/write.
    kr = mach_vm_protect(mach_task_self(), static_cast<mach_vm_address_t>(page_start),
                         page_span, FALSE, VM_PROT_READ | VM_PROT_WRITE);
  }
  if (kr != KERN_SUCCESS) {
    std::fprintf(stderr, "[ironcrown-feral] WriteMemory: mach_vm_protect(RW) kr=%d at 0x%lx\n",
                 static_cast<int>(kr), static_cast<unsigned long>(addr));
    return false;
  }

  std::memcpy(reinterpret_cast<void*>(addr), data, len);

  const vm_prot_t restore_prot =
      have_orig ? (orig_prot | (make_exec ? (VM_PROT_READ | VM_PROT_EXECUTE) : VM_PROT_READ))
                : (make_exec ? (VM_PROT_READ | VM_PROT_EXECUTE) : VM_PROT_READ);
  kern_return_t kr2 = mach_vm_protect(
      mach_task_self(), static_cast<mach_vm_address_t>(page_start), page_span, FALSE, restore_prot);
  if (kr2 != KERN_SUCCESS) {
    std::fprintf(stderr, "[ironcrown-feral] WriteMemory: restore protect kr=%d at 0x%lx\n",
                 static_cast<int>(kr2), static_cast<unsigned long>(addr));
  }

  if (make_exec) {
    ::sys_icache_invalidate(reinterpret_cast<void*>(addr), len);
  }
  return true;
}

bool PatchBytes(uint64_t static_va, const uint8_t* expected, const uint8_t* replacement,
                size_t len, const char* label) {
  const char* tag = label ? label : "patch_bytes";
  const uintptr_t addr = GameAddr(static_va);
  if (addr == 0 || replacement == nullptr || len == 0) return false;
  if (expected && std::memcmp(reinterpret_cast<const void*>(addr), expected, len) != 0) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: byte mismatch at VA 0x%llx\n",
                 tag, static_cast<unsigned long long>(static_va));
    return false;
  }
  if (g_patch_verify_only) return true;
  std::lock_guard<std::mutex> lock(g_hook_mu);
  return WriteMemory(addr, replacement, len, true);
}

bool PatchRipDisp32(uint64_t insn_va, size_t disp_offset, size_t insn_len,
                    const uint8_t* expected_prefix, size_t prefix_len,
                    uint64_t expected_target_va, uint64_t new_target_va,
                    const char* label) {
  return PatchRipDisp32ToAddr(insn_va, disp_offset, insn_len, expected_prefix, prefix_len,
                              expected_target_va, GameAddr(new_target_va), label);
}

bool PatchRipDisp32ToAddr(uint64_t insn_va, size_t disp_offset, size_t insn_len,
                          const uint8_t* expected_prefix, size_t prefix_len,
                          uint64_t expected_target_va, uintptr_t new_target_addr,
                          const char* label) {
  const char* tag = label ? label : "patch_rip_disp32";
  const uintptr_t insn_addr = GameAddr(insn_va);
  if (expected_prefix && prefix_len > 0 &&
      std::memcmp(reinterpret_cast<const void*>(insn_addr), expected_prefix, prefix_len) != 0) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: prefix mismatch at VA 0x%llx\n",
                 tag, static_cast<unsigned long long>(insn_va));
    return false;
  }

  int32_t cur_disp = 0;
  std::memcpy(&cur_disp, reinterpret_cast<const void*>(insn_addr + disp_offset), sizeof(cur_disp));
  const uint64_t decoded_target =
      static_cast<uint64_t>(static_cast<int64_t>(insn_va + insn_len) + static_cast<int64_t>(cur_disp));
  if (decoded_target != expected_target_va) {
    std::fprintf(stderr,
                 "[ironcrown-feral] hook %s: disp32 target mismatch at 0x%llx (got 0x%llx, expected 0x%llx)\n",
                 tag, static_cast<unsigned long long>(insn_va),
                 static_cast<unsigned long long>(decoded_target),
                 static_cast<unsigned long long>(expected_target_va));
    return false;
  }

  const int64_t new_disp64 =
      static_cast<int64_t>(new_target_addr) - static_cast<int64_t>(insn_addr + insn_len);
  const int32_t new_disp = static_cast<int32_t>(new_disp64);
  if (static_cast<int64_t>(new_disp) != new_disp64) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: disp32 overflow at 0x%llx\n",
                 tag, static_cast<unsigned long long>(insn_va));
    return false;
  }

  if (g_patch_verify_only) return true;
  std::lock_guard<std::mutex> lock(g_hook_mu);
  return WriteMemory(insn_addr + disp_offset, &new_disp, sizeof(new_disp), true);
}

bool PatchRawVtableSlot(void** slot_addr, const void* expected_target,
                        void* detour_fn, void** orig_out, const char* label) {
  const char* tag = label ? label : "vtable_slot";
  if (!slot_addr || !detour_fn) return false;
  void* cur = *slot_addr;
  if (expected_target != nullptr && cur != expected_target) {
    std::fprintf(stderr,
                 "[ironcrown-feral] hook %s: vtable slot mismatch (%p vs expected %p)\n",
                 tag, cur, expected_target);
    return false;
  }
  if (g_patch_verify_only) return true;
  if (orig_out) *orig_out = cur;
  std::lock_guard<std::mutex> lock(g_hook_mu);
  return WriteMemory(reinterpret_cast<uintptr_t>(slot_addr), &detour_fn, sizeof(detour_fn), false);
}

bool PatchVtableSlot(uint64_t vtable_slot_va, uint64_t expected_target_va,
                     void* detour_fn, void** orig_out, const char* label) {
  auto** slot_addr = GamePtr<void*>(vtable_slot_va);
  const void* expected =
      expected_target_va != 0 ? reinterpret_cast<const void*>(GameAddr(expected_target_va)) : nullptr;
  return PatchRawVtableSlot(slot_addr, expected, detour_fn, orig_out, label);
}

bool InstallDetour(uint64_t static_va, size_t stolen_len,
                   const uint8_t* expected_prefix, size_t prefix_len,
                   void* detour_fn, void** trampoline_out, const char* label) {
  return InstallDetourRelocated(static_va, stolen_len, expected_prefix, prefix_len,
                                nullptr, 0, detour_fn, trampoline_out, label);
}

bool InstallDetourRelocated(uint64_t static_va, size_t stolen_len,
                            const uint8_t* expected_prefix, size_t prefix_len,
                            const RipRelFixup* fixups, size_t fixup_count,
                            void* detour_fn, void** trampoline_out,
                            const char* label) {
  const char* tag = label ? label : "detour";
  const uintptr_t addr = GameAddr(static_va);
  if (!addr || !detour_fn || stolen_len < 14 || stolen_len > 64) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: invalid args (len=%zu)\n", tag, stolen_len);
    return false;
  }
  if (expected_prefix && prefix_len > 0 &&
      std::memcmp(reinterpret_cast<const void*>(addr), expected_prefix, prefix_len) != 0) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: prologue mismatch at VA 0x%llx\n",
                 tag, static_cast<unsigned long long>(static_va));
    return false;
  }
  if (fixups != nullptr && fixup_count > 0) {
    for (size_t i = 0; i < fixup_count; ++i) {
      const auto& f = fixups[i];
      if (f.disp_offset + 4u > stolen_len || f.insn_end_offset > stolen_len) {
        std::fprintf(stderr, "[ironcrown-feral] hook %s: bad RIP fixup offsets (%u/%u, stolen=%zu)\n",
                     tag, f.disp_offset, f.insn_end_offset, stolen_len);
        return false;
      }
    }
  }
  if (g_patch_verify_only) return true;
  std::lock_guard<std::mutex> lock(g_hook_mu);
  return InstallRawDetourLocked(reinterpret_cast<void*>(addr), stolen_len, fixups, fixup_count,
                                detour_fn, trampoline_out, tag);
}

bool InstallRawDetour(void* target_addr, size_t stolen_len, void* detour_fn,
                      void** trampoline_out, const char* label) {
  if (!target_addr || !detour_fn || stolen_len < 14 || stolen_len > 64) return false;
  if (g_patch_verify_only) return true;
  std::lock_guard<std::mutex> lock(g_hook_mu);
  return InstallRawDetourLocked(target_addr, stolen_len, nullptr, 0, detour_fn,
                                trampoline_out, label);
}

bool InstallCallPatch(uint64_t static_va, size_t insn_len, const uint8_t* expected,
                      const void* stub_code, size_t stub_len, const char* label) {
  const char* tag = label ? label : "call_patch";
  if (insn_len < 5 || insn_len > 64 || !stub_code || stub_len == 0) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: invalid InstallCallPatch args\n", tag);
    return false;
  }
  const uintptr_t addr = GameAddr(static_va);
  if (expected && std::memcmp(reinterpret_cast<const void*>(addr), expected, insn_len) != 0) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: byte mismatch at VA 0x%llx\n",
                 tag, static_cast<unsigned long long>(static_va));
    return false;
  }
  if (g_patch_verify_only) return true;
  std::lock_guard<std::mutex> lock(g_hook_mu);
  void* stub_mem = EmitNearCodeLocked(stub_code, stub_len);
  if (!stub_mem) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: near code slab allocation failed\n", tag);
    return false;
  }
  const int64_t rel64 =
      static_cast<int64_t>(reinterpret_cast<uintptr_t>(stub_mem)) -
      static_cast<int64_t>(addr + 5);
  const int32_t rel32 = static_cast<int32_t>(rel64);
  if (static_cast<int64_t>(rel32) != rel64) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: call rel32 overflow at VA 0x%llx\n",
                 tag, static_cast<unsigned long long>(static_va));
    return false;
  }
  uint8_t patch[64]{};
  patch[0] = 0xE8;
  std::memcpy(patch + 1, &rel32, sizeof(rel32));
  for (size_t i = 5; i < insn_len; ++i) {
    patch[i] = 0x90;
  }
  return WriteMemory(addr, patch, insn_len, true);
}

bool InstallMidFunctionJump(uint64_t static_va, size_t stolen_len,
                            const uint8_t* expected, void* target_fn,
                            const char* label) {
  const char* tag = label ? label : "mid_jump";
  if (!target_fn || stolen_len < 14 || stolen_len > 128) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: invalid mid-jump length %zu\n", tag, stolen_len);
    return false;
  }
  const uintptr_t addr = GameAddr(static_va);
  if (expected && std::memcmp(reinterpret_cast<const void*>(addr), expected, stolen_len) != 0) {
    std::fprintf(stderr, "[ironcrown-feral] hook %s: byte mismatch at VA 0x%llx\n",
                 tag, static_cast<unsigned long long>(static_va));
    return false;
  }
  if (g_patch_verify_only) return true;
  uint8_t patch[128]{};
  WriteAbsJump14(patch, reinterpret_cast<uintptr_t>(target_fn));
  for (size_t i = 14; i < stolen_len; ++i) {
    patch[i] = 0x90;
  }
  std::lock_guard<std::mutex> lock(g_hook_mu);
  return WriteMemory(addr, patch, stolen_len, true);
}

}  // namespace mfmtw::feral
