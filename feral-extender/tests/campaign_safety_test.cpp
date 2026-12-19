// Rosetta regression fixtures. No installed game, saves or UI required.
#include "campaign_header.h"
#include "hooks_modules.h"

#include <sys/mman.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

using namespace mfmtw::feral;

extern "C" uint8_t MfmtwIsEndToken(const char* s);

namespace {

void Put(uint64_t va, std::initializer_list<uint8_t> bytes) {
  std::memcpy(GamePtr<void>(va), bytes.begin(), bytes.size());
}

// Supply the same frame slot and one-hot r14 as ReadFaction. Capture ZF
// immediately after the patched sequence, just as the game's branch does.
__attribute__((naked)) bool TestMask(void*, uint64_t, const void*) {
  __asm__ volatile(
      "pushq %rbp\n"
      "movq %rsp, %rbp\n"
      "pushq %r14\n"
      "subq $0x38, %rsp\n"
      "movq %rdi, -0x38(%rbp)\n"
      "movq %rsi, %r14\n"
      "callq *%rdx\n"
      "setnz %al\n"
      "addq $0x38, %rsp\n"
      "popq %r14\n"
      "popq %rbp\n"
      "retq\n");
}

void CheckMasks(uint64_t playable, uint64_t other, unsigned slave) {
  std::vector<uint8_t> camp(kCampHeaderOff + sizeof(CampaignHeader));
  auto* h = reinterpret_cast<CampaignHeader*>(camp.data() + kCampHeaderOff);
  h->record(kAfterPlayable, ~0ULL, false, slave);
  h->record(kAfterPlayable, playable, false, slave);
  h->record(kAfterUnlockable, 0, false, slave);
  h->record(kAfterNonplayable, other, false, slave);
  *reinterpret_cast<uint32_t*>(camp.data() + 0x4c) = playable;
  *reinterpret_cast<uint32_t*>(camp.data() + 0x43c) = playable | other;
  for (int i = 0; i < 64; ++i) {
    const auto bit = 1ULL << i;
    assert(TestMask(camp.data(), bit, GamePtr<void>(0x100bf0b1c)) ==
           (i == static_cast<int>(slave) || ((playable | other) & bit) != 0));
    assert(TestMask(camp.data(), bit, GamePtr<void>(0x100bf0cd8)) == ((playable & bit) != 0));
  }
  h->record(kAfterPlayable, 0, false, slave);
  h->record(kAfterUnlockable, 1ULL << 35, false, slave);
  assert(h->listed == (1ULL << 35) && !h->playable);
  h->record(kAfterUnlockable, 1ULL << 35, true, slave);
  assert(h->playable == (1ULL << 35));
}

void CheckMovies() {
  alignas(8) uint8_t manager[0xa0]{};
  auto& entries = *reinterpret_cast<void**>(manager + 0x78);
  auto& count = *reinterpret_cast<uint32_t*>(manager + 0x84);
  auto& cursor = *reinterpret_cast<uint32_t*>(manager + 0x88);
  for (auto va : {0x1003b91c0ULL, 0x1003b92f0ULL}) {
    auto input = GameFn<void (*)(const uint8_t*, const void*)>(va);
    int forwarded = 0;
    cursor = count = 0;
    entries = manager;  // non-null storage, empty queue as in Tsardoms
    input(manager, &forwarded);
    count = 2;
    input(manager, &forwarded);
    cursor = 3;
    input(manager, &forwarded);
    entries = nullptr;
    cursor = 1;
    input(manager, &forwarded);
    assert(!forwarded);
    entries = manager;
    input(manager, &forwarded);
    ++cursor;
    input(manager, &forwarded);
    assert(forwarded == 2);
  }
}

void CheckAlliances() {
  std::vector<uint8_t> battle(0x11600);
  auto get = GameFn<void* (*)(void*, int32_t)>(0x10013a230);
  auto opposing = GameFn<void* (*)(void*)>(0x10004da40);
  *GamePtr<void*>(0x103a11198) = battle.data();
  auto& count = *reinterpret_cast<uint32_t*>(battle.data() + 0x1101c);
  count = 2;
  auto* empty = static_cast<uint8_t*>(opposing(get(battle.data(), -1)));
  assert(empty && !*reinterpret_cast<int*>(empty + 0x2080));
  assert(opposing(get(battle.data(), 8)) == empty);
  assert(opposing(get(battle.data(), 2)) == empty);
  auto* second = battle.data() + 0xa0 + 0x21e0;
  assert(get(battle.data(), 1) == second && opposing(second) == second);
  count = 0;
  assert(opposing(second) == empty);
}
}  // namespace

int main() {
  constexpr size_t size = 0x4000000;
  auto* base = static_cast<uint8_t*>(mmap(nullptr, size, PROT_READ | PROT_WRITE,
                                          MAP_ANON | MAP_PRIVATE, -1, 0));
  assert(base != MAP_FAILED);
  auto start = reinterpret_cast<uintptr_t>(base);
  InitHookEngine(start - 0x100000000ULL, start, start + size);
  Put(0x100bf0b1c, {0x48,0x8b,0x45,0xc8,0x44,0x85,0xb0,0x3c,4,0,0,0xc3});
  Put(0x100bf0cd8, {0x48,0x8b,0x45,0xc8,0x44,0x85,0x70,0x4c,0xc3});
  Put(0x100be68e7, {0x48,0x8b,0x8d,0x58,0xff,0xff,0xff,0x85,0x81,0x3c,4,0,0,0xc3});
  Put(0x100be6a64, {0x48,0x8b,0x8d,0x58,0xff,0xff,0xff,0x85,0x81,0x3c,4,0,0,0xc3});
  Put(0x100bec8ba, {0x0f,0x82,0x60,0xfe,0xff,0xff});
  Put(0x100196e5f, {0x0f,0x82,0x23,0x01,0x00,0x00});
  Put(0x100bec650, {0x48,0x8b,0x7d,0x98,0x48,0x8d,0xb5,0x60,0xff,0xff,0xff,0xe8,0x00,0x01,0x61,0xff});
  Put(0x100196a07, {0x48,0xc7,0x45,0x80,0x00,0x00,0x00,0x00,0xc7,0x45,0x88,0x00,0x00,0x00,0x00});
  Put(0x100bec86c, {0x0f,0x82,0xcd,0x03,0x00,0x00});
  Put(0x100196d1d, {0x0f,0x8f,0xff,0x00,0x00,0x00});
  Put(0x1007afca0, {0x55,0x48,0x89,0xe5,0x41,0x56,0x53,0x48,0x89,0xfb,0x48,0x83,0xc7,0x70,
                    0x5b,0x41,0x5e,0x5d,0xc3});
  // Test doubles after the checked prologues count forwarded movie events,
  // calculate the native slot offset and echo valid opponent lookups.
  for (auto va : {0x1003b91c0ULL, 0x1003b92f0ULL}) {
    Put(va, {0x55,0x48,0x89,0xe5,0x41,0x56,0x53,0x48,0x8d,5});
    Put(va + 14, {0xff,6,0x5b,0x41,0x5e,0x5d,0xc3});
  }
  Put(0x1003b91ca, {0x56,0x43,0xbf,1});
  Put(0x1003b92fa, {0x26,0x42,0xbf,1});
  Put(0x10013a230, {0x55,0x48,0x89,0xe5,0x89,0xf0,0x48,0x69,0xc0,0xe0,0x21,0,0,
                    0x48,1,0xf8,0x48,5,0xa0,0,0,0,0x5d,0xc3});
  Put(0x10004da40, {0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x54,0x53,0x49,0x89,0xfe,
                    0x4c,0x89,0xf0,0x5b,0x41,0x5c,0x41,0x5e,0x41,0x5f,0x5d,0xc3});
  assert(mprotect(base, 0xc00000, PROT_READ | PROT_EXEC) == 0);
  assert(InstallMovieInputHooks().installed == 2);
  assert(InstallCampaignHeaderChecks().installed == 4);
  const auto safety_stats = InstallBattleAllianceSafetyHooks();
  assert(safety_stats.installed == 9 && safety_stats.failed == 0);
  assert(MfmtwIsEndToken("end") == 1 && MfmtwIsEndToken("END") == 1 &&
         MfmtwIsEndToken("End") == 1 && MfmtwIsEndToken("blank") == 0 &&
         MfmtwIsEndToken("ending") == 0 && MfmtwIsEndToken(nullptr) == 0);
  CheckMovies();
  CheckAlliances();
  CheckMasks((1ULL << 35) | 1, (1ULL << 36) | 2, 38);
  CheckMasks((1ULL << 63) | (1ULL << 30), 1ULL << 32, 38);
  unsigned long long playable, other;
  unsigned slave;
  while (std::scanf("%llx %llx %u", &playable, &other, &slave) == 3) {
    CheckMasks(playable, other, slave);
    std::printf("PASS campaign %llx / %llx\n", playable, other);
  }
  munmap(base, size);
  std::puts("campaign_safety_test: PASS");
}
