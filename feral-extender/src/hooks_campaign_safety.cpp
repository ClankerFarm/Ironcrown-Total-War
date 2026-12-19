#include "hooks_modules.h"

#include <cstring>

#include "campaign_header.h"
#include "feral_addresses.h"

namespace mfmtw::feral {
namespace {

// Unconditional crash guard for AI-vs-AI battle trigger checks during end-turn:
// condition evaluators (0x1000a0950 et al., Tsardoms-3.0) pass alliance_idx = -1
// to BATTLE::get_alliance(0x10013a230), producing an unmapped +37TB pointer and
// crashing inside BATTLE::get_opposing_alliance(0x10004da40). Returning a safe
// zeroed dummy alliance with ptr_70=nullptr, ptr_88=&dummy_sub, flags_2080=0
// satisfies all 28 callers (both nullptr-ptr_70 checks and unchecked 0x2080 reads).
alignas(64) uint8_t g_dummy_alliance_sub[0x400]{};
alignas(64) uint8_t g_dummy_battle_alliance[0x2200]{};
bool g_battle_safety_installed = false;

constexpr uint64_t kFnBattleGetAlliance = 0x10013a230ULL;
constexpr uint64_t kFnBattleGetOpposingAlliance = 0x10004da40ULL;

using BattleGetAllianceFn = void* (*)(void* battle, int32_t alliance_idx);
using BattleGetOpposingAllianceFn = void* (*)(void* alliance);

BattleGetAllianceFn g_orig_battle_get_alliance = nullptr;
BattleGetOpposingAllianceFn g_orig_battle_get_opposing_alliance = nullptr;

void InitDummyBattleAlliance() {
  std::memset(g_dummy_alliance_sub, 0, sizeof(g_dummy_alliance_sub));
  std::memset(g_dummy_battle_alliance, 0, sizeof(g_dummy_battle_alliance));
  *reinterpret_cast<int32_t*>(g_dummy_battle_alliance + 0x68) = -1;
  *reinterpret_cast<void**>(g_dummy_battle_alliance + 0x70) = nullptr;
  *reinterpret_cast<void**>(g_dummy_battle_alliance + 0x88) = g_dummy_alliance_sub;
  *reinterpret_cast<int32_t*>(g_dummy_battle_alliance + 0x2080) = 0;
  *reinterpret_cast<int32_t*>(g_dummy_battle_alliance + 0x21b8) = 0;
}

void* HookedBattleGetAlliance(void* battle, int32_t alliance_idx) {
  if (!battle || alliance_idx < 0 || alliance_idx >= 8 || !g_orig_battle_get_alliance) {
    return g_dummy_battle_alliance;
  }
  return g_orig_battle_get_alliance(battle, alliance_idx);
}

void* HookedBattleGetOpposingAlliance(void* alliance) {
  if (!alliance || alliance == g_dummy_battle_alliance || !g_orig_battle_get_opposing_alliance) {
    return g_dummy_battle_alliance;
  }
  // Only the active battle's populated alliance slots are valid here.
  // During an AI turn, a stale in-range index can also outlive its battle.
  const auto battle = *GamePtr<uintptr_t>(0x103a11198ULL);
  if (!battle) return g_dummy_battle_alliance;
  const auto count = *reinterpret_cast<const uint32_t*>(battle + 0x1101c);
  const auto offset = reinterpret_cast<uintptr_t>(alliance) - (battle + 0xa0u);
  if (count > 8u || offset % 0x21e0u != 0 || offset / 0x21e0u >= count) {
    return g_dummy_battle_alliance;
  }
  void* res = g_orig_battle_get_opposing_alliance(alliance);
  return res ? res : static_cast<void*>(g_dummy_battle_alliance);
}

// A skip event can arrive after both startup pushes were suppressed. The
// two input handlers otherwise index movies[cursor - 1] even at cursor zero.
using MovieInputFn = void (*)(const uint8_t*, const void*);
MovieInputFn g_movie_mouse = nullptr;
MovieInputFn g_movie_key = nullptr;

void DispatchMovieInput(MovieInputFn original, const uint8_t* mgr, const void* event) {
  if (!mgr || !event || !original) return;
  const auto cursor = *reinterpret_cast<const uint32_t*>(mgr + 0x88);
  const auto count = *reinterpret_cast<const uint32_t*>(mgr + 0x84);
  if (!cursor || cursor > count || !*reinterpret_cast<void* const*>(mgr + 0x78)) return;
  original(mgr, event);
}

void HookedMovieMouse(const uint8_t* mgr, const void* event) {
  DispatchMovieInput(g_movie_mouse, mgr, event);
}

void HookedMovieKey(const uint8_t* mgr, const void* event) {
  DispatchMovieInput(g_movie_key, mgr, event);
}

constexpr uint64_t kFnAudioManagerDtor = 0x1007afca0ULL;
constexpr uint64_t kFnReleaseRefObj = 0x100015360ULL;
using AudioManagerDtorFn = void (*)(void*);
AudioManagerDtorFn g_orig_audio_mgr_dtor = nullptr;

void HookedAudioManagerDtor(void* self) {
  if (self) {
    // Feral's ~AudioManager frees the RB-tree at +0x70 without clearing +0x78,
    // then releases the Miles audio driver at +0x18 whose teardown queries +0x70
    // -> SEGV during GameMain exception unwind. Release +0x18 first while +0x70
    // is still valid, then clear +0x18 so the original dtor skips it.
    void** driver_slot = reinterpret_cast<void**>(static_cast<uint8_t*>(self) + 0x18u);
    if (void* driver = *driver_slot) {
      *driver_slot = nullptr;
      GameFn<void (*)(void*)>(kFnReleaseRefObj)(driver);
    }
  }
  if (g_orig_audio_mgr_dtor) {
    g_orig_audio_mgr_dtor(self);
  }
}

extern "C" {
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_relative_end_a = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_relative_cont_a = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_fn_find_char = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_relative_end_b = 0;
__attribute__((visibility("hidden"), used)) uint64_t g_mfmtw_ret_relative_cont_b = 0;

__attribute__((visibility("hidden"), used)) uint8_t MfmtwIsEndToken(const char* s) {
  return (s != nullptr && (s[0] == 'e' || s[0] == 'E') &&
          (s[1] == 'n' || s[1] == 'N') && (s[2] == 'd' || s[2] == 'D') &&
          s[3] == '\0')
             ? 1u
             : 0u;
}
}  // extern "C"

__attribute__((naked)) void StubRelativeEndA() {
  __asm__ volatile(
      "movq -0xa0(%rbp), %rdi\n"
      "callq _MfmtwIsEndToken\n"
      "testb %al, %al\n"
      "jz 1f\n"
      "xorl %r15d, %r15d\n"
      "jmpq *_g_mfmtw_ret_relative_end_a(%rip)\n"
      "1:\n"
      "movq -0x68(%rbp), %rdi\n"
      "leaq -0xa0(%rbp), %rsi\n"
      "callq *_g_mfmtw_fn_find_char(%rip)\n"
      "jmpq *_g_mfmtw_ret_relative_cont_a(%rip)\n");
}

__attribute__((naked)) void StubRelativeEndB() {
  __asm__ volatile(
      "movq %rbx, %rdi\n"
      "callq _MfmtwIsEndToken\n"
      "testb %al, %al\n"
      "jz 1f\n"
      "xorl %r15d, %r15d\n"
      "jmpq *_g_mfmtw_ret_relative_end_b(%rip)\n"
      "1:\n"
      "movq $0, -0x80(%rbp)\n"
      "movl $0, -0x78(%rbp)\n"
      "jmpq *_g_mfmtw_ret_relative_cont_b(%rip)\n");
}

}  // namespace

HookStats InstallMovieInputHooks() {
  HookStats stats{};
  static constexpr RipRelFixup kMovieFlag{10, 14};
  static constexpr uint8_t kMousePrefix[14] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x8d, 0x05, 0x56, 0x43, 0xbf, 0x01};
  static constexpr uint8_t kKeyPrefix[14] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x8d, 0x05, 0x26, 0x42, 0xbf, 0x01};
  if (InstallDetourRelocated(0x1003b91c0ULL, 14, kMousePrefix, sizeof(kMousePrefix),
                             &kMovieFlag, 1, reinterpret_cast<void*>(&HookedMovieMouse),
                             reinterpret_cast<void**>(&g_movie_mouse), "MovieQueue_Mouse")) {
    ++stats.installed;
  }
  if (InstallDetourRelocated(0x1003b92f0ULL, 14, kKeyPrefix, sizeof(kKeyPrefix),
                             &kMovieFlag, 1, reinterpret_cast<void*>(&HookedMovieKey),
                             reinterpret_cast<void**>(&g_movie_key), "MovieQueue_Key")) {
    ++stats.installed;
  }

  stats.failed = 2 - stats.installed;
  return stats;
}

HookStats InstallBattleAllianceSafetyHooks() {
  HookStats stats{};
  if (g_battle_safety_installed) return stats;
  InitDummyBattleAlliance();

  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  static constexpr uint8_t kPreBattleGetAlliance[16] = {
      0x55, 0x48, 0x89, 0xe5, 0x89, 0xf0, 0x48, 0x69,
      0xc0, 0xe0, 0x21, 0x00, 0x00, 0x48, 0x01, 0xf8};
  record(InstallDetour(kFnBattleGetAlliance, 16, kPreBattleGetAlliance,
                       sizeof(kPreBattleGetAlliance),
                       reinterpret_cast<void*>(&HookedBattleGetAlliance),
                       reinterpret_cast<void**>(&g_orig_battle_get_alliance),
                       "BATTLE::get_alliance"));

  static constexpr uint8_t kPreBattleGetOpposing[14] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41,
      0x56, 0x41, 0x54, 0x53, 0x49, 0x89, 0xfe};
  record(InstallDetour(kFnBattleGetOpposingAlliance, 14, kPreBattleGetOpposing,
                       sizeof(kPreBattleGetOpposing),
                       reinterpret_cast<void*>(&HookedBattleGetOpposingAlliance),
                       reinterpret_cast<void**>(&g_orig_battle_get_opposing_alliance),
                       "BATTLE::get_opposing_alliance"));

  static constexpr uint8_t kPreAudioManagerDtor[14] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53,
      0x48, 0x89, 0xfb, 0x48, 0x83, 0xc7, 0x70};
  record(InstallDetour(kFnAudioManagerDtor, 14, kPreAudioManagerDtor,
                       sizeof(kPreAudioManagerDtor),
                       reinterpret_cast<void*>(&HookedAudioManagerDtor),
                       reinterpret_cast<void**>(&g_orig_audio_mgr_dtor),
                       "AudioManager::~AudioManager"));

  // Allow descr_strat.txt relative lines whose children are listed out of descending age order
  // (e.g. TESTWUP Stormcloak & 4Crisis Nelkir/Dagny) to continue loading instead of aborting.
  {
    static constexpr uint8_t kOldAge1[6] = {0x0f, 0x82, 0x60, 0xfe, 0xff, 0xff};
    static constexpr uint8_t kNewAge1[6] = {0xe9, 0x61, 0xfe, 0xff, 0xff, 0x90};
    record(PatchBytes(0x100bec8baULL, kOldAge1, kNewAge1, sizeof(kOldAge1),
                      "DescrStratRelativeAgeOrder1"));

    static constexpr uint8_t kOldAge2[6] = {0x0f, 0x82, 0x23, 0x01, 0x00, 0x00};
    static constexpr uint8_t kNewAge2[6] = {0xe9, 0x24, 0x01, 0x00, 0x00, 0x90};
    record(PatchBytes(0x100196e5fULL, kOldAge2, kNewAge2, sizeof(kOldAge2),
                      "DescrStratRelativeAgeOrder2"));

    // Allow 1-character `relative <name>, end` lines (no spouse, e.g. Stormcloak L7997 / 4Crisis L8756)
    // to finish cleanly instead of failing with "Couldn't find spouse end".
    g_mfmtw_ret_relative_end_a = static_cast<uint64_t>(GameAddr(0x100bec988ULL));
    g_mfmtw_ret_relative_cont_a = static_cast<uint64_t>(GameAddr(0x100bec660ULL));
    g_mfmtw_fn_find_char = static_cast<uint64_t>(GameAddr(0x1001fc760ULL));
    g_mfmtw_ret_relative_end_b = static_cast<uint64_t>(GameAddr(0x100196fa0ULL));
    g_mfmtw_ret_relative_cont_b = static_cast<uint64_t>(GameAddr(0x100196a16ULL));

    static constexpr uint8_t kOldRelEndA[16] = {
        0x48, 0x8b, 0x7d, 0x98, 0x48, 0x8d, 0xb5, 0x60,
        0xff, 0xff, 0xff, 0xe8, 0x00, 0x01, 0x61, 0xff};
    record(InstallMidFunctionJump(0x100bec650ULL, sizeof(kOldRelEndA), kOldRelEndA,
                                  reinterpret_cast<void*>(&StubRelativeEndA),
                                  "DescrStratRelativeSingleEnd1"));

    static constexpr uint8_t kOldRelEndB[15] = {
        0x48, 0xc7, 0x45, 0x80, 0x00, 0x00, 0x00, 0x00,
        0xc7, 0x45, 0x88, 0x00, 0x00, 0x00, 0x00};
    record(InstallMidFunctionJump(0x100196a07ULL, sizeof(kOldRelEndB), kOldRelEndB,
                                  reinterpret_cast<void*>(&StubRelativeEndB),
                                  "DescrStratRelativeSingleEnd2"));

    // Bypass parent-child age-gap fatal aborts (e.g. Drake L3191/L6391, Stormcloak Falcar/Ancano).
    static constexpr uint8_t kOldParentAge1[6] = {0x0f, 0x82, 0xcd, 0x03, 0x00, 0x00};
    static constexpr uint8_t kNewParentAge1[6] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    record(PatchBytes(0x100bec86cULL, kOldParentAge1, kNewParentAge1, sizeof(kOldParentAge1),
                      "DescrStratRelativeParentAge1"));

    static constexpr uint8_t kOldParentAge2[6] = {0x0f, 0x8f, 0xff, 0x00, 0x00, 0x00};
    static constexpr uint8_t kNewParentAge2[6] = {0xe9, 0x00, 0x01, 0x00, 0x00, 0x90};
    record(PatchBytes(0x100196d1dULL, kOldParentAge2, kNewParentAge2, sizeof(kOldParentAge2),
                      "DescrStratRelativeParentAge2"));
  }

  g_battle_safety_installed = true;
  return stats;
}

HookStats InstallCampaignHeaderChecks() {
  HookStats stats{};
  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  // ReadFaction shifts a 64-bit one into r14, then discards its high half
  // in two testl instructions. Retain the native low-word checks (including
  // unlock logic) and test high IDs against the actual header. The stubs
  // replay the campaign pointer load and return flags to the original JEs.
  {
    static constexpr uint8_t kListedCheck[11] = {
        0x48, 0x8b, 0x45, 0xc8, 0x44, 0x85, 0xb0, 0x3c, 0x04, 0x00, 0x00};
    static constexpr uint8_t kListedStub[] = {
        0x48, 0x8b, 0x45, 0xc8,                    // mov -0x38(%rbp), %rax
        0x45, 0x85, 0xf6, 0x74, 0x08,              // test %r14d,%r14d; jz high
        0x44, 0x85, 0xb0, 0x3c, 0x04, 0x00, 0x00, 0xc3,
        0x4c, 0x85, 0xb0, 0x00, 0x50, 0x23, 0x00, 0xc3};
    static constexpr uint8_t kPlayableCheck[8] = {
        0x48, 0x8b, 0x45, 0xc8, 0x44, 0x85, 0x70, 0x4c};
    static constexpr uint8_t kPlayableStub[] = {
        0x48, 0x8b, 0x45, 0xc8,
        0x45, 0x85, 0xf6, 0x74, 0x05,
        0x44, 0x85, 0x70, 0x4c, 0xc3,
        0x4c, 0x85, 0xb0, 0x08, 0x50, 0x23, 0x00, 0xc3};
    record(InstallCallPatch(0x100bf0b1cULL, sizeof(kListedCheck), kListedCheck,
                            kListedStub, sizeof(kListedStub), "CampaignHeader_Listed"));
    record(InstallCallPatch(0x100bf0cd8ULL, sizeof(kPlayableCheck), kPlayableCheck,
                            kPlayableStub, sizeof(kPlayableStub), "CampaignHeader_Playable"));

    // Preplaced forts (0x100be68e7) and watchtowers (0x100be6a64) test 1ULL<<fid against listed.
    static constexpr uint8_t kFortTowerListedCheck[13] = {
        0x48, 0x8b, 0x8d, 0x58, 0xff, 0xff, 0xff, 0x85, 0x81, 0x3c, 0x04, 0x00, 0x00};
    static constexpr uint8_t kFortTowerListedStub[] = {
        0x48, 0x8b, 0x8d, 0x58, 0xff, 0xff, 0xff,  // mov -0xa8(%rbp), %rcx
        0x85, 0xc0, 0x74, 0x07,                    // testl %eax,%eax; jz high
        0x85, 0x81, 0x3c, 0x04, 0x00, 0x00, 0xc3,  // testl %eax, 0x43c(%rcx); ret
        0x48, 0x85, 0x81, 0x00, 0x50, 0x23, 0x00, 0xc3};  // testq %rax, 0x235000(%rcx); ret
    record(InstallCallPatch(0x100be68e7ULL, sizeof(kFortTowerListedCheck), kFortTowerListedCheck,
                            kFortTowerListedStub, sizeof(kFortTowerListedStub),
                            "CampaignHeader_FortListed"));
    record(InstallCallPatch(0x100be6a64ULL, sizeof(kFortTowerListedCheck), kFortTowerListedCheck,
                            kFortTowerListedStub, sizeof(kFortTowerListedStub),
                            "CampaignHeader_TowerListed"));
  }

  return stats;
}

namespace {

using AvfMovieGetFrameCountFn = int32_t (*)(void* self);
AvfMovieGetFrameCountFn g_orig_avf_movie_get_frame_count = nullptr;

int32_t HookedAvfMovieGetFrameCount(void* self) {
  const int32_t count = g_orig_avf_movie_get_frame_count
                            ? g_orig_avf_movie_get_frame_count(self)
                            : 1;
  return (count < 1) ? 1 : count;
}

}  // namespace

HookStats InstallSuspendUnfreezeHooks() {
  HookStats stats{};
  static constexpr uint8_t kPauseIfSuspendedExpected[4] = {0x55, 0x48, 0x89, 0xE5};
  static constexpr uint8_t kPauseIfSuspendedPatch[4] = {0xC3, 0x90, 0x90, 0x90};
  if (PatchBytes(addr::kFnPauseIfSuspended,
                 kPauseIfSuspendedExpected,
                 kPauseIfSuspendedPatch,
                 sizeof(kPauseIfSuspendedExpected),
                 "PauseIfSuspended")) {
    ++stats.installed;
  } else {
    ++stats.failed;
  }

  static constexpr uint8_t kAvfMovieGetFrameCountExpected[15] = {
      0x55, 0x48, 0x89, 0xE5, 0x53, 0x48, 0x81, 0xEC,
      0x88, 0x00, 0x00, 0x00, 0x48, 0x89, 0xFB};
  if (InstallDetour(addr::kFnAvfMovieGetFrameCount,
                    15,
                    kAvfMovieGetFrameCountExpected,
                    15,
                    reinterpret_cast<void*>(&HookedAvfMovieGetFrameCount),
                    reinterpret_cast<void**>(&g_orig_avf_movie_get_frame_count),
                    "avf_movie_get_frame_count_clamp")) {
    ++stats.installed;
  } else {
    ++stats.failed;
  }
  return stats;
}

}  // namespace mfmtw::feral
