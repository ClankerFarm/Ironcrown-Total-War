#include "hooks_modules.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "feral_addresses.h"
#include "granny_anim_convert.h"
#include "hook_engine.h"

namespace mfmtw::feral {

namespace {

using GrannyReadEntireFileFromMemoryFn = void* (*)(int32_t memory_size, void* memory);
using GrannyFreeFileFn = void (*)(void* file);
using GrannyGetFileInfoFn = void* (*)(void* file);

constexpr uint8_t kGrannyAnimRebaseCallExpected[5] = {0xE8, 0x2C, 0x02, 0xF8, 0xFF};

alignas(16) uint8_t kEmptyGrannyFileInfo[256] = {};

std::atomic<uint64_t> g_converted_ok{0};
std::atomic<uint64_t> g_converted_fail{0};

void StoreEmptyFallback(uint8_t* base) {
  void* null_file = nullptr;
  void* empty_info = static_cast<void*>(kEmptyGrannyFileInfo);
  std::memcpy(base + 0x18, &null_file, sizeof(null_file));
  std::memcpy(base + 0x20, &empty_info, sizeof(empty_info));
}

extern "C" void HookedConvertLegacyGrannyAnim(void* gfx_anim) {
  if (!gfx_anim) {
    return;
  }

  auto* base = static_cast<uint8_t*>(gfx_anim);
  uint8_t* begin = nullptr;
  uint8_t* end = nullptr;
  std::memcpy(&begin, base + 0x00, sizeof(begin));
  std::memcpy(&end, base + 0x08, sizeof(end));

  auto free_file = GameFn<GrannyFreeFileFn>(addr::kGrannyFreeFile);
  auto read_mem =
      GameFn<GrannyReadEntireFileFromMemoryFn>(addr::kGrannyReadEntireFileFromMemory);
  auto get_file_info = GameFn<GrannyGetFileInfoFn>(addr::kGrannyGetFileInfo);

  if (!begin || !end || end <= begin) {
    const uint64_t n = g_converted_fail.fetch_add(1, std::memory_order_relaxed) + 1;
    std::fprintf(stderr,
                 "[ironcrown-feral] granny_anim: empty/invalid blob (begin=%p end=%p fail=%llu)\n",
                 static_cast<void*>(begin),
                 static_cast<void*>(end),
                 static_cast<unsigned long long>(n));
    std::fflush(stderr);
    StoreEmptyFallback(base);
    return;
  }

  const size_t blob_size = static_cast<size_t>(end - begin);
  std::vector<uint8_t> gr2;
  uint32_t relocs = 0;
  if (!WrapLegacyGrannyAnimAsGr2(begin, blob_size, &gr2, &relocs) ||
      gr2.empty() ||
      gr2.size() > static_cast<size_t>(std::numeric_limits<int32_t>::max())) {
    const uint64_t n = g_converted_fail.fetch_add(1, std::memory_order_relaxed) + 1;
    std::fprintf(stderr,
                 "[ironcrown-feral] granny_anim: WrapLegacyGrannyAnimAsGr2 failed (size=%zu fail=%llu)\n",
                 blob_size,
                 static_cast<unsigned long long>(n));
    std::fflush(stderr);
    StoreEmptyFallback(base);
    return;
  }

  void* file = read_mem(static_cast<int32_t>(gr2.size()), gr2.data());
  if (!file) {
    const uint64_t n = g_converted_fail.fetch_add(1, std::memory_order_relaxed) + 1;
    std::fprintf(stderr,
                 "[ironcrown-feral] granny_anim: GrannyReadEntireFileFromMemory failed (blob=%zu gr2=%zu relocs=%u fail=%llu)\n",
                 blob_size,
                 gr2.size(),
                 relocs,
                 static_cast<unsigned long long>(n));
    std::fflush(stderr);
    StoreEmptyFallback(base);
    return;
  }

  void* info = get_file_info(file);
  if (!info) {
    free_file(file);
    const uint64_t n = g_converted_fail.fetch_add(1, std::memory_order_relaxed) + 1;
    std::fprintf(stderr,
                 "[ironcrown-feral] granny_anim: GrannyGetFileInfo returned null (blob=%zu gr2=%zu relocs=%u fail=%llu)\n",
                 blob_size,
                 gr2.size(),
                 relocs,
                 static_cast<unsigned long long>(n));
    std::fflush(stderr);
    StoreEmptyFallback(base);
    return;
  }

  std::memcpy(base + 0x18, &file, sizeof(file));
  std::memcpy(base + 0x20, &info, sizeof(info));

  const uint64_t ok = g_converted_ok.fetch_add(1, std::memory_order_relaxed) + 1;
  if (ok == 1 || (ok % 500) == 0) {
    std::fprintf(stderr,
                 "[ironcrown-feral] granny_anim: converted #%llu (blob=%zu gr2=%zu relocs=%u)\n",
                 static_cast<unsigned long long>(ok),
                 blob_size,
                 gr2.size(),
                 relocs);
    std::fflush(stderr);
  }
}

}  // namespace

HookStats InstallGrannyAnimFixHooks() {
  HookStats stats{};
  uint8_t stub[15];
  stub[0] = 0x48;  // movq %rbx, %rdi
  stub[1] = 0x89;
  stub[2] = 0xDF;
  stub[3] = 0x48;  // movabsq $HookedConvertLegacyGrannyAnim, %rax
  stub[4] = 0xB8;
  const uint64_t fn_addr = reinterpret_cast<uint64_t>(&HookedConvertLegacyGrannyAnim);
  std::memcpy(stub + 5, &fn_addr, sizeof(fn_addr));
  stub[13] = 0xFF;  // jmpq *%rax
  stub[14] = 0xE0;

  if (InstallCallPatch(addr::kGfxAnimRebaseCallSite, 5, kGrannyAnimRebaseCallExpected,
                       stub, sizeof(stub), "gfx_anim_granny_convert")) {
    ++stats.installed;
  } else {
    ++stats.failed;
  }
  return stats;
}

}  // namespace mfmtw::feral
