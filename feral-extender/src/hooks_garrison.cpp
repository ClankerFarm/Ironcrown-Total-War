#include "stability.h"
#include "hooks_modules.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <exception>
#include <mach/mach.h>
#include <execinfo.h>
#include <map>
#include <mutex>
#include <pthread.h>
#include <set>
#include <signal.h>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <unordered_map>
#include <utility>
#include <vector>

#include "feral_addresses.h"
#include "garrison.h"
#include "input_cocoa.h"
#include "feralex_config.h"
#include "hook_engine.h"
#include "qol_features.h"

namespace mfmtw::feral {

namespace {

constexpr char kDefenderNickname[] = "Mod for Mac TW Garrison";
constexpr uint32_t kMaxArmyUnits = 20u;

using EventDispatcherFn = void (*)(void* ev);
using RetrainUnitFn = uint8_t (*)(void* sett, void* unit);
using DetachPrimaryArmyFn = void (*)(void* residence);
using BattleRegisterArmyFn = void (*)(void* battle, void* army);
using ArmyMergeFn = uint8_t (*)(void* target, void* source, uint32_t flag);
using ArmyMoveFn = uint8_t (*)(void* army, void* arg1, void* arg2);
using VfsXmlParseFn = int32_t (*)(void* builder, void* nfile);
using LogStreamDtorFn = void (*)(void* stream);
using FatalErrorFn = void (*)(int32_t code);
using DozeMessageBoxAFn = int32_t (*)(void* hwnd, const char* text, const char* caption,
                                      uint32_t type);
using LoadSingleTextureFn = int32_t (*)(void* entry, uint32_t mip_bias, uint8_t flag);
using DozeFopenFn = void* (*)(const char* path, const char* mode);
using DozeFcloseFn = int (*)(void* fp);
using GfxLoadPendingTexturesFn = void (*)(void* gfx_dev);
using D3dxCreateTexFromMemExFn = int32_t (*)(void* device, const void* src_data,
                                             uint32_t src_data_size, uint32_t width,
                                             uint32_t height, uint32_t mip_levels,
                                             uint32_t usage, uint32_t format, uint32_t pool,
                                             uint32_t filter, uint32_t mip_filter,
                                             uint32_t color_key, void* src_info, void* palette,
                                             void** out_texture);
using D3dxCreateCubeTexFromMemFn = int32_t (*)(void* device, const void* src_data,
                                               uint32_t src_data_size, void** out_cube);
using GfxTexGetSurfaceLevelFn = void* (*)(void* out_ref, void* tex_wrapper, uint32_t level);
using GetAvailableTextureMemFn = uint32_t (*)();
using FormatCoreExceptionFn = void (*)(void* ex, char* buf);
using GameMainFn = int32_t (*)(void* a, void* b);
using TeardownCleanupFn = void (*)(void* self);
using UiUnitCardUpdateFn = void (*)(void* card);
using UiUnitCardOnDragStartFn = void (*)(void* card);
using UiUnitCardOnMouseEventFn = uint8_t (*)(void* card, const int32_t* event_type,
                                             void* pos, uint32_t mods);
using TextIdToPathFn = const char* (*)(void* text_id);
using CreateManagedTextureFn = void* (*)(uint32_t w, uint32_t h, uint32_t fmt_idx,
                                         uint8_t mipmaps, uint32_t pool_idx);
using GetTextureFormatFn = uint32_t (*)(void* tex);
using HudUpdateTabsFn = uint8_t (*)(void* hud);
using HudOnWidgetEventFn = void (*)(void* hud, void* widget, uint32_t event_type);
using HudPerFrameSyncFn = void (*)(void* hud, void* fort_ref, uint8_t force,
                                   addr::TrackedRef32 char_ref, addr::TrackedRef32 sett_ref);
using HudBuildForCharFn = void (*)(void* hud, uint32_t tab_idx, addr::TrackedRef32 char_ref);
using HudBuildForSettFn = void (*)(void* hud, uint32_t tab_idx, addr::TrackedRef32 sett_ref);
using HudBuildForFortFn = void (*)(void* hud, void* fort_ref, uint32_t tab_idx);

EventDispatcherFn g_orig_event_dispatcher = nullptr;
RetrainUnitFn g_orig_retrain_unit = nullptr;
DetachPrimaryArmyFn g_orig_detach_primary_army = nullptr;
BattleRegisterArmyFn g_orig_battle_register_army = nullptr;
ArmyMergeFn g_orig_army_merge = nullptr;
using ArmyDoMergeFn = void (*)(void* target, void* source);
using ArmyCanTakeUnitsFn = uint8_t (*)(void* target, void* unit_list);
ArmyDoMergeFn g_orig_army_do_merge = nullptr;
using ResidenceCanAdmitFn = uint8_t (*)(void* residence, void* character);
using CharacterSettleFn = void (*)(void* character);
ResidenceCanAdmitFn g_orig_residence_can_admit = nullptr;
CharacterSettleFn g_orig_character_settle = nullptr;
ArmyCanTakeUnitsFn g_orig_army_can_take_units_a = nullptr;
ArmyCanTakeUnitsFn g_orig_army_can_take_units_b = nullptr;
ArmyMoveFn g_orig_army_move1 = nullptr;
ArmyMoveFn g_orig_army_move2 = nullptr;
ArmyMoveFn g_orig_army_move3 = nullptr;
ArmyMoveFn g_orig_army_move4 = nullptr;
VfsXmlParseFn g_orig_vfs_xml_parse = nullptr;
LogStreamDtorFn g_orig_log_stream_dtor = nullptr;
FatalErrorFn g_orig_fatal_error = nullptr;
DozeMessageBoxAFn g_orig_doze_msgbox = nullptr;
LoadSingleTextureFn g_orig_load_single_texture = nullptr;
DozeFopenFn g_orig_doze_fopen = nullptr;
GfxLoadPendingTexturesFn g_orig_gfx_load_pending_textures = nullptr;
std::atomic<uint32_t> g_dir_fopen_logged{0};
std::atomic<uint32_t> g_gfx_tex_fail_logged{0};
thread_local uint64_t g_tls_gfx_tex_caller_va = 0;
D3dxCreateTexFromMemExFn g_orig_d3dx_create_tex = nullptr;
D3dxCreateCubeTexFromMemFn g_orig_d3dx_create_cube_tex = nullptr;
GfxTexGetSurfaceLevelFn g_orig_gfx_tex_get_surface_level = nullptr;
std::atomic<uint32_t> g_dds_fb_logged{0};
std::atomic<uint32_t> g_cube_fb_logged{0};
GetAvailableTextureMemFn g_orig_get_avail_tex_mem = nullptr;
FormatCoreExceptionFn g_orig_format_core_exception = nullptr;
GameMainFn g_orig_game_main = nullptr;
TeardownCleanupFn g_orig_teardown_cleanup = nullptr;
UiUnitCardUpdateFn g_orig_ui_unit_card_update = nullptr;
UiUnitCardOnDragStartFn g_orig_ui_unit_card_on_drag_start = nullptr;
UiUnitCardOnMouseEventFn g_orig_ui_unit_card_on_mouse_event = nullptr;
std::atomic<uint32_t> g_m2tw_warn_logged{0};
std::atomic<uint32_t> g_m2tw_missing_logged{0};
std::atomic<uint32_t> g_m2tw_err_logged{0};
std::atomic<uint32_t> g_m2tw_always_logged{0};
std::mutex g_m2tw_log_site_mu;
std::unordered_map<uint64_t, uint32_t> g_m2tw_log_site_counts;

std::atomic<uint64_t> g_watchdog_heartbeat_ms{0};
std::atomic<uintptr_t> g_watchdog_slide{0};
std::atomic<uintptr_t> g_watchdog_text_start{0};
std::atomic<uintptr_t> g_watchdog_text_end{0};
std::atomic<bool> g_watchdog_active{false};
std::atomic<bool> g_watchdog_stop{false};
pthread_t g_watchdog_target_thread{};

uint64_t MonotonicNowMs() {
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

void WatchdogAppendStr(char* buf, size_t cap, size_t& pos, const char* s) {
  while (s && *s && pos + 1 < cap) {
    buf[pos++] = *s++;
  }
}

void WatchdogAppendHex64(char* buf, size_t cap, size_t& pos, uint64_t v) {
  static constexpr char kHex[] = "0123456789abcdef";
  WatchdogAppendStr(buf, cap, pos, "0x");
  bool started = false;
  for (int shift = 60; shift >= 0; shift -= 4) {
    const uint8_t nib = static_cast<uint8_t>((v >> shift) & 0xfu);
    if (nib != 0 || started || shift == 0) {
      started = true;
      if (pos + 1 < cap) buf[pos++] = kHex[nib];
    }
  }
}

void WatchdogAppendDec(char* buf, size_t cap, size_t& pos, uint64_t v) {
  char tmp[24];
  int n = 0;
  do {
    tmp[n++] = static_cast<char>('0' + (v % 10u));
    v /= 10u;
  } while (v > 0 && n < 24);
  while (n > 0 && pos + 1 < cap) {
    buf[pos++] = tmp[--n];
  }
}

void WatchdogSigUsr2Handler(int /*sig*/) {
  if (!g_watchdog_active.load(std::memory_order_relaxed)) return;
  void* frames[24]{};
  const int n = ::backtrace(frames, 24);
  const uintptr_t slide = g_watchdog_slide.load(std::memory_order_relaxed);
  const uintptr_t text_s = g_watchdog_text_start.load(std::memory_order_relaxed);
  const uintptr_t text_e = g_watchdog_text_end.load(std::memory_order_relaxed);
  const uint64_t last_hb = g_watchdog_heartbeat_ms.load(std::memory_order_relaxed);
  const uint64_t stall_ms = MonotonicNowMs() - last_hb;

  char out[1600];
  size_t pos = 0;
  WatchdogAppendStr(out, sizeof(out), pos, "[ironcrown-feral][watchdog-hang] stall_ms=");
  WatchdogAppendDec(out, sizeof(out), pos, stall_ms);
  WatchdogAppendStr(out, sizeof(out), pos, " frames=");
  WatchdogAppendDec(out, sizeof(out), pos, static_cast<uint64_t>(n > 0 ? n : 0));
  WatchdogAppendStr(out, sizeof(out), pos, "\n");
  for (int i = 0; i < n; ++i) {
    const uintptr_t pc = reinterpret_cast<uintptr_t>(frames[i]);
    WatchdogAppendStr(out, sizeof(out), pos, "  #");
    WatchdogAppendDec(out, sizeof(out), pos, static_cast<uint64_t>(i));
    WatchdogAppendStr(out, sizeof(out), pos, " pc=");
    WatchdogAppendHex64(out, sizeof(out), pos, pc);
    if (pc >= text_s && pc < text_e) {
      WatchdogAppendStr(out, sizeof(out), pos, " unslid=");
      WatchdogAppendHex64(out, sizeof(out), pos, pc - slide);
    }
    WatchdogAppendStr(out, sizeof(out), pos, "\n");
  }
  if (pos > 0) {
    (void)::write(STDERR_FILENO, out, pos);
  }
}

// Samples every other thread (suspend -> registers -> frame-pointer walk -> resume) when the
// main loop stalls: the main thread is usually just waiting on the game-logic thread
// (semaphore at 0x100e0ad6a), so the logic thread's stack is the one that shows the hang.
bool WatchdogReadWord(uintptr_t addr, uintptr_t* out) {
  vm_size_t got = 0;
  return vm_read_overwrite(mach_task_self(), static_cast<vm_address_t>(addr), sizeof(uintptr_t),
                           reinterpret_cast<vm_address_t>(out), &got) == KERN_SUCCESS &&
         got == sizeof(uintptr_t);
}

void WatchdogDumpAllThreads() {
  thread_act_array_t threads = nullptr;
  mach_msg_type_number_t count = 0;
  if (task_threads(mach_task_self(), &threads, &count) != KERN_SUCCESS) return;
  const thread_t self = mach_thread_self();
  const uintptr_t slide = g_watchdog_slide.load(std::memory_order_relaxed);
  const uintptr_t text_s = g_watchdog_text_start.load(std::memory_order_relaxed);
  const uintptr_t text_e = g_watchdog_text_end.load(std::memory_order_relaxed);
  for (mach_msg_type_number_t i = 0; i < count; ++i) {
    const thread_t t = threads[i];
    if (t == self) continue;
    uintptr_t pcs[20]{};
    int npc = 0;
    if (thread_suspend(t) == KERN_SUCCESS) {
      x86_thread_state64_t st{};
      mach_msg_type_number_t sc = x86_THREAD_STATE64_COUNT;
      if (thread_get_state(t, x86_THREAD_STATE64, reinterpret_cast<thread_state_t>(&st), &sc) ==
          KERN_SUCCESS) {
        pcs[npc++] = static_cast<uintptr_t>(st.__rip);
        uintptr_t fp = static_cast<uintptr_t>(st.__rbp);
        while (npc < 20 && fp != 0 && (fp & 7u) == 0u) {
          uintptr_t next = 0, ret = 0;
          if (!WatchdogReadWord(fp, &next) || !WatchdogReadWord(fp + 8u, &ret) || ret == 0) break;
          pcs[npc++] = ret;
          if (next <= fp) break;
          fp = next;
        }
      }
      thread_resume(t);
    }
    char out[1400];
    size_t pos = 0;
    WatchdogAppendStr(out, sizeof(out), pos, "[ironcrown-feral][watchdog-thread] port=");
    WatchdogAppendDec(out, sizeof(out), pos, static_cast<uint64_t>(t));
    WatchdogAppendStr(out, sizeof(out), pos, "\n");
    for (int k = 0; k < npc; ++k) {
      WatchdogAppendStr(out, sizeof(out), pos, "  #");
      WatchdogAppendDec(out, sizeof(out), pos, static_cast<uint64_t>(k));
      WatchdogAppendStr(out, sizeof(out), pos, " pc=");
      WatchdogAppendHex64(out, sizeof(out), pos, pcs[k]);
      if (pcs[k] >= text_s && pcs[k] < text_e) {
        WatchdogAppendStr(out, sizeof(out), pos, " unslid=");
        WatchdogAppendHex64(out, sizeof(out), pos, pcs[k] - slide);
      }
      WatchdogAppendStr(out, sizeof(out), pos, "\n");
    }
    if (pos > 0) (void)::write(STDERR_FILENO, out, pos);
    mach_port_deallocate(mach_task_self(), t);
  }
  mach_port_deallocate(mach_task_self(), self);
  vm_deallocate(mach_task_self(), reinterpret_cast<vm_address_t>(threads),
                count * sizeof(thread_act_t));
}

class WatchdogScope {
 public:
  WatchdogScope() {
    if (!mfmtw::qol::GetConfig().diagnostic_log) return;
    // Warm up backtrace(3) outside signal context so dyld binds symbols before SIGUSR2.
    void* warmup[4]{};
    (void)::backtrace(warmup, 4);

    g_watchdog_slide.store(MainSlide(), std::memory_order_relaxed);
    g_watchdog_text_start.store(TextStart(), std::memory_order_relaxed);
    g_watchdog_text_end.store(TextEnd(), std::memory_order_relaxed);
    g_watchdog_target_thread = ::pthread_self();
    g_watchdog_heartbeat_ms.store(MonotonicNowMs(), std::memory_order_relaxed);
    g_watchdog_stop.store(false, std::memory_order_relaxed);
    g_watchdog_active.store(true, std::memory_order_release);

    struct sigaction sa{};
    sa.sa_handler = &WatchdogSigUsr2Handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    (void)::sigaction(SIGUSR2, &sa, &prev_sa_);
    installed_sig_ = true;

    thread_ = std::thread([]() {
      uint64_t last_seen_hb = 0;
      int dumps_for_stall = 0;
      while (!g_watchdog_stop.load(std::memory_order_acquire)) {
        for (int step = 0; step < 10; ++step) {
          if (g_watchdog_stop.load(std::memory_order_acquire)) return;
          ::usleep(500000u);
        }
        const uint64_t hb = g_watchdog_heartbeat_ms.load(std::memory_order_relaxed);
        if (hb != last_seen_hb) {
          if (dumps_for_stall > 0) ironstats::Record(ironstats::Resumed);
          last_seen_hb = hb;
          dumps_for_stall = 0;
          continue;
        }
        const uint64_t now = MonotonicNowMs();
        if (now >= hb && (now - hb) >= 45000ULL && dumps_for_stall < 3) {
          if (dumps_for_stall == 0) ironstats::Record(ironstats::Stalls);
          ++dumps_for_stall;
          (void)::pthread_kill(g_watchdog_target_thread, SIGUSR2);
          if (dumps_for_stall == 1) {
            ::usleep(200000u);
            WatchdogDumpAllThreads();
          }
        }
      }
    });
  }

  ~WatchdogScope() {
    g_watchdog_active.store(false, std::memory_order_release);
    g_watchdog_stop.store(true, std::memory_order_release);
    if (thread_.joinable()) {
      thread_.join();
    }
    if (installed_sig_) {
      (void)::sigaction(SIGUSR2, &prev_sa_, nullptr);
    }
  }

  WatchdogScope(const WatchdogScope&) = delete;
  WatchdogScope& operator=(const WatchdogScope&) = delete;

 private:
  struct sigaction prev_sa_{};
  bool installed_sig_ = false;
  std::thread thread_;
};
std::atomic<uint32_t> g_tex_fallback_logged{0};
std::atomic<uint32_t> g_dds_fix_logged{0};
std::atomic<bool> g_vram_logged{false};
HudUpdateTabsFn g_orig_hud_update_tabs = nullptr;
HudOnWidgetEventFn g_orig_hud_on_widget_event = nullptr;
HudPerFrameSyncFn g_orig_hud_per_frame_sync = nullptr;
HudBuildForCharFn g_orig_hud_build_char = nullptr;
HudBuildForSettFn g_orig_hud_build_sett = nullptr;
HudBuildForFortFn g_orig_hud_build_fort = nullptr;

struct GarrisonDatabaseCache {
  bool loaded = false;
  uint32_t fail_logs = 0;
  std::map<std::string, mfmtw::garrison::UnitInfo> units;
  std::vector<std::string> city_levels;
  std::vector<std::string> castle_levels;
  std::map<std::string, std::vector<mfmtw::garrison::BuildingRecruit>> building_recruits;
};

GarrisonDatabaseCache g_db{};

std::string LowerAscii(std::string s) {
  for (char& ch : s) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return s;
}

std::string ReadGameLibcxxString(uint64_t unslid_va) {
  const auto* raw = reinterpret_cast<const uint8_t*>(GameAddr(unslid_va));
  if (!raw) return {};
  if ((raw[0] & 1u) == 0u) {
    const size_t len = std::min<size_t>(raw[0] >> 1, 22u);
    return std::string(reinterpret_cast<const char*>(raw + 1), len);
  }
  const uint64_t len = *reinterpret_cast<const uint64_t*>(raw + 8);
  const char* ptr = *reinterpret_cast<const char* const*>(raw + 16);
  if (!ptr || len == 0) return {};
  return std::string(ptr, std::min<size_t>(static_cast<size_t>(len), 512u));
}

void EnsureGarrisonDataLoaded() {
  if (g_db.loaded) return;

  static bool logged_mod_env = false;
  auto resolve = GameFn<const char* (*)(const char*)>(addr::kFnResolveDataPath);
  if (!logged_mod_env) {
    logged_mod_env = true;
    const char* edu_path = resolve("export_descr_unit.txt");
    std::fprintf(stderr,
                 "[ironcrown-feral] mod-env: has_mod=%u io.file_first=%u features.mod='%s' resolved_edu='%s'\n",
                 static_cast<unsigned>(*GamePtr<uint8_t>(addr::kHasModFlag)),
                 static_cast<unsigned>(*GamePtr<uint8_t>(addr::kIoFileFirstFlag)),
                 ReadGameLibcxxString(addr::kFeaturesModStr).c_str(),
                 edu_path ? edu_path : "(null)");
  }

  std::string edu_text;
  std::string edb_text;
  const bool have_edu = ReadGameDataText("export_descr_unit.txt", &edu_text);
  const bool have_edb = ReadGameDataText("export_descr_buildings.txt", &edb_text);
  if (!have_edu || !have_edb) {
    if (g_db.fail_logs < 5u) {
      ++g_db.fail_logs;
      const char* edu_path = resolve("export_descr_unit.txt");
      const char* edb_path = resolve("export_descr_buildings.txt");
      std::fprintf(stderr,
                   "[ironcrown-feral] garrison: failed to read data files (edu=%d '%s', edb=%d '%s')\n",
                   int(have_edu), edu_path ? edu_path : "(null)",
                   int(have_edb), edb_path ? edb_path : "(null)");
    }
    return;
  }

  g_db.units = mfmtw::garrison::ParseUnits(edu_text);
  g_db.city_levels = mfmtw::garrison::ParseBuildingLevels(edb_text, "core_building");
  g_db.castle_levels = mfmtw::garrison::ParseBuildingLevels(edb_text, "core_castle_building");
  g_db.building_recruits = mfmtw::garrison::ParseBuildingRecruits(edb_text);
  g_db.loaded = !g_db.units.empty();

  std::fprintf(stderr,
               "[ironcrown-feral] garrison: loaded %zu EDU units, %zu city lvls, %zu castle lvls, %zu recruit buildings\n",
               g_db.units.size(), g_db.city_levels.size(), g_db.castle_levels.size(),
               g_db.building_recruits.size());
  mfmtw::qol::DiagLog("garrison", "loaded units=%zu city_lvls=%zu castle_lvls=%zu buildings=%zu",
                      g_db.units.size(), g_db.city_levels.size(), g_db.castle_levels.size(),
                      g_db.building_recruits.size());
}

// ============================================================================
// Unit Tagging & Roster Helpers
// ============================================================================

bool IsGarrisonUnit(void* unit) {
  if (!unit) return false;
  auto** handle = *reinterpret_cast<void***>(static_cast<char*>(unit) + 0x3B58);
  if (!handle || !*handle) return false;
  const auto* hdr = static_cast<const uint16_t*>(*handle);
  constexpr size_t kTagLen = sizeof(kDefenderNickname) - 1u;
  if (hdr[1] != kTagLen) return false;
  const uint16_t* chars = hdr + 3;
  for (size_t i = 0; i < kTagLen; ++i) {
    if (chars[i] != static_cast<uint16_t>(static_cast<uint8_t>(kDefenderNickname[i]))) {
      return false;
    }
  }
  return true;
}

void NameGarrisonUnit(void* unit) {
  if (!unit) return;
  alignas(8) uint64_t tmp_ustr = 0;
  GameFn<void (*)(void*, const char*)>(addr::kFnUiStringCtorFromAscii)(&tmp_ustr, kDefenderNickname);
  GameFn<void (*)(void*, const void*)>(addr::kFnUiStringAssign)(
      static_cast<char*>(unit) + 0x3B58, &tmp_ustr);
  GameFn<void (*)(void*)>(addr::kFnUiStringDtor)(&tmp_ustr);
}

uint32_t ArmyUnitCount(void* army) {
  if (!army) return 0;
  return std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(army) + 0x8C), kMaxArmyUnits);
}

std::vector<void*> CollectArmyUnits(void* army) {
  std::vector<void*> out;
  if (!army) return out;
  auto** units = *reinterpret_cast<void** const*>(static_cast<const char*>(army) + 0x80);
  const uint32_t n = ArmyUnitCount(army);
  for (uint32_t i = 0; i < n && units; ++i) {
    if (units[i]) out.push_back(units[i]);
  }
  return out;
}

bool IsDefenderArmy(void* army) {
  if (!army) return false;
  auto** units = *reinterpret_cast<void** const*>(static_cast<const char*>(army) + 0x80);
  const uint32_t n = ArmyUnitCount(army);
  if (!units || n == 0) return false;
  for (uint32_t i = 0; i < n; ++i) {
    if (!IsGarrisonUnit(units[i])) return false;
  }
  return true;
}

bool HasGarrisonUnit(void* army) {
  if (!army) return false;
  auto** units = *reinterpret_cast<void** const*>(static_cast<const char*>(army) + 0x80);
  const uint32_t n = ArmyUnitCount(army);
  for (uint32_t i = 0; units && i < n; ++i) {
    if (IsGarrisonUnit(units[i])) return true;
  }
  return false;
}

void* DetachedGarrison(void* sett) {
  if (!sett) return nullptr;
  void* owner = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x270);
  if (!owner) return nullptr;
  void* primary = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x68);
  auto** armies = *reinterpret_cast<void** const*>(static_cast<const char*>(owner) + 0x1F8);
  const uint32_t count = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(owner) + 0x204), 4096u);
  for (uint32_t i = 0; i < count && armies; ++i) {
    void* army = armies[i];
    if (army && army != primary &&
        *reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x168) == sett &&
        IsDefenderArmy(army)) {
      return army;
    }
  }
  return nullptr;
}

std::vector<void*> GarrisonUnits(void* sett) {
  std::vector<void*> defenders;
  if (!sett) return defenders;
  std::set<void*> seen;
  for (void* unit : CollectArmyUnits(*reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x68))) {
    if (IsGarrisonUnit(unit) && seen.insert(unit).second) defenders.push_back(unit);
  }
  if (void* detached = DetachedGarrison(sett)) {
    for (void* unit : CollectArmyUnits(detached)) {
      if (IsGarrisonUnit(unit) && seen.insert(unit).second) defenders.push_back(unit);
    }
  }
  return defenders;
}

// ============================================================================
// Garrison Planning & Raising
// ============================================================================

struct CoreChains {
  void* city = nullptr;
  void* castle = nullptr;
};

CoreChains FindCoreChains() {
  static CoreChains cached{};
  if (cached.city || cached.castle) return cached;
  if (!g_db.loaded) return {};

  const std::string city0 = g_db.city_levels.empty() ? "" : LowerAscii(g_db.city_levels[0]);
  const std::string castle0 = g_db.castle_levels.empty() ? "" : LowerAscii(g_db.castle_levels[0]);
  void* building_db = reinterpret_cast<void*>(GameAddr(addr::kBuildingDb));
  auto chain_at = GameFn<void* (*)(void*, uint32_t)>(addr::kFnBuildingDbChainAt);
  auto level_name_fn = GameFn<const char** (*)(void*)>(addr::kFnBuildingLevelGetName);

  CoreChains found{};
  for (uint32_t i = 0; i < 512u; ++i) {
    void* chain = chain_at(building_db, i);
    if (!chain) break;
    auto* levels = *reinterpret_cast<char* const*>(static_cast<const char*>(chain) + 0xE8);
    const uint32_t level_count =
        *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0xF8);
    if (!levels || level_count == 0) continue;
    const char** name_rec = level_name_fn(levels);
    if (!name_rec || !*name_rec) continue;
    const std::string lname = LowerAscii(*name_rec);
    if (!city0.empty() && lname == city0) found.city = chain;
    if (!castle0.empty() && lname == castle0) found.castle = chain;
  }
  if (found.city || found.castle) cached = found;
  return found;
}

void SettlementTier(void* sett, int* out_tier, bool* out_castle) {
  *out_tier = 0;
  *out_castle = false;
  if (!sett) return;

  const CoreChains core = FindCoreChains();
  if (core.city || core.castle) {
    auto* const* buildings = reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0xB90);
    const uint32_t n = std::min<uint32_t>(
        *reinterpret_cast<const uint32_t*>(static_cast<const char*>(sett) + 0xF90), 64u);
    for (uint32_t i = 0; i < n; ++i) {
      void* b = buildings[i];
      if (!b) continue;
      void* chain = *reinterpret_cast<void* const*>(static_cast<const char*>(b) + 0x48);
      const int level =
          static_cast<int>(*reinterpret_cast<const uint8_t*>(static_cast<const char*>(b) + 0x50)) + 1;
      if (chain && chain == core.city) {
        *out_tier = std::clamp(level, 1, 5);
      }
      if (chain && chain == core.castle) {
        *out_tier = std::clamp(level, 1, 5);
        *out_castle = true;
      }
    }
  }

  if (*out_tier == 0) {
    const int fallback_tier =
        static_cast<int>(*reinterpret_cast<const uint32_t*>(static_cast<const char*>(sett) + 0x29C)) + 1;
    *out_tier = std::clamp(fallback_tier, 1, 5);
    *out_castle =
        (*reinterpret_cast<const uint8_t*>(static_cast<const char*>(sett) + 0x2A8) != 0);
  }
}

std::string UnitTypeName(void* edu_entry) {
  if (!edu_entry) return {};
  const char* p = *reinterpret_cast<const char* const*>(edu_entry);
  if (!p) return {};
  return LowerAscii(std::string(p));
}

bool EduHasFaction(void* edu_entry, uint32_t faction_index) {
  return IsEduOwnedByFaction64(edu_entry, faction_index);
}

int EduFactionPopcount(void* edu_entry) {
  return EduFactionPopcount64(edu_entry);
}

struct GarrisonPlan {
  int tier = 0;
  bool castle = false;
  bool from_capabilities = false;
  std::vector<std::pair<std::string, int>> units;
  int size() const {
    int total = 0;
    for (const auto& u : units) total += u.second;
    return total;
  }
};

std::vector<std::string> RaisingOrder(const GarrisonPlan& p) {
  std::vector<std::string> order;
  auto left = p.units;
  bool any = true;
  while (any) {
    any = false;
    for (auto& [name, count] : left) {
      if (count > 0) {
        order.push_back(name);
        --count;
        any = true;
      }
    }
  }
  return order;
}

std::string FactionNameForIndex(uint32_t idx) {
  static std::map<uint32_t, std::string> cache;
  if (auto it = cache.find(idx); it != cache.end()) return it->second;
  if (mfmtw::qol::FactionNames().empty()) {
    std::string text;
    if (ReadGameDataText("descr_sm_factions.txt", &text)) {
      auto names = mfmtw::qol::ParseFactionNames(text);
      if (!names.empty()) mfmtw::qol::SetFactionNames(std::move(names));
    }
  }
  auto lookup = GameFn<int32_t (*)(const char*)>(addr::kFnLookupFactionIdx);
  for (const std::string& n : mfmtw::qol::FactionNames()) {
    if (lookup(n.c_str()) == static_cast<int32_t>(idx)) {
      return cache[idx] = LowerAscii(n);
    }
  }
  return {};
}

GarrisonPlan PlanFor(void* sett, std::map<std::string, uint32_t>* unit_indices = nullptr) {
  GarrisonPlan plan;
  if (!sett || !g_db.loaded) return plan;

  SettlementTier(sett, &plan.tier, &plan.castle);

  alignas(16) uint8_t capabilities[0x830]{};
  GameFn<void (*)(void*)>(addr::kFnCapabilitiesCtor)(capabilities);
  GameFn<void (*)(void*, void*)>(addr::kFnSettlementGetCapabilities)(sett, capabilities);

  auto* edu_db = static_cast<char*>(GetLiveEduDbPtr());
  char* edu_entries = edu_db + 0x08;
  constexpr size_t kEduStride = 0x520u;
  const uint32_t edu_count = std::min<uint32_t>(GetLiveEduCount(), 2048u);

  const uint32_t cap_count =
      std::min<uint32_t>(*reinterpret_cast<const uint32_t*>(capabilities + 0x828), 64u);
  std::vector<std::string> available;
  for (uint32_t i = 0; i < cap_count; ++i) {
    const uint32_t idx =
        *reinterpret_cast<const uint32_t*>(capabilities + 0x328 + i * 20u);
    if (idx >= edu_count) continue;
    void* entry = edu_entries + idx * kEduStride;
    if (*reinterpret_cast<const uint32_t*>(static_cast<const char*>(entry) + 0x70) == 4u) continue;
    const std::string tname = UnitTypeName(entry);
    if (!g_db.units.contains(tname)) continue;
    available.push_back(tname);
    if (unit_indices) unit_indices->emplace(tname, idx);
  }

  plan.units = mfmtw::garrison::PlanGarrison(plan.tier, plan.castle, available, g_db.units);
  if (!plan.units.empty()) {
    plan.from_capabilities = true;
    return plan;
  }

  // Fallback for Turn 1 before script event_counters populate live capabilities:
  // inspect built buildings against export_descr_buildings.txt recruit_pool entries.
  void* owner = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x270);
  if (!owner) return plan;
  const uint32_t fidx = *reinterpret_cast<const uint32_t*>(static_cast<const char*>(owner) + 0x168);
  if (fidx >= 64u) return plan;

  std::map<std::string, uint32_t> edu_by_name;
  for (uint32_t i = 0; i < edu_count; ++i) {
    void* entry = edu_entries + i * kEduStride;
    if (*reinterpret_cast<const uint32_t*>(static_cast<const char*>(entry) + 0x70) == 4u) continue;
    if (!EduHasFaction(entry, fidx)) continue;
    const std::string name = UnitTypeName(entry);
    if (!name.empty()) edu_by_name.emplace(name, i);
  }

  const std::string fac_name = FactionNameForIndex(fidx);
  auto level_name_fn = GameFn<const char** (*)(void*)>(addr::kFnBuildingLevelGetName);
  std::vector<std::string> b_avail;
  std::set<std::string> seen_units;

  auto* const* buildings = reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0xB90);
  const uint32_t b_count = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(sett) + 0xF90), 64u);
  for (uint32_t i = 0; i < b_count; ++i) {
    void* b = buildings[i];
    if (!b) continue;
    void* chain = *reinterpret_cast<void* const*>(static_cast<const char*>(b) + 0x48);
    const uint32_t lvl = *reinterpret_cast<const uint8_t*>(static_cast<const char*>(b) + 0x50);
    if (!chain) continue;
    auto* levels = *reinterpret_cast<char* const*>(static_cast<const char*>(chain) + 0xE8);
    const uint32_t lvl_count =
        *reinterpret_cast<const uint32_t*>(static_cast<const char*>(chain) + 0xF8);
    if (!levels || lvl >= lvl_count) continue;
    const char** name_rec = level_name_fn(levels + lvl * 0x4C8u);
    if (!name_rec || !*name_rec) continue;
    const std::string lname = LowerAscii(*name_rec);
    const auto rec_it = g_db.building_recruits.find(lname);
    if (rec_it == g_db.building_recruits.end()) continue;
    for (const auto& rec : rec_it->second) {
      if (!fac_name.empty() && !rec.factions.empty() &&
          std::find(rec.factions.begin(), rec.factions.end(), fac_name) == rec.factions.end()) {
        continue;
      }
      const auto edu_it = edu_by_name.find(rec.unit);
      if (edu_it == edu_by_name.end()) continue;
      if (seen_units.insert(rec.unit).second) {
        b_avail.push_back(rec.unit);
        if (unit_indices) unit_indices->emplace(rec.unit, edu_it->second);
      }
    }
  }

  plan.units = mfmtw::garrison::PlanGarrison(plan.tier, plan.castle, b_avail, g_db.units);
  if (!plan.units.empty()) return plan;

  // Last-resort militia fallback when a settlement lacks any recruitment building.
  std::string militia;
  uint32_t militia_idx = 0;
  int militia_pop = 0;
  int militia_cost = 0;
  for (uint32_t i = 0; i < edu_count; ++i) {
    void* entry = edu_entries + i * kEduStride;
    if (*reinterpret_cast<const uint32_t*>(static_cast<const char*>(entry) + 0x70) == 4u) continue;
    if (!EduHasFaction(entry, fidx)) continue;
    const auto u_it = g_db.units.find(UnitTypeName(entry));
    if (u_it == g_db.units.end() || u_it->second.role != mfmtw::garrison::Role::Melee) continue;
    const int pop = EduFactionPopcount(entry);
    if (!militia.empty() &&
        (pop > militia_pop || (pop == militia_pop && u_it->second.cost >= militia_cost))) {
      continue;
    }
    militia = u_it->first;
    militia_idx = i;
    militia_pop = pop;
    militia_cost = u_it->second.cost;
  }
  if (!militia.empty()) {
    plan.units.emplace_back(militia, mfmtw::garrison::GarrisonSize(plan.tier, plan.castle));
    if (unit_indices) unit_indices->emplace(militia, militia_idx);
  }
  return plan;
}

void* CreateDetachedGarrison(void* sett, void* faction) {
  void* army = GameFn<void* (*)(size_t)>(addr::kFnGameOperatorNew)(0x1F8u);
  if (!army) return nullptr;
  GameFn<void (*)(void*, void*, uint32_t)>(addr::kFnArmyCtor)(army, nullptr, 0u);
  GameFn<void (*)(void*, void*)>(addr::kFnArmySetFaction)(army, faction);
  GameFn<void (*)(void*, void*)>(addr::kFnArmySetResidence)(army, sett);
  return army;
}

void RegisterDetachedGarrison(void* faction, void* sett, void* army) {
  if (!faction || !sett || !army) return;
  GameFn<void (*)(void*, void*)>(addr::kFnFactionRegisterArmy)(faction, army);
  void* desc = *reinterpret_cast<void* const*>(static_cast<const char*>(faction) + 0x198);
  if (desc && *reinterpret_cast<const uint8_t*>(static_cast<const char*>(desc) + 0xFB) != 0) {
    void* region = GameFn<void* (*)(void*)>(addr::kFnSettlementGetRegion)(sett);
    const uint32_t rebel_type =
        region ? *reinterpret_cast<const uint32_t*>(static_cast<const char*>(region) + 0xA8) : 0u;
    GameFn<void (*)(void*, void*, uint32_t)>(addr::kFnArmySetRebelRegion)(army, nullptr, rebel_type);
  }
  if (void* strat_map = *GamePtr<void*>(addr::kStratMapPtr)) {
    const uint32_t region_id =
        *reinterpret_cast<const uint32_t*>(static_cast<const char*>(sett) + 0x2B0);
    GameFn<void (*)(void*, void*, uint32_t)>(addr::kFnStratMapRegisterArmyRegion)(
        strat_map, army, region_id);
  }
}

void SeparateExistingDefenders(void* sett, void* faction) {
  if (!sett || !faction) return;
  void* primary = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x68);
  if (!primary || IsDefenderArmy(primary)) return;

  void* reserve = DetachedGarrison(sett);
  auto add_unit = GameFn<void (*)(void*, void*, uint32_t)>(addr::kFnArmyAddUnit);
  for (void* unit : CollectArmyUnits(primary)) {
    if (!IsGarrisonUnit(unit)) continue;
    const bool create = (reserve == nullptr);
    if (create) reserve = CreateDetachedGarrison(sett, faction);
    if (!reserve) return;
    add_unit(reserve, unit, 0u);
    if (create) {
      RegisterDetachedGarrison(faction, sett, reserve);
    }
  }
}

void DetachMixedGarrisonIfResident(void* army) {
  if (!mfmtw::qol::GetConfig().garrisons || !army) return;
  if (!HasGarrisonUnit(army) || IsDefenderArmy(army)) return;
  void* residence = *reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x168);
  if (!residence) return;
  void** vt = *reinterpret_cast<void***>(residence);
  if (!vt) return;
  void* sett = reinterpret_cast<void* (*)(void*)>(vt[0x40 / 8])(residence);
  if (sett && *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x68) == army) {
    void* owner = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x270);
    if (owner && owner == *reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x70)) {
      SeparateExistingDefenders(sett, owner);
      mfmtw::qol::DiagLog("garrison", "detached mixed resident garrison sett=%p army=%p", sett, army);
    }
  }
}

void* RaiseDefender(void* sett, void* faction, void* army, uint32_t edu_idx) {
  void* region = GameFn<void* (*)(void*)>(addr::kFnSettlementGetRegion)(sett);
  void* edu_db = GetLiveEduDbPtr();
  const uint32_t fidx =
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x168);

  using CreateUnitFn = void* (*)(void*, void*, uint32_t, uint32_t, uint32_t,
                                 int32_t, uint32_t, uint32_t);
  void* unit = GameFn<CreateUnitFn>(addr::kFnEduDbCreateUnit)(
      edu_db, region, edu_idx, fidx, 0u, -1, 0u, 0u);
  if (!unit) {
    std::fprintf(stderr,
                 "[ironcrown-feral] garrison: unit factory failed edu=%u fidx=%u region=%p\n",
                 edu_idx, fidx, region);
    return nullptr;
  }

  NameGarrisonUnit(unit);
  GameFn<void (*)(void*, void*, uint32_t)>(addr::kFnArmyAddUnit)(army, unit, 0u);
  if (!IsGarrisonUnit(unit)) {
    std::fprintf(stderr,
                 "[ironcrown-feral] garrison: warning could not verify defender nickname on edu=%u\n",
                 edu_idx);
  }
  void* attached_army = *reinterpret_cast<void* const*>(static_cast<const char*>(unit) + 0x460);
  if (attached_army != army) {
    std::fprintf(stderr,
                 "[ironcrown-feral] garrison: unit not added to army edu=%u unit_army=%p expected=%p\n",
                 edu_idx, attached_army, army);
    return nullptr;
  }
  return unit;
}

int MusterGarrison(void* sett, void* faction, bool initial_only) {
  auto defenders = GarrisonUnits(sett);
  if (initial_only && !defenders.empty()) return 0;

  std::map<std::string, uint32_t> indices;
  const GarrisonPlan plan = PlanFor(sett, &indices);
  if (!initial_only && plan.from_capabilities && !defenders.empty()) {
    bool any_match = false;
    for (void* unit : defenders) {
      void* edu = *reinterpret_cast<void* const*>(static_cast<const char*>(unit) + 0x480);
      const std::string uname = UnitTypeName(edu);
      for (const auto& [planned_name, _] : plan.units) {
        if (LowerAscii(planned_name) == uname) {
          any_match = true;
          break;
        }
      }
      if (any_match) break;
    }
    if (!any_match) {
      void* old_army = DetachedGarrison(sett);
      if (!old_army) {
        void* p = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x68);
        if (IsDefenderArmy(p)) old_army = p;
      }
      if (old_army) {
        GameFn<void (*)(void*, uint8_t, uint8_t, uint32_t, uint8_t, uint8_t)>(
            addr::kFnArmyDisband)(old_army, 0u, 0u, 0u, 0u, 0u);
        defenders = GarrisonUnits(sett);
      }
    }
  }

  if (plan.size() == 0) {
    static uint32_t empty_plan_logs = 0;
    if (empty_plan_logs < 5u) {
      ++empty_plan_logs;
      std::fprintf(stderr,
                   "[ironcrown-feral] garrison: empty plan sett=%p tier=%d castle=%d caps=%d\n",
                   sett, plan.tier, int(plan.castle), int(plan.from_capabilities));
    }
    return 0;
  }
  if (defenders.size() >= static_cast<size_t>(plan.size())) return 0;

  void* army = DetachedGarrison(sett);
  void* primary = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x68);
  bool register_reserve = false;
  if (!army && !primary) {
    army = GameFn<void* (*)(void*)>(addr::kFnSettlementCreateGarrisonArmy)(sett);
  } else if (!army && IsDefenderArmy(primary)) {
    army = primary;
  } else if (!army) {
    army = CreateDetachedGarrison(sett, faction);
    register_reserve = true;
  }
  if (!army) return 0;

  std::map<std::string, int> have;
  for (void* def : defenders) {
    void* edu = *reinterpret_cast<void* const*>(static_cast<const char*>(def) + 0x480);
    ++have[UnitTypeName(edu)];
  }

  int raised = 0;
  const int limit = defenders.empty() ? plan.size() : 1;
  for (const std::string& type : RaisingOrder(plan)) {
    if (raised == limit || ArmyUnitCount(army) >= kMaxArmyUnits) break;
    if (--have[LowerAscii(type)] >= 0) continue;
    const auto it = indices.find(type);
    if (it == indices.end()) continue;
    if (!RaiseDefender(sett, faction, army, it->second)) break;
    if (register_reserve) {
      RegisterDetachedGarrison(faction, sett, army);
      register_reserve = false;
    }
    ++raised;
  }

  if (register_reserve && ArmyUnitCount(army) == 0) {
    void** vt = *reinterpret_cast<void***>(army);
    if (vt) reinterpret_cast<void (*)(void*)>(vt[0x08 / 8])(army);
  }
  if (initial_only && raised > 0) {
    std::fprintf(stderr,
                 "[ironcrown-feral] garrison: initial muster sett=%p raised=%d (plan=%d tier=%d castle=%d)\n",
                 sett, raised, plan.size(), plan.tier, int(plan.castle));
  }
  return raised;
}

// The settlement of the character's own faction on the tile where the character stands, or nullptr.
void* OwnSettlementUnder(void* character) {
  if (!character) return nullptr;
  void** vt = *reinterpret_cast<void***>(character);
  if (!vt) return nullptr;
  const auto* pos = reinterpret_cast<const addr::Pos2i* (*)(void*)>(vt[0xD8 / 8])(character);
  if (!pos) return nullptr;
  void* residence =
      GameFn<void* (*)(void*, const addr::Pos2i*)>(addr::kFnStratMapResidenceAt)(nullptr, pos);
  if (!residence) return nullptr;
  void** rvt = *reinterpret_cast<void***>(residence);
  if (!rvt) return nullptr;
  void* sett = reinterpret_cast<void* (*)(void*)>(rvt[0x40 / 8])(residence);
  if (!sett || sett != residence) return nullptr;
  void* owner = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x270);
  return owner && owner == GameFn<void* (*)(void*)>(addr::kFnCharacterGetFaction)(character)
             ? sett
             : nullptr;
}

// Armies left standing on top of their own city: builds before 0.4.7 saved them there after a battle
// beside the city. Settling them again now lets them in.
void ReturnStrandedArmies(void* faction) {
  auto** chars = *reinterpret_cast<void** const*>(static_cast<const char*>(faction) + 0x1E8);
  const uint32_t count = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x1F4), 4096u);
  std::vector<void*> stranded;
  for (uint32_t i = 0; i < count && chars; ++i) {
    void* ch = chars[i];
    if (!ch || *reinterpret_cast<const uint8_t*>(static_cast<const char*>(ch) + 0x108) != 0) continue;
    void* army = *reinterpret_cast<void* const*>(static_cast<const char*>(ch) + 0x180);
    if (!army || *reinterpret_cast<const uint8_t*>(static_cast<const char*>(army) + 0xC4) != 0) continue;
    void* sett = OwnSettlementUnder(ch);
    if (!sett) continue;
    void* main_army = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x68);
    if (IsDefenderArmy(army) || (main_army != army && IsDefenderArmy(main_army))) {
      stranded.push_back(ch);
    }
  }
  for (void* ch : stranded) GameFn<CharacterSettleFn>(addr::kFnCharacterSettle)(ch);
}

void MaintainGarrisons(void* faction) {
  if (!faction || !g_db.loaded) return;
  ReturnStrandedArmies(faction);

  // Disband defender armies belonging to settlements no longer owned by this faction.
  const uint32_t army_count = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x204), 4096u);
  auto disband_army = GameFn<void (*)(void*, uint8_t, uint8_t, uint32_t, uint8_t, uint8_t)>(
      addr::kFnArmyDisband);
  for (uint32_t i = army_count; i > 0; --i) {
    auto** armies = *reinterpret_cast<void** const*>(static_cast<const char*>(faction) + 0x1F8);
    if (!armies) break;
    void* army = armies[i - 1u];
    if (!army) continue;
    void* res = *reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x168);
    void* sett_owner =
        res ? *reinterpret_cast<void* const*>(static_cast<const char*>(res) + 0x270) : nullptr;
    if (!sett_owner || sett_owner == faction || !IsDefenderArmy(army)) continue;
    disband_army(army, 0u, 0u, 0u, 0u, 0u);
  }

  auto** setts = *reinterpret_cast<void** const*>(static_cast<const char*>(faction) + 0x218);
  const uint32_t nsetts = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x224), 512u);
  int raised = 0;
  int64_t refund = 0;

  for (uint32_t i = 0; i < nsetts && setts; ++i) {
    void* sett = setts[i];
    if (!sett) continue;
    SeparateExistingDefenders(sett, faction);
    raised += MusterGarrison(sett, faction, false);
    for (void* unit : GarrisonUnits(sett)) {
      void* edu = *reinterpret_cast<void* const*>(static_cast<const char*>(unit) + 0x480);
      const auto it = g_db.units.find(UnitTypeName(edu));
      if (it != g_db.units.end()) refund += it->second.upkeep;
    }
  }

  if (refund > 0) {
    void* treasury = static_cast<char*>(faction) + 0xC60;
    GameFn<void (*)(void*, int32_t, uint32_t)>(addr::kFnTreasuryAddMoney)(
        treasury, static_cast<int32_t>(std::min<int64_t>(refund, 2000000000LL)), 9u);
  }
  if (raised > 0 || refund > 0) {
    std::fprintf(stderr, "garrison: faction %u raised %d defenders, upkeep refund %lld\n",
                 *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x168),
                 raised, static_cast<long long>(refund));
  }
}

// ============================================================================
// Gradual Replenishment
// ============================================================================

int ReplenishArmy(void* army, double rate) {
  if (!army || rate <= 0.0) return 0;
  if (*reinterpret_cast<const uint8_t*>(static_cast<const char*>(army) + 0xC4) != 0) return 0;
  auto** units = *reinterpret_cast<void** const*>(static_cast<const char*>(army) + 0x80);
  const uint32_t n = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(army) + 0x8C), 64u);
  auto full_soldiers = GameFn<int32_t (*)(void*)>(addr::kFnEduGetFullSoldiers);
  auto add_soldiers = GameFn<void (*)(void*, int32_t, uint32_t)>(addr::kFnUnitAddSoldiers);

  int added = 0;
  for (uint32_t i = 0; i < n && units; ++i) {
    void* unit = units[i];
    if (!unit) continue;
    void* edu = *reinterpret_cast<void* const*>(static_cast<const char*>(unit) + 0x480);
    if (!edu) continue;
    const int full = full_soldiers(edu);
    const int cur =
        *reinterpret_cast<const int32_t*>(static_cast<const char*>(unit) + 0x724);
    const int add = mfmtw::garrison::SoldiersToAdd(cur, full, rate);
    if (add <= 0) continue;
    const uint32_t exp = std::min<uint32_t>(
        *reinterpret_cast<const uint32_t*>(static_cast<const char*>(unit) + 0x710), 9u);
    add_soldiers(unit, add, exp);
    added += add;
  }
  return added;
}

void ReplenishFactionWithRate(void* faction, double rate, const char* tag) {
  if (!faction || rate <= 0.0) return;
  const int faction_idx = static_cast<int>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x168));

  std::set<void*> done;
  int soldiers = 0;

  auto get_army = GameFn<void* (*)(void*)>(addr::kFnCharacterGetArmy);
  auto get_sett = GameFn<void* (*)(void*)>(addr::kFnCharacterGetSettlement);

  // Only units stationed inside one of the faction's OWN settlements replenish (user rule
  // 2026-12-18: no refilling in the field or while camping, so it stays balanced).
  std::set<void*> own_setts;
  auto** setts = *reinterpret_cast<void** const*>(static_cast<const char*>(faction) + 0x218);
  const uint32_t nsetts = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x224), 2048u);
  for (uint32_t i = 0; i < nsetts && setts; ++i) {
    if (setts[i]) own_setts.insert(setts[i]);
  }

  auto** chars = *reinterpret_cast<void** const*>(static_cast<const char*>(faction) + 0x1E8);
  const uint32_t nchars = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x1F4), 4096u);
  for (uint32_t i = 0; i < nchars && chars; ++i) {
    void* ch = chars[i];
    void* army = ch ? get_army(ch) : nullptr;
    if (!army || done.count(army) || IsDefenderArmy(army)) continue;
    void* in_sett = get_sett(ch);
    if (!in_sett || !own_setts.count(in_sett)) continue;  // field, camp, fort, enemy: none
    done.insert(army);
    soldiers += ReplenishArmy(army, rate);
  }

  for (void* sett : own_setts) {
    void* primary = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x68);
    void* detached = DetachedGarrison(sett);
    for (void* army : {primary, detached}) {
      if (army && !IsDefenderArmy(army) && done.insert(army).second) {
        soldiers += ReplenishArmy(army, rate);
      }
    }
  }

  if (soldiers > 0) {
    std::fprintf(stderr, "%s: faction %d +%d soldiers\n", tag, faction_idx, soldiers);
  }
}

void ReplenishFaction(void* faction) {
  const auto rates = mfmtw::garrison::RatesForLevel(mfmtw::qol::GetConfig().replenish);
  ReplenishFactionWithRate(faction, rates.city, "replenish");
}

// ----------------------------------------------------------------------------
// M2EX unit_replenish_rate / unit_replenish_cost (descr_ex.txt), CAPS-02.
// "Every turn a unit below full strength gets back this percentage of its full strength
// in fresh recruits, while its army is in its own faction's or an ally's territory, not
// at sea, not laying siege and not besieged. Generals' bodyguards keep their own
// regeneration." Cost = unit_replenish_cost x (EDU recruit cost / full soldiers) per man,
// paid from the treasury (recruitment category 4); a faction that cannot pay gets only
// the men it can afford.
//   ARMY: +0x80 units / +0x8C count, +0xC4 at sea, +0xF0 siege (non-null = besieging,
//   CHARACTER_IS_BESIEGING 0x100862900 -> 0x1008ac570), +0x128 leader CHARACTER,
//   +0x130 general's bodyguard UNIT (PercentageBodyguardKilled 0x1000a6c76),
//   +0x168 residence (SETTLEMENT/FORT; byte +0xF0 != 0 = under siege, I_SETTLEMENT_UNDER_SIEGE
//   0x100617fb7), +0x70 FACTION. Strat objects keep Pos2i at +0x18 (vtable +0xD8 0x1000748c0).
//   Region owner = *(STRAT_MAP + region*0x318 + 0x380), region id = tile(+0x68)[y*w+x]+0x20.
// ----------------------------------------------------------------------------
namespace {

const addr::Pos2i* StratObjectPos(const void* obj) {
  return obj ? reinterpret_cast<const addr::Pos2i*>(static_cast<const char*>(obj) + 0x18)
             : nullptr;
}

void* RegionOwnerAt(const addr::Pos2i* pos) {
  if (!pos) return nullptr;
  void* map = *GamePtr<void*>(addr::kStratMapPtr);
  if (!map) return nullptr;
  const auto* m = static_cast<const char*>(map);
  const int32_t w = *reinterpret_cast<const int32_t*>(m + 0x40);
  const int32_t h = *reinterpret_cast<const int32_t*>(m + 0x44);
  const auto* tiles = *reinterpret_cast<const uint8_t* const*>(m + 0x68);
  if (!tiles || pos->x < 0 || pos->y < 0 || w <= 0 || h <= 0 || pos->x >= w || pos->y >= h) {
    return nullptr;
  }
  const uint8_t* tile = tiles + (static_cast<uint64_t>(pos->y) * static_cast<uint64_t>(w) +
                                 static_cast<uint64_t>(pos->x)) * 0x40ULL;
  const uint32_t max_regions = mfmtw::qol::GetConfig().extended_regions ? 512u : 256u;
  const uint32_t region_id = *reinterpret_cast<const uint32_t*>(tile + 0x20);
  if (region_id >= max_regions) return nullptr;
  return *reinterpret_cast<void* const*>(m + static_cast<uint64_t>(region_id) * 0x318ULL + 0x380ULL);
}

bool M2exArmyMayReplenish(void* army, void* faction) {
  const auto* a = static_cast<const char*>(army);
  if (*reinterpret_cast<const uint8_t*>(a + 0xC4) != 0) return false;   // at sea
  if (*reinterpret_cast<void* const*>(a + 0xF0) != nullptr) return false;  // laying siege
  void* res = *reinterpret_cast<void* const*>(a + 0x168);
  if (res && *reinterpret_cast<const uint8_t*>(static_cast<const char*>(res) + 0xF0) != 0) {
    return false;  // besieged inside a settlement or fort
  }
  void* leader = *reinterpret_cast<void* const*>(a + 0x128);
  const addr::Pos2i* pos = leader ? StratObjectPos(leader) : (res ? StratObjectPos(res) : nullptr);
  void* owner = RegionOwnerAt(pos);
  if (!owner) return false;  // unowned/rebel/unknown land: no replenishment
  if (owner == faction) return true;
  const uint32_t owner_idx =
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(owner) + 0x168);
  if (owner_idx >= 64u || owner_idx == 31u || (!IsExtendedFactionsActive() && owner_idx >= 31u)) {
    return false;
  }
  const int32_t stance =
      GameFn<int32_t (*)(void*, uint32_t)>(addr::kFnFactionGetStance)(faction, owner_idx);
  return stance == 0;  // allied
}

}  // namespace

void M2exReplenishFaction(void* faction) {
  const auto& m2 = mfmtw::qol::GetM2exConfig();
  if (!faction || m2.unit_replenish_rate <= 0) return;
  const double rate = static_cast<double>(std::clamp(m2.unit_replenish_rate, 0, 100)) / 100.0;
  const float cost_factor = std::max(0.0f, m2.unit_replenish_cost);
  auto* treasury = static_cast<char*>(faction) + 0xC60;
  auto full_soldiers = GameFn<int32_t (*)(void*)>(addr::kFnEduGetFullSoldiers);
  auto add_soldiers = GameFn<void (*)(void*, int32_t, uint32_t)>(addr::kFnUnitAddSoldiers);
  auto spend = GameFn<void (*)(void*, int32_t, uint32_t)>(addr::kFnTreasurySpend);

  const uint32_t army_count = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x204), 4096u);
  int soldiers = 0;
  int64_t paid = 0;
  for (uint32_t i = 0; i < army_count; ++i) {
    auto** armies = *reinterpret_cast<void** const*>(static_cast<const char*>(faction) + 0x1F8);
    if (!armies) break;
    void* army = armies[i];
    if (!army || IsDefenderArmy(army)) continue;
    if (*reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x70) != faction) continue;
    if (!M2exArmyMayReplenish(army, faction)) continue;
    void* bodyguard = *reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x130);
    auto** units = *reinterpret_cast<void** const*>(static_cast<const char*>(army) + 0x80);
    const uint32_t n = std::min<uint32_t>(
        *reinterpret_cast<const uint32_t*>(static_cast<const char*>(army) + 0x8C), 64u);
    for (uint32_t u = 0; u < n && units; ++u) {
      void* unit = units[u];
      if (!unit || unit == bodyguard) continue;
      void* edu = *reinterpret_cast<void* const*>(static_cast<const char*>(unit) + 0x480);
      if (!edu) continue;
      // EDU category 4 = ships (retrain needs a port, 0x1006a9bdc): fleets are at sea.
      if (*reinterpret_cast<const int32_t*>(static_cast<const char*>(edu) + 0x70) == 4) continue;
      const int full = full_soldiers(edu);
      const int cur = *reinterpret_cast<const int32_t*>(static_cast<const char*>(unit) + 0x724);
      const int want = mfmtw::garrison::SoldiersToAdd(cur, full, rate);
      if (want <= 0) continue;
      const int recruit_cost = *reinterpret_cast<const uint16_t*>(static_cast<const char*>(edu) + 0x13A);
      const int64_t money = *reinterpret_cast<const int32_t*>(treasury + 0x8);
      int64_t cost = 0;
      const int add = mfmtw::qol::M2exAffordableReplenish(want, full, recruit_cost, cost_factor,
                                                          money, &cost);
      if (add <= 0) continue;
      if (cost > 0) {
        spend(treasury, static_cast<int32_t>(std::min<int64_t>(cost, 2000000000LL)), 4u);
        paid += cost;
      }
      const uint32_t exp = std::min<uint32_t>(
          *reinterpret_cast<const uint32_t*>(static_cast<const char*>(unit) + 0x710), 9u);
      add_soldiers(unit, add, exp);
      soldiers += add;
    }
  }
  if (soldiers > 0) {
    std::fprintf(stderr, "m2ex-replenish: faction %u +%d soldiers, cost %lld\n",
                 *reinterpret_cast<const uint32_t*>(static_cast<const char*>(faction) + 0x168),
                 soldiers, static_cast<long long>(paid));
  }
}

// ============================================================================
// Event Dispatcher, Retrain Guard, Residence Detach Guard
// ============================================================================

void HookedEventDispatcher(void* ev) {
  g_orig_event_dispatcher(ev);
  if (!ev) return;

  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.m2ex_mode && !cfg.garrisons && cfg.replenish == 0 && !cfg.diagnostic_log) return;

  const uint64_t vt = *reinterpret_cast<const uint64_t*>(ev);
  const bool turn_start = (vt == GameAddr(addr::kVtEventFactionTurnStart));
  const bool turn_end = (vt == GameAddr(addr::kVtEventFactionTurnEnd));
  if (!turn_start && !turn_end) return;

  void* faction = *reinterpret_cast<void* const*>(static_cast<const char*>(ev) + 0x08);
  if (!faction) return;

  const bool is_player = (faction == LookupPlayerFaction());
  if (turn_start && cfg.m2ex_mode) {
    OnM2exCampaignTurnStart(faction);
  }
  if (turn_start && cfg.garrisons && (cfg.garrison_all || is_player)) {
    EnsureGarrisonDataLoaded();
    MaintainGarrisons(faction);
  }
  // Single-owner replenishment arbitration: Ironcrown Extra replenish wins over M2EX rate.
  if (turn_end) {
    if (cfg.replenish > 0 && (cfg.replenish_all || is_player)) {
      ReplenishFaction(faction);
    } else if (cfg.m2ex_mode && mfmtw::qol::GetM2exConfig().unit_replenish_rate > 0) {
      M2exReplenishFaction(faction);
    }
  }
}

uint8_t HookedSettlementRetrainUnit(void* sett, void* unit) {
  if (mfmtw::qol::GetConfig().garrisons && sett && unit && IsGarrisonUnit(unit)) {
    void* army = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x68);
    if (army && *reinterpret_cast<void* const*>(static_cast<const char*>(unit) + 0x460) == army) {
      mfmtw::qol::DiagLog("garrison", "rejected retrain for garrison unit=%p", unit);
      return 0u;
    }
  }
  return g_orig_retrain_unit(sett, unit);
}

void HookedDetachPrimaryArmy(void* residence) {
  void* sett = nullptr;
  void* reserve = nullptr;
  if (residence && mfmtw::qol::GetConfig().garrisons) {
    void** vt = *reinterpret_cast<void***>(residence);
    if (vt) {
      sett = reinterpret_cast<void* (*)(void*)>(vt[0x40 / 8])(residence);
      if (sett == residence) reserve = DetachedGarrison(sett);
    }
  }
  g_orig_detach_primary_army(residence);
  if (reserve && sett &&
      *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x68) == nullptr &&
      *reinterpret_cast<void* const*>(static_cast<const char*>(reserve) + 0x70) ==
          *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x270)) {
    GameFn<void (*)(void*, void*)>(addr::kFnSettlementSetArmy)(sett, reserve);
  }
}

using ArmyCountMenForSideFn = uint32_t (*)(void*, int32_t);
ArmyCountMenForSideFn g_orig_army_count_men_for_side = nullptr;

uint32_t HookedArmyCountMenForSide(void* army, int32_t viewer_fid) {
  // Return exact soldier count for land armies (eliminates fog-of-war random fuzzing
  // and the out-of-bounds unit+0x20[viewer_fid] read when viewer_fid >= 32).
  if (army && *reinterpret_cast<const uint8_t*>(static_cast<const uint8_t*>(army) + 0xc4u) == 0u) {
    return GameFn<uint32_t (*)(void*)>(addr::kFnArmyCountMen)(army);
  }
  return g_orig_army_count_men_for_side(army, viewer_fid);
}

bool BattleAlreadyHasArmy(void* battle, void* army) {
  if (!battle || !army) return false;
  auto* b = static_cast<const uint8_t*>(battle);
  const uint32_t num_alliances = *reinterpret_cast<const uint32_t*>(b + 0x1101cu);
  const uint32_t a_count = num_alliances < 8u ? num_alliances : 8u;
  for (uint32_t a = 0u; a < a_count; ++a) {
    const uint8_t* alliance = b + 0xa0u + static_cast<size_t>(a) * 0x21e0u;
    const uint32_t n_primary = *reinterpret_cast<const uint32_t*>(alliance + 0x2080u);
    const uint32_t n_reinf = *reinterpret_cast<const uint32_t*>(alliance + 0x21b0u);
    const uint32_t total = (n_primary + n_reinf < 64u) ? (n_primary + n_reinf) : 64u;
    for (uint32_t j = 0u; j < total; ++j) {
      void* existing = *reinterpret_cast<void* const*>(alliance + 0x80u + static_cast<size_t>(j) * 0x80u + 0x08u);
      if (existing == army) return true;
    }
  }
  return false;
}

void HookedBattleRegisterArmy(void* battle, void* primary) {
  if (!battle || !primary) {
    g_orig_battle_register_army(battle, primary);
    return;
  }

  // Prevent duplicate ARMY* registration (fixes inflated pre-battle soldier totals).
  if (BattleAlreadyHasArmy(battle, primary)) {
    mfmtw::qol::DiagLog("battle", "skipped duplicate Battle::RegisterArmy for army %p", primary);
    return;
  }

  const auto& cfg = mfmtw::qol::GetConfig();
  if (cfg.diagnostic_log) {
    const uint32_t men = GameFn<uint32_t (*)(void*)>(addr::kFnArmyCountMen)(primary);
    const uint32_t units = *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(primary) + 0x8cu);
    mfmtw::qol::DiagLog("battle", "RegisterArmy army=%p units=%u men=%u", primary, units, men);
  }

  if (!cfg.garrisons) {
    g_orig_battle_register_army(battle, primary);
    return;
  }

  void* residence = *reinterpret_cast<void* const*>(static_cast<const char*>(primary) + 0x168);
  void* sett = nullptr;
  if (residence) {
    void** rvt = *reinterpret_cast<void***>(residence);
    if (rvt) sett = reinterpret_cast<void* (*)(void*)>(rvt[0x40 / 8])(residence);
  }
  void* sett_owner = sett ? *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x270) : nullptr;
  const bool allow_garrison = cfg.garrison_all || (sett_owner && sett_owner == LookupPlayerFaction());
  void* reserve =
      (allow_garrison && sett &&
       *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x68) == primary)
          ? DetachedGarrison(sett)
          : nullptr;

  auto ensure_captain = [&](void* army) -> bool {
    if (!army) return false;
    if (*reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x128) != nullptr) {
      return true;
    }
    if (!sett) return false;
    void** svt = *reinterpret_cast<void***>(sett);
    if (!svt) return false;
    const addr::Pos2i* pos = reinterpret_cast<const addr::Pos2i* (*)(void*)>(svt[0xD8 / 8])(sett);
    if (pos) {
      GameFn<void (*)(void*, const addr::Pos2i*, uint32_t)>(addr::kFnArmyCreateCaptain)(
          army, pos, 0u);
    }
    return *reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x128) != nullptr;
  };

  if (sett && IsDefenderArmy(primary) && !ensure_captain(primary)) {
    std::fprintf(stderr,
                 "[ironcrown-feral] garrison: failed to create captain for primary defender %p\n",
                 primary);
    return;
  }

  g_orig_battle_register_army(battle, primary);

  if (reserve && !BattleAlreadyHasArmy(battle, reserve) && ensure_captain(reserve)) {
    std::fprintf(stderr,
                 "[ironcrown-feral] garrison: registering siege reserve %p alongside primary %p\n",
                 reserve, primary);
    g_orig_battle_register_army(battle, reserve);
  }
}

// The settlement whose main army slot holds nothing but its automatic garrison, or nullptr. The
// engine then treats that garrison as the army a newcomer joins, so it counted against the 20-unit
// limit and a full army was refused.
void* GarrisonOnlySettlement(void* army) {
  if (!mfmtw::qol::GetConfig().garrisons || !army || !IsDefenderArmy(army)) return nullptr;
  void* residence = *reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x168);
  if (!residence) return nullptr;
  void** vt = *reinterpret_cast<void***>(residence);
  if (!vt) return nullptr;
  void* sett = reinterpret_cast<void* (*)(void*)>(vt[0x40 / 8])(residence);
  if (!sett || sett != residence ||
      *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x68) != army) {
    return nullptr;
  }
  return sett;
}

// Runs a capacity check with the garrison counted as no units. The checks only read the count.
template <typename Check>
uint8_t CheckIgnoringGarrison(void* target, Check&& check) {
  if (!GarrisonOnlySettlement(target)) return check();
  auto* count = reinterpret_cast<uint32_t*>(static_cast<char*>(target) + 0x8C);
  const uint32_t saved = *count;
  *count = 0u;
  const uint8_t ok = check();
  *count = saved;
  return ok;
}

uint8_t HookedArmyCanTakeUnitsA(void* target, void* unit_list) {
  return CheckIgnoringGarrison(target,
                               [&] { return g_orig_army_can_take_units_a(target, unit_list); });
}

uint8_t HookedArmyCanTakeUnitsB(void* target, void* unit_list) {
  return CheckIgnoringGarrison(target,
                               [&] { return g_orig_army_can_take_units_b(target, unit_list); });
}

// A battle beside a city takes its army out, and HookedDetachPrimaryArmy hands the main army slot to
// the garrison meanwhile. The engine admits an army only into an empty slot, so the returning army was
// refused and stood on top of the city, unselectable. The garrison does not count as occupying the
// slot: the engine then puts the returning army there and the garrison stays beside it, still resident.
uint8_t HookedResidenceCanAdmit(void* residence, void* character) {
  if (residence && character && mfmtw::qol::GetConfig().garrisons) {
    auto* slot = reinterpret_cast<void**>(static_cast<char*>(residence) + 0x68);
    void* garrison = *slot;
    void* army = *reinterpret_cast<void* const*>(static_cast<const char*>(character) + 0x180);
    if (garrison && army && army != garrison && !IsDefenderArmy(army) &&
        GarrisonOnlySettlement(garrison) == residence) {
      *slot = nullptr;
      const uint8_t ok = g_orig_residence_can_admit(residence, character);
      *slot = garrison;
      mfmtw::qol::DiagLog("garrison", "army of %u returns to sett=%p beside garrison of %u: %s",
                          ArmyUnitCount(army), residence, ArmyUnitCount(garrison),
                          ok ? "admitted" : "refused");
      return ok;
    }
  }
  return g_orig_residence_can_admit(residence, character);
}

// A garrison gets a captain on the city tile for the length of a siege battle but never leaves the
// city, so there is nothing to put back: its captain retires, as any captain does on entering a town.
void HookedCharacterSettle(void* character) {
  if (character && mfmtw::qol::GetConfig().garrisons &&
      *reinterpret_cast<const uint8_t*>(static_cast<const char*>(character) + 0x1B8) == 0) {
    void* army = *reinterpret_cast<void* const*>(static_cast<const char*>(character) + 0x180);
    if (army && IsDefenderArmy(army)) {
      constexpr uint32_t kCaptain = 6u;
      void** vt = *reinterpret_cast<void***>(character);
      void* sett = OwnSettlementUnder(character);
      if (sett &&
          *reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x168) == sett &&
          reinterpret_cast<uint32_t (*)(void*)>(vt[0x100 / 8])(character) == kCaptain) {
        GameFn<void (*)(void*)>(addr::kFnCharacterReleaseArmy)(character);
        GameFn<void (*)(void*)>(addr::kFnCharacterRetireCaptain)(character);
        mfmtw::qol::DiagLog("garrison", "garrison captain retired sett=%p army=%p", sett, army);
        return;
      }
    }
  }
  g_orig_character_settle(character);
}

bool IsResidentGarrison(void* army) {
  return mfmtw::qol::GetConfig().garrisons && army && IsDefenderArmy(army) &&
         *reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x168) != nullptr;
}

// An army arriving where only the garrison stands: the garrison steps aside into its own army, as
// it already does beside regular troops, and the newcomers join a fresh, empty main army.
void HookedArmyDoMerge(void* target, void* source) {
  void* sett = (source && source != target && ArmyUnitCount(source) > 0 && !IsDefenderArmy(source))
                   ? GarrisonOnlySettlement(target)
                   : nullptr;
  if (sett) {
    g_orig_detach_primary_army(sett);
    GameFn<void (*)(void*, void*)>(addr::kFnArmySetResidence)(target, sett);
    void* main_army = GameFn<void* (*)(void*)>(addr::kFnSettlementCreateGarrisonArmy)(sett);
    if (main_army) {
      mfmtw::qol::DiagLog("garrison", "army of %u enters sett=%p, garrison of %u kept apart",
                          ArmyUnitCount(source), sett, ArmyUnitCount(target));
      target = main_army;
    } else {
      GameFn<void (*)(void*, void*)>(addr::kFnSettlementSetArmy)(sett, target);
    }
  } else if (IsResidentGarrison(source) || IsResidentGarrison(target)) {
    // The engine merges armies after a battle without asking first. A garrison never joins a field
    // army, and regular units never end up inside a garrison.
    mfmtw::qol::DiagLog("garrison", "skipped merge target=%p source=%p", target, source);
    return;
  }
  g_orig_army_do_merge(target, source);
}

uint8_t HookedArmyMerge(void* target, void* source, uint32_t flag) {
  if (mfmtw::qol::GetConfig().garrisons) {
    DetachMixedGarrisonIfResident(source);
    void* res = target
                    ? *reinterpret_cast<void* const*>(static_cast<const char*>(target) + 0x168)
                    : nullptr;
    const bool target_is_reserve =
        res && *reinterpret_cast<void* const*>(static_cast<const char*>(res) + 0x68) != target &&
        IsDefenderArmy(target);
    if (IsDefenderArmy(source) || target_is_reserve) {
      mfmtw::qol::DiagLog("garrison", "rejected merge target=%p source=%p target_reserve=%d",
                          target, source, int(target_is_reserve));
      return 0u;
    }
  }
  return CheckIgnoringGarrison(target, [&] { return g_orig_army_merge(target, source, flag); });
}

uint8_t DispatchGuardedArmyMove(void* army, void* arg1, void* arg2,
                                ArmyMoveFn orig, const char* tag) {
  if (mfmtw::qol::GetConfig().garrisons && army) {
    DetachMixedGarrisonIfResident(army);
    if (IsDefenderArmy(army)) {
      mfmtw::qol::DiagLog("garrison", "rejected move (%s) defender_army=%p", tag, army);
      return 0u;
    }
  }
  return orig(army, arg1, arg2);
}

uint8_t HookedArmyMove1(void* army, void* arg1, void* arg2) {
  return DispatchGuardedArmyMove(army, arg1, arg2, g_orig_army_move1, "move1");
}

uint8_t HookedArmyMove2(void* army, void* arg1, void* arg2) {
  return DispatchGuardedArmyMove(army, arg1, arg2, g_orig_army_move2, "move2");
}

uint8_t HookedArmyMove3(void* army, void* arg1, void* arg2) {
  return DispatchGuardedArmyMove(army, arg1, arg2, g_orig_army_move3, "move3");
}

uint8_t HookedArmyMove4(void* army, void* arg1, void* arg2) {
  return DispatchGuardedArmyMove(army, arg1, arg2, g_orig_army_move4, "move4");
}

uint8_t HookedIsLogLevelEnabled(void* logger, uint32_t level) {
  if (!logger) return 0;
  if (level >= 0xfa0u && g_m2tw_always_logged.load(std::memory_order_relaxed) < 150u) {
    return 1;
  }
  if (level >= 0x600u && level < 0xfa0u &&
      g_m2tw_err_logged.load(std::memory_order_relaxed) < 2000u) {
    return 1;
  }
  if (level >= 0x4b0u && level < 0x600u &&
      g_m2tw_warn_logged.load(std::memory_order_relaxed) < 500u) {
    return 1;
  }
  const auto* base = reinterpret_cast<const uint8_t*>(logger);
  if (base[0x10] != 0) return 0;
  const auto* inner = *reinterpret_cast<const uint8_t* const*>(logger);
  if (!inner) return 0;
  const uint32_t threshold = *reinterpret_cast<const uint32_t*>(inner + 0x48);
  return threshold <= level ? 1 : 0;
}

void HookedLogStreamDtor(void* stream) {
  if (stream) {
    const auto* s = reinterpret_cast<const uint8_t*>(stream);
    const void* oss = *reinterpret_cast<void* const*>(s);
    if (oss) {
      const uint32_t level = *reinterpret_cast<const uint32_t*>(s + 0x10);
      const char* file = *reinterpret_cast<const char* const*>(s + 0x18);
      const int32_t line = *reinterpret_cast<const int32_t*>(s + 0x20);
      const bool is_always = (level >= 0xfa0u);
      const bool is_err = (level >= 0x600u && level < 0xfa0u);
      const auto* sb = reinterpret_cast<const uint8_t*>(oss) + 8;
      const uint32_t mode = *reinterpret_cast<const uint32_t*>(sb + 0x60);
      if ((mode & 0x10u) != 0) {
        const char* pbase = *reinterpret_cast<const char* const*>(sb + 0x28);
        const char* pptr = *reinterpret_cast<const char* const*>(sb + 0x30);
        const char* hm = *reinterpret_cast<const char* const*>(sb + 0x58);
        const char* pend = (hm > pptr) ? hm : pptr;
        if (pbase && pend && pend > pbase) {
          size_t len = static_cast<size_t>(pend - pbase);
          while (len > 0 && (pbase[len - 1] == '\n' || pbase[len - 1] == '\r')) {
            --len;
          }
          if (len > 2048u) len = 2048u;
          const uint64_t site_key =
              reinterpret_cast<uintptr_t>(file) ^
              (static_cast<uint64_t>(static_cast<uint32_t>(line)) * 0x9e3779b97f4a7c15ULL);
          uint32_t site_count = 0;
          {
            std::lock_guard<std::mutex> lock(g_m2tw_log_site_mu);
            site_count = ++g_m2tw_log_site_counts[site_key];
          }
          constexpr uint32_t kMaxPerSiteLogs = 20u;
          if (site_count <= kMaxPerSiteLogs) {
            const bool is_missing_warn =
                !is_always && !is_err && len >= 11u &&
                std::memcmp(pbase + len - 11u, " is missing", 11u) == 0;
            std::atomic<uint32_t>& counter =
                is_always ? g_m2tw_always_logged
                          : (is_err ? g_m2tw_err_logged
                                    : (is_missing_warn ? g_m2tw_missing_logged : g_m2tw_warn_logged));
            const uint32_t limit =
                is_always ? 150u : (is_err ? 2000u : (is_missing_warn ? 40u : 500u));
            const char* tag = is_always ? "always" : (is_err ? "err" : "warn");
            if (counter.load(std::memory_order_relaxed) < limit) {
              const uint32_t n = counter.fetch_add(1, std::memory_order_relaxed);
              if (n < limit) {
                const char* fname = file ? file : "?";
                std::fprintf(stderr,
                             "[ironcrown-feral][m2tw-%s 0x%x %s:%d] %.*s%s\n",
                             tag,
                             level,
                             fname,
                             line,
                             static_cast<int>(len),
                             pbase,
                             (site_count == kMaxPerSiteLogs) ? " [suppressed further repeats]" : "");
                std::fflush(stderr);
              }
            }
          }
        }
      }
    }
  }
  if (g_orig_log_stream_dtor) {
    g_orig_log_stream_dtor(stream);
  }
}

void HookedFatalError(int32_t code) {
  std::fprintf(stderr, "[ironcrown-feral][fatal-error] FatalError(code=%d / 0x%x)\n",
               code, static_cast<uint32_t>(code));
  void* frames[32];
  const int n = backtrace(frames, 32);
  const uintptr_t slide = MainSlide();
  for (int i = 0; i < n; ++i) {
    const uintptr_t addr = reinterpret_cast<uintptr_t>(frames[i]);
    const uintptr_t unslid = (addr >= slide) ? (addr - slide) : addr;
    Dl_info info{};
    if (dladdr(frames[i], &info) && info.dli_sname) {
      std::fprintf(stderr, "  #%02d unslid=0x%llx (%s + 0x%llx)\n",
                   i,
                   static_cast<unsigned long long>(unslid),
                   info.dli_sname,
                   static_cast<unsigned long long>(
                       reinterpret_cast<uintptr_t>(frames[i]) -
                       reinterpret_cast<uintptr_t>(info.dli_saddr)));
    } else {
      std::fprintf(stderr, "  #%02d unslid=0x%llx (%s)\n",
                   i,
                   static_cast<unsigned long long>(unslid),
                   (info.dli_fname ? info.dli_fname : "?"));
    }
  }
  std::fflush(stderr);
  if (g_orig_fatal_error) {
    g_orig_fatal_error(code);
  }
}

int32_t HookedDozeMessageBoxA(void* hwnd, const char* text, const char* caption, uint32_t type) {
  std::fprintf(stderr,
               "[ironcrown-feral][msgbox type=0x%x] caption=\"%s\" text=\"%s\"\n",
               type,
               caption ? caption : "",
               text ? text : "");
  std::fflush(stderr);
  // The fatal-error box opens behind the Metal window: the game just shows a beach ball until it is
  // force-quit. The error is already logged (above + [fatal-error] backtrace), so exit right away.
  if (text && std::strstr(text, "suffered a fatal error") != nullptr) {
    std::fprintf(stderr, "[ironcrown-feral] fatal error box suppressed; exiting instead of hanging\n");
    std::fflush(stderr);
    std::_Exit(3);
  }
  if (g_orig_doze_msgbox) {
    return g_orig_doze_msgbox(hwnd, text, caption, type);
  }
  return 0;
}

uint32_t HookedGetAvailableTextureMem() {
  uint32_t avail = g_orig_get_avail_tex_mem ? g_orig_get_avail_tex_mem() : 0u;
  if (!g_vram_logged.exchange(true, std::memory_order_relaxed)) {
    std::fprintf(stderr, "[ironcrown-feral] GetAvailableTextureMem() -> %u (0x%x)\n",
                 avail, avail);
    if (avail < 0x10000000u) {
      std::fprintf(stderr,
                   "[ironcrown-feral] clamping low reported VRAM %u -> 0x7FFF0000\n",
                   avail);
    }
    std::fflush(stderr);
  }
  if (avail < 0x10000000u) {
    return 0x7FFF0000u;
  }
  return avail;
}

bool CreateFallbackD3dTexture(void* device, bool is_cube, void** out_tex) {
  if (!out_tex) return false;
  *out_tex = nullptr;
  if (!device) {
    device = *GamePtr<void*>(addr::kD3dDevicePtr);
  }
  if (!device) {
    if (void** gfx_glob = GamePtr<void*>(addr::kGfxDeviceGlobalPtr)) {
      if (*gfx_glob) {
        void* inner = *reinterpret_cast<void* const*>(
            static_cast<const uint8_t*>(*gfx_glob) + 0x20C0u);
        if (inner) {
          device = *reinterpret_cast<void* const*>(inner);
        }
      }
    }
  }
  if (!device) return false;
  void** vt = *reinterpret_cast<void***>(device);
  if (!vt) return false;
  constexpr uint32_t kFmtA8R8G8B8 = 21u;
  constexpr uint32_t kPoolManaged = 1u;
  int32_t hr = -1;
  if (is_cube) {
    using CreateCubeTextureFn = int32_t (*)(void* dev, uint32_t edge, uint32_t levels,
                                            uint32_t usage, uint32_t fmt, uint32_t pool,
                                            void** out, void* shared);
    auto create_cube = reinterpret_cast<CreateCubeTextureFn>(vt[0xC8u / sizeof(void*)]);
    if (!create_cube) return false;
    hr = create_cube(device, 1u, 1u, 0u, kFmtA8R8G8B8, kPoolManaged, out_tex, nullptr);
  } else {
    using CreateTextureFn = int32_t (*)(void* dev, uint32_t w, uint32_t h, uint32_t levels,
                                        uint32_t usage, uint32_t fmt, uint32_t pool,
                                        void** out, void* shared);
    auto create_tex = reinterpret_cast<CreateTextureFn>(vt[0xB8u / sizeof(void*)]);
    if (!create_tex) return false;
    hr = create_tex(device, 1u, 1u, 1u, 0u, kFmtA8R8G8B8, kPoolManaged, out_tex, nullptr);
  }
  return hr >= 0 && *out_tex != nullptr;
}

int32_t HookedD3dxCreateTexFromMemEx(void* device, const void* src_data, uint32_t src_data_size,
                                     uint32_t width, uint32_t height, uint32_t mip_levels,
                                     uint32_t usage, uint32_t format, uint32_t pool,
                                     uint32_t filter, uint32_t mip_filter, uint32_t color_key,
                                     void* src_info, void* palette, void** out_texture) {
  int32_t hr = -1;
  if (src_data && src_data_size >= 128u) {
    const auto* b = reinterpret_cast<const uint8_t*>(src_data);
    if (b[0] == 'D' && b[1] == 'D' && b[2] == 'S' && b[3] == ' ') {
      uint32_t dw_size = 0;
      uint32_t dw_flags = 0;
      uint32_t pf_flags = 0;
      std::memcpy(&dw_size, b + 4, 4);
      std::memcpy(&dw_flags, b + 8, 4);
      std::memcpy(&pf_flags, b + 80, 4);
      const bool bad_hdr = (dw_size != 124u || (dw_flags & 0x1006u) != 0x1006u);
      const bool has_fourcc = (pf_flags & 0x4u) != 0u;
      const bool is_dxt2 =
          has_fourcc && b[84] == 'D' && b[85] == 'X' && b[86] == 'T' && b[87] == '2';
      const bool is_dxt4 =
          has_fourcc && b[84] == 'D' && b[85] == 'X' && b[86] == 'T' && b[87] == '4';
      if (bad_hdr || is_dxt2 || is_dxt4) {
        std::vector<uint8_t> patched(b, b + src_data_size);
        if (bad_hdr) {
          const uint32_t fixed_size = 124u;
          const uint32_t fixed_flags = dw_flags | 0x1007u;
          std::memcpy(patched.data() + 4, &fixed_size, 4);
          std::memcpy(patched.data() + 8, &fixed_flags, 4);
        }
        if (is_dxt2) {
          patched[87] = '3';
        } else if (is_dxt4) {
          patched[87] = '5';
        }
        if (g_dds_fix_logged.fetch_add(1, std::memory_order_relaxed) < 20u) {
          std::fprintf(stderr,
                       "[ironcrown-feral][dds-fix] patched DDS dwSize=%u->124 dwFlags=0x%x%s (bytes=%u)\n",
                       dw_size, dw_flags,
                       is_dxt4 ? " DXT4->DXT5" : (is_dxt2 ? " DXT2->DXT3" : ""),
                       src_data_size);
          std::fflush(stderr);
        }
        hr = g_orig_d3dx_create_tex(device, patched.data(), src_data_size, width, height,
                                    mip_levels, usage, format, pool, filter, mip_filter,
                                    color_key, src_info, palette, out_texture);
        if (hr >= 0) return hr;
      }
    }
  }
  if (hr < 0) {
    hr = g_orig_d3dx_create_tex(device, src_data, src_data_size, width, height, mip_levels, usage,
                                format, pool, filter, mip_filter, color_key, src_info, palette,
                                out_texture);
  }
  if (hr < 0 && out_texture != nullptr) {
    void* fb = nullptr;
    if (CreateFallbackD3dTexture(device, false, &fb)) {
      *out_texture = fb;
      ironstats::Record(ironstats::TextureRecovered);
      if (g_dds_fb_logged.fetch_add(1, std::memory_order_relaxed) < 40u) {
        std::fprintf(stderr,
                     "[ironcrown-feral][dds-fallback] D3DXCreateTextureFromFileInMemoryEx failed "
                     "(hr=0x%x bytes=%u); substituted 1x1 texture\n",
                     static_cast<uint32_t>(hr), src_data_size);
        std::fflush(stderr);
      }
      return 0;
    }
  }
  return hr;
}

int32_t HookedD3dxCreateCubeTexFromMem(void* device, const void* src_data, uint32_t src_data_size,
                                       void** out_cube) {
  const int32_t hr = g_orig_d3dx_create_cube_tex(device, src_data, src_data_size, out_cube);
  if (hr < 0 && out_cube != nullptr) {
    void* fb = nullptr;
    if (CreateFallbackD3dTexture(device, true, &fb)) {
      *out_cube = fb;
      ironstats::Record(ironstats::TextureRecovered);
      if (g_cube_fb_logged.fetch_add(1, std::memory_order_relaxed) < 40u) {
        std::fprintf(stderr,
                     "[ironcrown-feral][dds-fallback] D3DXCreateCubeTextureFromFileInMemory failed "
                     "(hr=0x%x bytes=%u); substituted 1x1 cube texture\n",
                     static_cast<uint32_t>(hr), src_data_size);
        std::fflush(stderr);
      }
      return 0;
    }
  }
  return hr;
}

void* HookedGfxTexGetSurfaceLevel(void* out_ref, void* tex_wrapper, uint32_t level) {
  if (!tex_wrapper ||
      *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(tex_wrapper) + 0x80u) ==
          nullptr) {
    if (out_ref) {
      *reinterpret_cast<void**>(out_ref) = nullptr;
    }
    return out_ref;
  }
  return g_orig_gfx_tex_get_surface_level(out_ref, tex_wrapper, level);
}

int32_t HookedLoadSingleTexture(void* entry, uint32_t mip_bias, uint8_t flag) {
  const int32_t rc = g_orig_load_single_texture(entry, mip_bias, flag);
  if (rc != 0 || !entry) return rc;

  auto* e = reinterpret_cast<uint8_t*>(entry);
  void* text_id = *reinterpret_cast<void* const*>(e);
  const char* path = "<procedural>";
  if (text_id) {
    if (const char* resolved = GameFn<TextIdToPathFn>(addr::kFnTextIdToPath)(text_id)) {
      path = resolved;
    }
  }
  if (g_tex_fallback_logged.fetch_add(1, std::memory_order_relaxed) < 100u) {
    std::fprintf(stderr,
                 "[ironcrown-feral][tex-fallback] load failed (mip=%u flag=%u) path='%s'\n",
                 mip_bias, static_cast<unsigned>(flag), path);
    std::fflush(stderr);
  }
  if (text_id != nullptr && *reinterpret_cast<void* const*>(e + 0x10) == nullptr) {
    void* tex = GameFn<CreateManagedTextureFn>(addr::kFnCreateManagedTexture)(1u, 1u, 5u, 0u, 1u);
    if (tex != nullptr) {
      *reinterpret_cast<void**>(e + 0x10) = tex;
      const uint32_t fmt = GameFn<GetTextureFormatFn>(addr::kFnGetTextureFormat)(tex);
      *reinterpret_cast<uint32_t*>(e + 0x28) = fmt;
      *reinterpret_cast<uint32_t*>(e + 0x30) = 1u;
      *reinterpret_cast<uint32_t*>(e + 0x34) = 1u;
      if (mip_bias == 0u) {
        *reinterpret_cast<uint32_t*>(e + 0x40) = fmt;
        *reinterpret_cast<uint32_t*>(e + 0x44) = 1u;
        *reinterpret_cast<uint32_t*>(e + 0x48) = 1u;
      }
      e[0x21] = 1u;
      return 1;
    }
  }
  return rc;
}

void* HookedDozeFopen(const char* path, const char* mode) {
  void* df = g_orig_doze_fopen(path, mode);
  if (df != nullptr) {
    // On macOS libc fopen() succeeds on directories while Windows returns NULL; reject directories
    // so callers like Gfx::TextureManager::LoadPendingTextures skip empty paths instead of throwing.
    FILE* libc_fp = *reinterpret_cast<FILE* const*>(df);
    if (libc_fp != nullptr) {
      const int fd = fileno(libc_fp);
      struct stat st{};
      if (fd >= 0 && fstat(fd, &st) == 0 && S_ISDIR(st.st_mode)) {
        GameFn<DozeFcloseFn>(addr::kFnDozeFclose)(df);
        if (g_dir_fopen_logged.fetch_add(1, std::memory_order_relaxed) < 40u) {
          std::fprintf(stderr,
                       "[ironcrown-feral][io] rejected directory fopen('%s', '%s') caller=0x%llx\n",
                       path ? path : "<null>", mode ? mode : "<null>",
                       static_cast<unsigned long long>(
                           reinterpret_cast<uintptr_t>(__builtin_return_address(0)) - MainSlide()));
          std::fflush(stderr);
        }
        return nullptr;
      }
    }
  }
  return df;
}

void HookedGfxLoadPendingTextures(void* gfx_dev) {
  const uint64_t prev = g_tls_gfx_tex_caller_va;
  const uintptr_t ret = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
  g_tls_gfx_tex_caller_va = static_cast<uint64_t>(ret - MainSlide());
  g_orig_gfx_load_pending_textures(gfx_dev);
  g_tls_gfx_tex_caller_va = prev;
}

void HookedFormatCoreException(void* ex, char* buf) {
  if (g_orig_format_core_exception) {
    g_orig_format_core_exception(ex, buf);
  }
  if (buf && buf[0]) {
    std::fprintf(stderr, "[ironcrown-feral][core-exception] %s\n", buf);
    std::fflush(stderr);
  }
}

int32_t HookedGameMain(void* a, void* b) {
  OnGameMainEnter();
  WatchdogScope watchdog;
  try {
    return g_orig_game_main(a, b);
  } catch (const std::exception& e) {
    ironstats::Record(ironstats::Exceptions);
    std::fprintf(stderr, "[ironcrown-feral][std-exception] %s\n", e.what());
    std::fflush(stderr);
    throw;
  } catch (...) {
    ironstats::Record(ironstats::Exceptions);
    std::fprintf(stderr,
                 "[ironcrown-feral][uncaught-exception] non-std::exception escaping GameMain\n");
    std::fflush(stderr);
    throw;
  }
}

void HookedTeardownCleanupHelper(void* self) {
  if (!self) {
    std::fprintf(stderr,
                 "[ironcrown-feral] guarded NULL teardown in 0x1000ade80 (early DB init failure)\n");
    std::fflush(stderr);
    return;
  }
  g_orig_teardown_cleanup(self);
}

int32_t HookedVfsXmlBuilderParse(void* builder, void* nfile) {
  const int32_t rc = g_orig_vfs_xml_parse(builder, nfile);
  static uint32_t calls = 0;
  ++calls;
  if (calls <= 8u) {
    std::fprintf(stderr,
                 "[ironcrown-feral] vfs: CFeralVFSXMLBuilder::Parse(#%u) rc=%d (has_mod=%u io.file_first=%u features.mod='%s')\n",
                 calls,
                 rc,
                 static_cast<unsigned>(*GamePtr<uint8_t>(addr::kHasModFlag)),
                 static_cast<unsigned>(*GamePtr<uint8_t>(addr::kIoFileFirstFlag)),
                 ReadGameLibcxxString(addr::kFeaturesModStr).c_str());
  }
  return rc;
}

// ============================================================================
// CAMPAIGN_MAP_HUD Garrison Tab & Read-Only Card Locking
// ============================================================================

struct SavedCardFlags {
  uint8_t bit0_3b = 1;
  uint8_t byte_125 = 1;
  uint8_t byte_126 = 1;
};

std::map<void*, SavedCardFlags> g_locked_garrison_cards;

bool IsUnitCardWidget(void* card) {
  return card != nullptr &&
         *reinterpret_cast<const uint64_t*>(card) == GameAddr(addr::kVtUiUnitCard);
}

bool IsGarrisonUnitCard(void* card) {
  if (IsBattleCameraActive()) return false;
  if (!mfmtw::qol::GetConfig().garrisons || !IsUnitCardWidget(card)) return false;
  void* uref = static_cast<char*>(card) + 0x458;
  if (!GameFn<uint8_t (*)(void*)>(addr::kFnUnitRefValid)(uref)) return false;
  void* unit = GameFn<void* (*)(void*)>(addr::kFnUnitRefGet)(uref);
  return unit != nullptr && IsGarrisonUnit(unit);
}

void LockGarrisonCard(void* card) {
  if (!IsUnitCardWidget(card)) return;
  auto* c = static_cast<char*>(card);
  if (!g_locked_garrison_cards.contains(card)) {
    const uint8_t cur_bit0 = (*reinterpret_cast<const uint8_t*>(c + 0x3B)) & 0x01u;
    const uint8_t cur125 = *reinterpret_cast<const uint8_t*>(c + 0x125);
    const uint8_t cur126 = *reinterpret_cast<const uint8_t*>(c + 0x126);
    g_locked_garrison_cards[card] = {cur_bit0, cur125, cur126 ? cur126 : uint8_t{1}};
  }
  // Clear draggable (bit 0), dragging (bit 1), and LMB-press-tracking (bit 10) flags.
  *reinterpret_cast<uint16_t*>(c + 0x3B) &= static_cast<uint16_t>(~0x0403u);
  *reinterpret_cast<uint8_t*>(c + 0x124) = 0u;
  *reinterpret_cast<uint8_t*>(c + 0x125) = 0u;
  *reinterpret_cast<uint8_t*>(c + 0x126) = 0u;
}

void HookedUiUnitCardUpdate(void* card) {
  g_orig_ui_unit_card_update(card);
  SyncGarrisonCardLock(card);
}

uint8_t HookedUiUnitCardOnMouseEvent(void* card, const int32_t* event_type, void* pos,
                                      uint32_t mods) {
  static void* g_battle_multiselect_card = nullptr;
  const auto& cfg = mfmtw::qol::GetConfig();

  if (!IsBattleCameraActive()) {
    g_battle_multiselect_card = nullptr;
    if (IsUnitCardWidget(card)) {
      SyncGarrisonCardLock(card);
      if (IsGarrisonUnitCard(card)) {
        LockGarrisonCard(card);
        // Consume LMB double-click (1), LMB down (2), and LMB up (3) ONLY when the
        // widget is visible and HitTest(pos) confirms the pointer is over this card;
        // otherwise let UI_WIDGET::OnMouseEvent run so hover-out clears and clicks
        // reach tabs, armies, settlements, and the map.
        const uint8_t flags_3b =
            *reinterpret_cast<const uint8_t*>(static_cast<const char*>(card) + 0x3B);
        void** vt = *reinterpret_cast<void***>(card);
        const bool visible = (flags_3b & 0x08u) != 0u;
        const bool hit = visible && pos != nullptr && vt != nullptr &&
            reinterpret_cast<uint8_t (*)(void*, void*)>(vt[0x168 / 8])(card, pos) != 0u;
        if (hit && event_type &&
            (*event_type == 1 || *event_type == 2 || *event_type == 3)) {
          return 1u;
        }
      }
    }
    return g_orig_ui_unit_card_on_mouse_event(card, event_type, pos, mods);
  }

  if (cfg.cmd_drag && IsUnitCardWidget(card)) {
    const auto raw = GetRawInputSnapshot();
    const bool multi_select_mod = cfg.drag_rotate_option ? raw.ctrl : raw.opt;
    auto* c = static_cast<char*>(card);
    const uint16_t flags_3b = *reinterpret_cast<const uint16_t*>(c + 0x3B);

    if (event_type && *event_type == 2) {
      if (multi_select_mod) {
        const bool visible = (flags_3b & 0x08u) != 0u;
        void** vt = *reinterpret_cast<void***>(card);
        const bool hit = visible && pos != nullptr && vt != nullptr &&
            reinterpret_cast<uint8_t (*)(void*, void*)>(vt[0x168 / 8])(card, pos) != 0u;
        if (hit) {
          g_battle_multiselect_card = card;
        }
      } else {
        g_battle_multiselect_card = nullptr;
      }
    }

    const bool suppress_drag =
        (multi_select_mod || g_battle_multiselect_card == card) && ((flags_3b & 0x02u) == 0u);
    if (suppress_drag) {
      const bool was_draggable = (flags_3b & 0x01u) != 0u;
      *reinterpret_cast<uint8_t*>(c + 0x3B) &= static_cast<uint8_t>(~0x01u);
      const uint8_t handled = g_orig_ui_unit_card_on_mouse_event(card, event_type, pos, mods);
      if (was_draggable) {
        *reinterpret_cast<uint8_t*>(c + 0x3B) |= 0x01u;
      }
      if ((event_type && *event_type == 3) ||
          ((*reinterpret_cast<const uint16_t*>(c + 0x3B) & 0x0400u) == 0u)) {
        if (g_battle_multiselect_card == card) {
          g_battle_multiselect_card = nullptr;
        }
      }
      return handled;
    }

    if (event_type && *event_type == 3) {
      g_battle_multiselect_card = nullptr;
    }
  }
  return g_orig_ui_unit_card_on_mouse_event(card, event_type, pos, mods);
}

void HookedUiUnitCardOnDragStart(void* card) {
  SyncGarrisonCardLock(card);
  if (IsGarrisonUnitCard(card)) {
    LockGarrisonCard(card);
    return;
  }
  g_orig_ui_unit_card_on_drag_start(card);
}

void UnlockGarrisonCard(void* card) {
  const auto it = g_locked_garrison_cards.find(card);
  if (it == g_locked_garrison_cards.end()) return;
  if (IsUnitCardWidget(card)) {
    auto* c = static_cast<char*>(card);
    if (it->second.bit0_3b) {
      *reinterpret_cast<uint8_t*>(c + 0x3B) |= 0x01u;
    } else {
      *reinterpret_cast<uint8_t*>(c + 0x3B) &= static_cast<uint8_t>(~0x01u);
    }
    *reinterpret_cast<uint8_t*>(c + 0x125) = it->second.byte_125;
    *reinterpret_cast<uint8_t*>(c + 0x126) = it->second.byte_126;
  }
  g_locked_garrison_cards.erase(it);
}

void UnlockAllGarrisonCards() {
  for (const auto& [card, saved] : g_locked_garrison_cards) {
    if (IsUnitCardWidget(card)) {
      auto* c = static_cast<char*>(card);
      if (saved.bit0_3b) {
        *reinterpret_cast<uint8_t*>(c + 0x3B) |= 0x01u;
      } else {
        *reinterpret_cast<uint8_t*>(c + 0x3B) &= static_cast<uint8_t>(~0x01u);
      }
      *reinterpret_cast<uint8_t*>(c + 0x125) = saved.byte_125;
      *reinterpret_cast<uint8_t*>(c + 0x126) = saved.byte_126;
    }
  }
  g_locked_garrison_cards.clear();
}

void LockCardsInList(void* card_list) {
  if (!card_list) return;
  auto** children = *reinterpret_cast<void** const*>(static_cast<const char*>(card_list) + 0x68);
  const uint32_t count = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(card_list) + 0x74), 256u);
  for (uint32_t i = 0; children && i < count; ++i) {
    if (children[i]) LockGarrisonCard(children[i]);
  }
}

void* SettlementFromTrackedRef(const void* ref) {
  if (!ref) return nullptr;
  if (!GameFn<uint8_t (*)(const void*)>(addr::kFnSettlementRefValid)(ref)) return nullptr;
  return GameFn<void* (*)(const void*)>(addr::kFnSettlementRefGet)(ref);
}

bool UsesGarrison(void* sett) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!sett || !cfg.garrisons) return false;
  EnsureGarrisonDataLoaded();
  if (!g_db.loaded) return false;
  void* owner = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x270);
  return owner != nullptr && (cfg.garrison_all || owner == LookupPlayerFaction());
}

void* SelectedHudSettlement(void* hud) {
  if (void* ui_mgr = *GamePtr<void*>(addr::kUiManagerPtr)) {
    if (void* live = GameFn<void* (*)(void*)>(addr::kFnUiMgrGetSelectedSettlement)(ui_mgr)) {
      return live;
    }
  }
  return hud ? SettlementFromTrackedRef(static_cast<const char*>(hud) + 0x360) : nullptr;
}

void EnableWidget(void* widget, bool enable) {
  if (!widget) return;
  void** vt = *reinterpret_cast<void***>(widget);
  if (!vt) return;
  reinterpret_cast<void (*)(void*, uint32_t)>(vt[0x100 / 8])(widget, enable ? 1u : 0u);
}

void RemoveCardFromList(void* card_list, void* card) {
  if (!card_list || !card) return;
  bool pooled = false;
  if (IsUnitCardWidget(card)) {
    void** vt = *reinterpret_cast<void***>(card);
    if (vt) pooled = reinterpret_cast<uint8_t (*)(void*)>(vt[0x190 / 8])(card) != 0;
  }
  if (pooled) {
    void** lvt = *reinterpret_cast<void***>(card_list);
    if (lvt) reinterpret_cast<void (*)(void*, void*)>(lvt[0x128 / 8])(card_list, card);
  } else if (void* wmgr = *GamePtr<void*>(addr::kUiWidgetMgrPtr)) {
    GameFn<void (*)(void*, void*)>(addr::kFnReleaseWidget)(wmgr, card);
  }
}

// Extra -> Group army cards. Reorders the cards of the player's own land army in the campaign army
// strip; mfmtw::garrison::GroupArmyCards holds the order. Only the widget list changes, never the
// army itself. Leaves the strip alone if any card is not what it expects.
void GroupPlayerArmyCards(void* hud, uint32_t tab_idx) {
  if (tab_idx != 0u || !hud || !mfmtw::qol::GetConfig().group_army_cards) return;
  auto at = [](void* base, size_t offset) { return static_cast<char*>(base) + offset; };
  void* card_list = *reinterpret_cast<void**>(at(hud, 0x300));
  if (!card_list) return;
  auto** children = *reinterpret_cast<void***>(at(card_list, 0x68));
  const uint32_t n = *reinterpret_cast<const uint32_t*>(at(card_list, 0x74));
  if (!children || n < 2u || n > 256u) return;

  void* player = LookupPlayerFaction();
  if (!player) return;
  auto unit_ref_valid = GameFn<uint8_t (*)(void*)>(addr::kFnUnitRefValid);
  auto unit_ref_get = GameFn<void* (*)(void*)>(addr::kFnUnitRefGet);
  auto unit_strength = GameFn<float (*)(void*)>(addr::kFnUnitStrength);

  void* army = nullptr;
  std::vector<uint32_t> slots;
  std::vector<mfmtw::garrison::ArmyCard> cards;
  for (uint32_t i = 0; i < n; ++i) {
    void* widget = children[i];
    if (!IsUnitCardWidget(widget)) continue;
    void* uref = at(widget, 0x458);
    if (!unit_ref_valid(uref)) return;
    void* unit = unit_ref_get(uref);
    if (!unit) return;
    void* unit_army = *reinterpret_cast<void**>(at(unit, 0x460));
    if (!unit_army || (army && unit_army != army)) return;
    army = unit_army;
    if (*reinterpret_cast<void**>(at(army, 0x70)) != player) return;
    void* edu = *reinterpret_cast<void**>(at(unit, 0x480));
    constexpr uint32_t kCategoryShip = 4u;
    if (!edu || *reinterpret_cast<const uint32_t*>(at(edu, 0x70)) == kCategoryShip) return;

    mfmtw::garrison::ArmyCard card;
    card.card = widget;
    card.strength = unit_strength(unit);
    if (!std::isfinite(card.strength)) return;
    if (void* character = *reinterpret_cast<void**>(at(unit, 0x718))) {
      void* record = *reinterpret_cast<void**>(at(character, 0xc0));
      const uint8_t flags = record ? *reinterpret_cast<const uint8_t*>(at(record, 0x78)) : 0u;
      card.rank = (flags & 1u)   ? mfmtw::garrison::CardRank::FactionLeader
                  : (flags & 2u) ? mfmtw::garrison::CardRank::FactionHeir
                                 : mfmtw::garrison::CardRank::General;
    } else if (unit == *reinterpret_cast<void**>(at(army, 0x130))) {
      card.rank = mfmtw::garrison::CardRank::General;
    } else {
      static std::map<std::string, mfmtw::garrison::UnitInfo> units;
      if (std::string edu_text;
          units.empty() && ReadGameDataText("export_descr_unit.txt", &edu_text)) {
        units = mfmtw::garrison::ParseUnits(edu_text);
      }
      const auto info = units.find(UnitTypeName(edu));
      if (info == units.end()) return;
      card.card_class = info->second.card_class;
      card.group = info->second.card_group;
      card.name = info->first;
    }
    slots.push_back(i);
    cards.push_back(std::move(card));
  }
  if (cards.size() < 2u) return;

  mfmtw::garrison::GroupArmyCards(&cards);
  bool changed = false;
  for (size_t i = 0; i < cards.size(); ++i) {
    void*& slot = children[slots[i]];
    changed = changed || slot != cards[i].card;
    slot = cards[i].card;
  }
  if (changed) GameFn<void (*)(void*)>(addr::kFnCampaignHudLayoutCards)(hud);
}

void StripGarrisonCardsFromHud(void* hud) {
  if (!hud || !mfmtw::qol::GetConfig().garrisons) return;
  void* card_list = *reinterpret_cast<void* const*>(static_cast<const char*>(hud) + 0x300);
  if (!card_list) return;

  void* player = mfmtw::qol::GetConfig().garrison_all ? nullptr : LookupPlayerFaction();
  auto unit_ref_valid = GameFn<uint8_t (*)(void*)>(addr::kFnUnitRefValid);
  auto unit_ref_get = GameFn<void* (*)(void*)>(addr::kFnUnitRefGet);
  bool removed = false;

  const uint32_t n = std::min<uint32_t>(
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(card_list) + 0x74), 256u);
  for (uint32_t i = n; i > 0; --i) {
    auto** children = *reinterpret_cast<void** const*>(static_cast<const char*>(card_list) + 0x68);
    if (!children) break;
    void* card = children[i - 1u];
    if (!IsUnitCardWidget(card)) continue;
    void* uref = static_cast<char*>(card) + 0x458;
    if (!unit_ref_valid(uref)) continue;
    void* unit = unit_ref_get(uref);
    if (!unit || !IsGarrisonUnit(unit)) continue;
    if (!mfmtw::qol::GetConfig().garrison_all) {
      void* army = *reinterpret_cast<void* const*>(static_cast<const char*>(unit) + 0x460);
      if (!army ||
          *reinterpret_cast<void* const*>(static_cast<const char*>(army) + 0x70) != player) {
        continue;
      }
    }
    RemoveCardFromList(card_list, card);
    removed = true;
  }

  if (removed) {
    GameFn<void (*)(void*)>(addr::kFnCampaignHudLayoutCards)(hud);
  }
}

void ShowGarrisonRoster(void* hud, void* sett) {
  if (!hud || !sett) return;
  EnsureGarrisonDataLoaded();

  void* owner = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x270);
  if (owner) SeparateExistingDefenders(sett, owner);
  if (owner && owner == LookupPlayerFaction()) {
    MusterGarrison(sett, owner, true);
  }

  const auto defenders = GarrisonUnits(sett);
  UnlockAllGarrisonCards();
  GameFn<void (*)(void*)>(addr::kFnCampaignHudClearCardList)(hud);

  void* ui_mgr = *GamePtr<void*>(addr::kUiManagerPtr);
  void* card_list = *reinterpret_cast<void* const*>(static_cast<const char*>(hud) + 0x300);
  if (!ui_mgr || !card_list) return;

  auto unit_ref_ctor = GameFn<void (*)(void*, void*)>(addr::kFnUnitRefCtor);
  auto acquire_card = GameFn<void* (*)(void*, int32_t)>(addr::kFnAcquireUnitCard);

  for (void* unit : defenders) {
    alignas(8) uint8_t unit_ref[0x20]{};
    unit_ref_ctor(unit_ref, unit);
    void* card = acquire_card(ui_mgr, 0);
    if (!card) break;

    void** vt = *reinterpret_cast<void***>(card);
    if (!vt) break;
    reinterpret_cast<void (*)(void*, void*, int32_t, int32_t, int32_t)>(vt[0x388 / 8])(
        card, unit_ref, 1, 1, 0);
    reinterpret_cast<void (*)(void*, int32_t)>(vt[0x2A0 / 8])(card, 1);
    reinterpret_cast<void (*)(void*, int32_t)>(vt[0xE0 / 8])(card, 1);
    EnableWidget(card, true);
    LockGarrisonCard(card);

    void** lvt = *reinterpret_cast<void***>(card_list);
    if (lvt) reinterpret_cast<void (*)(void*, void*)>(lvt[0xA8 / 8])(card_list, card);
  }

  *reinterpret_cast<uint32_t*>(static_cast<char*>(hud) + 0x2E8) = 3u;
  GameFn<void (*)(void*)>(addr::kFnCampaignHudLayoutCards)(hud);
  LockCardsInList(card_list);
  std::fprintf(stderr,
               "[ironcrown-feral] garrison: roster sett=%p defenders=%zu cards=%u\n",
               sett, defenders.size(),
               *reinterpret_cast<const uint32_t*>(static_cast<const char*>(card_list) + 0x74));
}

uint8_t HookedHudUpdateTabs(void* hud) {
  void* pre_sett = hud ? SettlementFromTrackedRef(static_cast<const char*>(hud) + 0x360) : nullptr;
  if (hud && (*reinterpret_cast<const uint32_t*>(static_cast<const char*>(hud) + 0x2E8) != 3u ||
              pre_sett == nullptr)) {
    UnlockAllGarrisonCards();
  }
  const uint8_t res = g_orig_hud_update_tabs(hud);
  if (!hud || !mfmtw::qol::GetConfig().garrisons) return res;

  void* sett = SettlementFromTrackedRef(static_cast<const char*>(hud) + 0x360);
  if (!UsesGarrison(sett)) {
    UnlockAllGarrisonCards();
    return res;
  }
  void* tab3 = *reinterpret_cast<void* const*>(static_cast<const char*>(hud) + 0x2E0);
  if (tab3) {
    EnableWidget(tab3, true);
    void** vt = *reinterpret_cast<void***>(tab3);
    auto ui_text = GameFn<const void* (*)(uint32_t)>(addr::kFnUiText);
    if (vt) {
      reinterpret_cast<void (*)(void*, const void*)>(vt[0x320 / 8])(tab3, ui_text(0x13u));
      reinterpret_cast<void (*)(void*, const void*, int32_t)>(vt[0x2E0 / 8])(
          tab3, ui_text(0x8Fu), 0);
    }
  }
  return res;
}

void HookedHudOnWidgetEvent(void* hud, void* widget, uint32_t event_type) {
  const bool garrison_click =
      hud && mfmtw::qol::GetConfig().garrisons && widget && event_type == 1u &&
      widget == *reinterpret_cast<void* const*>(static_cast<const char*>(hud) + 0x2E0);
  if (garrison_click) {
    void* sett = SelectedHudSettlement(hud);
    if (UsesGarrison(sett)) {
      if (void* tab_group = *reinterpret_cast<void* const*>(static_cast<const char*>(hud) + 0x2C0)) {
        void** vt = *reinterpret_cast<void***>(tab_group);
        if (vt) reinterpret_cast<void (*)(void*, int32_t)>(vt[0x348 / 8])(tab_group, 3);
      }
      ShowGarrisonRoster(hud, sett);
      return;
    }
  }
  UnlockAllGarrisonCards();
  g_orig_hud_on_widget_event(hud, widget, event_type);
}

void HookedHudPerFrameSync(void* hud, void* fort_ref, uint8_t force,
                           addr::TrackedRef32 char_ref, addr::TrackedRef32 sett_ref) {
  if (hud && mfmtw::qol::GetConfig().garrisons &&
      *reinterpret_cast<const uint32_t*>(static_cast<const char*>(hud) + 0x2E8) == 3u) {
    void* sett = SettlementFromTrackedRef(&sett_ref);
    void* prev_sett = SettlementFromTrackedRef(static_cast<const char*>(hud) + 0x360);
    if (sett != nullptr && sett == prev_sett && UsesGarrison(sett)) {
      void* card_list = *reinterpret_cast<void* const*>(static_cast<const char*>(hud) + 0x300);
      const uint32_t shown = card_list
          ? *reinterpret_cast<const uint32_t*>(static_cast<const char*>(card_list) + 0x74)
          : 0u;
      const auto defenders = GarrisonUnits(sett);
      if (force != 0 || defenders.size() != shown) {
        ShowGarrisonRoster(hud, sett);
      } else {
        LockCardsInList(card_list);
      }
      return;
    }
  }
  UnlockAllGarrisonCards();
  g_orig_hud_per_frame_sync(hud, fort_ref, force, char_ref, sett_ref);
}

void HookedHudBuildForChar(void* hud, uint32_t tab_idx, addr::TrackedRef32 char_ref) {
  UnlockAllGarrisonCards();
  g_orig_hud_build_char(hud, tab_idx, char_ref);
  if (hud && mfmtw::qol::GetConfig().garrisons && tab_idx == 0u) {
    StripGarrisonCardsFromHud(hud);
  }
  GroupPlayerArmyCards(hud, tab_idx);
}

void HookedHudBuildForSett(void* hud, uint32_t tab_idx, addr::TrackedRef32 sett_ref) {
  if (hud && mfmtw::qol::GetConfig().garrisons && tab_idx == 3u) {
    void* sett = SettlementFromTrackedRef(&sett_ref);
    if (UsesGarrison(sett)) {
      ShowGarrisonRoster(hud, sett);
      return;
    }
  }
  UnlockAllGarrisonCards();
  if (!hud || !mfmtw::qol::GetConfig().garrisons || tab_idx != 0u) {
    g_orig_hud_build_sett(hud, tab_idx, sett_ref);
    GroupPlayerArmyCards(hud, tab_idx);
    return;
  }

  void* sett = SettlementFromTrackedRef(&sett_ref);
  std::set<void*> defender_set;
  if (UsesGarrison(sett)) {
    void* owner = *reinterpret_cast<void* const*>(static_cast<const char*>(sett) + 0x270);
    if (owner) SeparateExistingDefenders(sett, owner);
    if (owner && owner == LookupPlayerFaction()) {
      MusterGarrison(sett, owner, /*initial_only=*/true);
    }
    for (void* u : GarrisonUnits(sett)) defender_set.insert(u);
  }
  g_orig_hud_build_sett(hud, tab_idx, sett_ref);

  if (!defender_set.empty()) {
    void* card_list = *reinterpret_cast<void* const*>(static_cast<const char*>(hud) + 0x300);
    if (card_list) {
      auto unit_ref_get = GameFn<void* (*)(void*)>(addr::kFnUnitRefGet);
      const uint32_t n = std::min<uint32_t>(
          *reinterpret_cast<const uint32_t*>(static_cast<const char*>(card_list) + 0x74), 256u);
      bool removed = false;
      for (uint32_t i = n; i > 0; --i) {
        auto** children = *reinterpret_cast<void** const*>(static_cast<const char*>(card_list) + 0x68);
        if (!children) break;
        void* card = children[i - 1u];
        if (!IsUnitCardWidget(card)) continue;
        void* u = unit_ref_get(static_cast<char*>(card) + 0x458);
        if (defender_set.contains(u)) {
          RemoveCardFromList(card_list, card);
          removed = true;
        }
      }
      if (removed) {
        GameFn<void (*)(void*)>(addr::kFnCampaignHudLayoutCards)(hud);
      }
    }
  }
  GroupPlayerArmyCards(hud, tab_idx);
}

void HookedHudBuildForFort(void* hud, void* fort_ref, uint32_t tab_idx) {
  UnlockAllGarrisonCards();
  g_orig_hud_build_fort(hud, fort_ref, tab_idx);
  if (hud && mfmtw::qol::GetConfig().garrisons && tab_idx == 0u) {
    StripGarrisonCardsFromHud(hud);
  }
  GroupPlayerArmyCards(hud, tab_idx);
}

}  // namespace

extern "C" {
uintptr_t g_mfmtw_ret_gfx_tex_2d_ok = 0;
uintptr_t g_mfmtw_ret_gfx_tex_cube_ok = 0;
uintptr_t g_mfmtw_ret_gfx_tex_skip = 0;

__attribute__((used)) uint8_t MfmtwEnsureGfxTexFallback(uint8_t* tex_wrapper, const uint8_t* std_str,
                                                     uint32_t tex_type, uint32_t flags,
                                                     uint32_t w, uint32_t h) {
  const char* name = "<null>";
  if (std_str) {
    if ((std_str[0] & 1u) != 0u) {
      const char* p = *reinterpret_cast<const char* const*>(std_str + 0x10u);
      name = p ? p : "<null>";
    } else {
      name = reinterpret_cast<const char*>(std_str + 1u);
    }
  }
  void* fb = nullptr;
  const bool created =
      tex_wrapper != nullptr && CreateFallbackD3dTexture(nullptr, tex_type == 3u, &fb);
  if (created) {
    *reinterpret_cast<void**>(tex_wrapper + 0x80u) = fb;
  }
  ironstats::Record(created ? ironstats::TextureRecovered : ironstats::TextureSkipped);
  if (g_gfx_tex_fail_logged.fetch_add(1, std::memory_order_relaxed) < 60u) {
    std::fprintf(stderr,
                 "[ironcrown-feral][gfx-tex] load failed name='%s' type=%u flags=0x%x "
                 "size=%ux%u caller=0x%llx; %s instead of FatalError 361\n",
                 name, tex_type, flags, w, h,
                 static_cast<unsigned long long>(g_tls_gfx_tex_caller_va),
                 created ? "created 1x1 fallback texture" : "skipping");
    std::fflush(stderr);
  }
  return created ? 1u : 0u;
}

// Replaces 0x1018b33d2..0x1018b33e5 (19B) inside 0x1018b2c40 (stack is 16-byte aligned).
// Checks tex_wrapper->0x80 (the same field returned by 0x101898d90 / 0x101898d80):
// - If NULL: tries creating a 1x1 D3D9 fallback texture in tex_wrapper->0x80.
// - Non-NULL (native or fallback): resumes at 0x1018b33e5 (cube, eax==3) or 0x1018b3447 (2D).
// - Still NULL (no device): jumps to 0x1018b34a3 cleanly.
__attribute__((naked)) void StubGfxTexNullGuard() {
  __asm__ volatile(
      "cmpq $0, 0x80(%rdi)\n"
      "jne 3f\n"
      "leaq -0x1b8(%rbp), %rsi\n"
      "movl %eax, %edx\n"
      "movl -0x184(%rbp), %ecx\n"
      "movl -0x1c0(%rbp), %r8d\n"
      "movl -0x1bc(%rbp), %r9d\n"
      "callq _MfmtwEnsureGfxTexFallback\n"
      "testb %al, %al\n"
      "jz 1f\n"
      "movq -0x110(%rbp), %rdi\n"
      "movl 0x40(%rdi), %eax\n"
      "3:\n"
      "cmpl $3, %eax\n"
      "je 2f\n"
      "jmpq *_g_mfmtw_ret_gfx_tex_2d_ok(%rip)\n"
      "2:\n"
      "jmpq *_g_mfmtw_ret_gfx_tex_cube_ok(%rip)\n"
      "1:\n"
      "jmpq *_g_mfmtw_ret_gfx_tex_skip(%rip)\n");
}
}  // extern "C"

void TouchWatchdogHeartbeat() {
  if (g_watchdog_active.load(std::memory_order_relaxed)) {
    g_watchdog_heartbeat_ms.store(MonotonicNowMs(), std::memory_order_relaxed);
  }
}

bool ReadGameDataText(const char* relative_filename, std::string* out_text) {
  if (!relative_filename || !out_text) return false;
  out_text->clear();

  const char* resolved =
      GameFn<const char* (*)(const char*)>(addr::kFnResolveDataPath)(relative_filename);
  if (!resolved || resolved[0] == '\0') return false;

  alignas(8) uint64_t ustr = 0;
  GameFn<void (*)(void*, const char*)>(addr::kFnUiStringCtorFromAscii)(&ustr, resolved);

  alignas(16) uint8_t lexer[0x200]{};
  // LEXER::Open (0x10023fc10 -> 0x10023f920) is void: it zeroes *(void**)lexer on
  // entry and populates *(const char**)lexer + *(int32_t*)(lexer + 8) on success.
  GameFn<void (*)(void*, void*, int32_t)>(addr::kFnLexerOpen)(lexer, &ustr, 0);
  GameFn<void (*)(void*)>(addr::kFnUiStringDtor)(&ustr);

  const char* buf = *reinterpret_cast<const char* const*>(lexer + 0x00);
  const int32_t raw_len = *reinterpret_cast<const int32_t*>(lexer + 0x08);
  bool read_ok = false;
  if (buf && raw_len > 4) {
    out_text->assign(buf, static_cast<size_t>(raw_len - 4));
    read_ok = true;
  }
  GameFn<void (*)(void*)>(addr::kFnLexerClose)(lexer);
  return read_ok;
}

void SyncGarrisonCardLock(void* card) {
  const bool tracked = g_locked_garrison_cards.contains(card);
  const bool garrisons_on = mfmtw::qol::GetConfig().garrisons;
  const bool lock_active = garrisons_on && !IsBattleCameraActive();
  if (!tracked && !lock_active) return;
  if (!IsUnitCardWidget(card)) return;

  void* uref = static_cast<char*>(card) + 0x458;
  const bool valid = GameFn<uint8_t (*)(void*)>(addr::kFnUnitRefValid)(uref) != 0;
  void* unit = valid ? GameFn<void* (*)(void*)>(addr::kFnUnitRefGet)(uref) : nullptr;
  if (lock_active && unit && IsGarrisonUnit(unit)) {
    LockGarrisonCard(card);
  } else if (tracked) {
    UnlockGarrisonCard(card);
  }
}

std::string HandleGarrisonInfo(const std::string& settlement_name) {
  EnsureGarrisonDataLoaded();
  if (!g_db.loaded) {
    return "err: failed to load EDU/EDB garrison data from game VFS";
  }
  void* sett = GameFn<void* (*)(const char*)>(addr::kFnLookupSettlement)(settlement_name.c_str());
  if (!sett) {
    return "err: settlement not found";
  }

  const GarrisonPlan plan = PlanFor(sett);
  const size_t have = GarrisonUnits(sett).size();
  std::string text = "Garrison of " + settlement_name + " (" +
                     (plan.castle ? "castle" : "city") + " tier " + std::to_string(plan.tier) +
                     "): " + std::to_string(have) + "/" + std::to_string(plan.size()) +
                     " defenders present" +
                     (mfmtw::qol::GetConfig().garrisons ? "" : " (automatic garrisons are off)");
  for (const auto& [unit, count] : plan.units) {
    text += "\n  " + std::to_string(count) + "x " + unit;
  }
  return text;
}

HookStats InstallTeardownGuardHook() {
  HookStats stats{};
  static constexpr uint8_t kPreTeardownCleanup[17] = {
      0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
      0x55, 0x41, 0x54, 0x53, 0x50, 0x48, 0x89, 0xfb};
  if (InstallDetour(addr::kFnTeardownCleanupHelper, 17, kPreTeardownCleanup,
                    sizeof(kPreTeardownCleanup),
                    reinterpret_cast<void*>(&HookedTeardownCleanupHelper),
                    reinterpret_cast<void**>(&g_orig_teardown_cleanup), "TeardownCleanupHelper")) {
    ++stats.installed;
  } else {
    ++stats.failed;
  }
  return stats;
}

HookStats InstallGarrisonHooks() {
  HookStats stats{};
  auto record = [&](bool ok) {
    if (ok) ++stats.installed;
    else ++stats.failed;
  };

  const auto& cfg = mfmtw::qol::GetConfig();

  if (cfg.m2ex_mode) {
    static constexpr uint8_t kPreVfsParse[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x83,
        0xec, 0x70, 0x48, 0x89, 0xf2, 0x48, 0x89, 0xfb};
    record(InstallDetour(addr::kFnVfsXmlBuilderParse, 17, kPreVfsParse, sizeof(kPreVfsParse),
                         reinterpret_cast<void*>(&HookedVfsXmlBuilderParse),
                         reinterpret_cast<void**>(&g_orig_vfs_xml_parse),
                         "CFeralVFSXMLBuilder::Parse"));

    if (auto* border_vb = GamePtr<uint32_t>(addr::kBorderVbMaxVerts)) {
      const uint32_t prev_vb = *border_vb;
      if (prev_vb == 40000u) {
        *border_vb = 262144u;
      }
      std::fprintf(stderr, "[ironcrown-feral] border VB max verts: %u -> %u\n",
                   prev_vb, *border_vb);
    }
  }

  if (cfg.m2ex_mode || cfg.diagnostic_log) {
    static constexpr uint8_t kPreIsLogEnabled[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x80, 0x7f, 0x10,
        0x00, 0x74, 0x04, 0x31, 0xc0, 0x5d, 0xc3};
    record(InstallDetour(addr::kFnIsLogLevelEnabled, 14, kPreIsLogEnabled,
                         sizeof(kPreIsLogEnabled),
                         reinterpret_cast<void*>(&HookedIsLogLevelEnabled),
                         nullptr, "IsLogLevelEnabled"));

    static constexpr uint8_t kPreLogStreamDtor[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x83,
        0xec, 0x20, 0x48, 0x8b, 0x37, 0x48, 0x85, 0xf6};
    record(InstallDetour(addr::kFnLogStreamDtor, 17, kPreLogStreamDtor,
                         sizeof(kPreLogStreamDtor),
                         reinterpret_cast<void*>(&HookedLogStreamDtor),
                         reinterpret_cast<void**>(&g_orig_log_stream_dtor),
                         "LOG_STREAM::~LOG_STREAM"));
  }

  if (cfg.m2ex_mode) {
    static constexpr uint8_t kPreFatalError[14] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x83,
        0xec, 0x50, 0x41, 0x89, 0xfe};
    record(InstallDetour(addr::kFnFatalError, 14, kPreFatalError,
                         sizeof(kPreFatalError),
                         reinterpret_cast<void*>(&HookedFatalError),
                         reinterpret_cast<void**>(&g_orig_fatal_error),
                         "FatalError"));

    static constexpr uint8_t kPreDozeMsgBox[21] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x48, 0x83,
        0xec, 0x28, 0x89, 0xcb, 0x49, 0x89, 0xd7, 0x49, 0x89, 0xf6};
    record(InstallDetour(addr::kFnDozeMessageBoxA, 21, kPreDozeMsgBox,
                         sizeof(kPreDozeMsgBox),
                         reinterpret_cast<void*>(&HookedDozeMessageBoxA),
                         reinterpret_cast<void**>(&g_orig_doze_msgbox),
                         "DozeMessageBoxA"));

    static constexpr uint8_t kPreGetAvailTexMem[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x48, 0x83, 0xec, 0x10,
        0xc7, 0x45, 0xfc, 0x00, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnGetAvailableTextureMem, 15, kPreGetAvailTexMem,
                         sizeof(kPreGetAvailTexMem),
                         reinterpret_cast<void*>(&HookedGetAvailableTextureMem),
                         reinterpret_cast<void**>(&g_orig_get_avail_tex_mem),
                         "GetAvailableTextureMem"));

    static constexpr uint8_t kPreD3dxCreateTex[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0xd8, 0x01, 0x00, 0x00};
    record(InstallDetour(addr::kFnD3dxCreateTexFromMemEx, 20, kPreD3dxCreateTex,
                         sizeof(kPreD3dxCreateTex),
                         reinterpret_cast<void*>(&HookedD3dxCreateTexFromMemEx),
                         reinterpret_cast<void**>(&g_orig_d3dx_create_tex),
                         "D3DXCreateTextureFromFileInMemoryEx"));

    static constexpr uint8_t kPreD3dxCreateCubeTex[22] = {
        0x55, 0x48, 0x89, 0xe5, 0x48, 0x83, 0xec, 0x40, 0x48, 0x89, 0x4c,
        0x24, 0x38, 0x48, 0xc7, 0x44, 0x24, 0x28, 0x00, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnD3dxCreateCubeTexFromMem, 22, kPreD3dxCreateCubeTex,
                         sizeof(kPreD3dxCreateCubeTex),
                         reinterpret_cast<void*>(&HookedD3dxCreateCubeTexFromMem),
                         reinterpret_cast<void**>(&g_orig_d3dx_create_cube_tex),
                         "D3DXCreateCubeTextureFromFileInMemory"));

    static constexpr uint8_t kPreGfxGetSurface[19] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x48, 0x83, 0xec, 0x28, 0x48,
        0x89, 0xfb, 0x48, 0xc7, 0x07, 0x00, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnGfxTexGetSurfaceLevel, 19, kPreGfxGetSurface,
                         sizeof(kPreGfxGetSurface),
                         reinterpret_cast<void*>(&HookedGfxTexGetSurfaceLevel),
                         reinterpret_cast<void**>(&g_orig_gfx_tex_get_surface_level),
                         "GfxTexGetSurfaceLevel"));

    static constexpr uint8_t kPreLoadSingleTex[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x58, 0x02, 0x00, 0x00};
    record(InstallDetour(addr::kFnLoadSingleTexture, 20, kPreLoadSingleTex,
                         sizeof(kPreLoadSingleTex),
                         reinterpret_cast<void*>(&HookedLoadSingleTexture),
                         reinterpret_cast<void**>(&g_orig_load_single_texture),
                         "LoadSingleTexture"));

    static constexpr uint8_t kPreDozeFopen[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x53, 0x48, 0x81, 0xec, 0xd8, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnDozeFopen, 16, kPreDozeFopen, sizeof(kPreDozeFopen),
                         reinterpret_cast<void*>(&HookedDozeFopen),
                         reinterpret_cast<void**>(&g_orig_doze_fopen), "DozeFopen"));

    static constexpr uint8_t kPreGfxLoadPending[15] = {
        0x55, 0x48, 0x89, 0xe5, 0x48, 0x83, 0xec, 0x10,
        0x48, 0x8d, 0xb7, 0xe0, 0x06, 0x00, 0x00};
    record(InstallDetour(addr::kFnGfxLoadPendingTextures, 15, kPreGfxLoadPending,
                         sizeof(kPreGfxLoadPending),
                         reinterpret_cast<void*>(&HookedGfxLoadPendingTextures),
                         reinterpret_cast<void**>(&g_orig_gfx_load_pending_textures),
                         "GfxLoadPendingTextures"));

    g_mfmtw_ret_gfx_tex_cube_ok = GameAddr(0x1018b33e5ULL);
    g_mfmtw_ret_gfx_tex_2d_ok = GameAddr(0x1018b3447ULL);
    g_mfmtw_ret_gfx_tex_skip = GameAddr(0x1018b34a3ULL);
    static constexpr uint8_t kExpGfxTexNullGuard[19] = {
        0x83, 0xf8, 0x03, 0x75, 0x62, 0xe8, 0xb4, 0x59, 0xfe, 0xff,
        0x48, 0x85, 0xc0, 0x0f, 0x84, 0x19, 0x02, 0x00, 0x00};
    record(InstallMidFunctionJump(addr::kMidGfxTexNullGuard, sizeof(kExpGfxTexNullGuard),
                                  kExpGfxTexNullGuard,
                                  reinterpret_cast<void*>(&StubGfxTexNullGuard),
                                  "GfxTexNullGuard"));
  }

  if (cfg.m2ex_mode || cfg.diagnostic_log) {
    static constexpr uint8_t kPreFormatCoreEx[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x50, 0x48, 0x89, 0xf3};
    record(InstallDetour(addr::kFnFormatCoreException, 17, kPreFormatCoreEx,
                         sizeof(kPreFormatCoreEx),
                         reinterpret_cast<void*>(&HookedFormatCoreException),
                         reinterpret_cast<void**>(&g_orig_format_core_exception),
                         "FormatCoreException"));

    static constexpr uint8_t kPreGameMain[19] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x50, 0xb8, 0xf8, 0x49, 0x00, 0x00};
    record(InstallDetour(addr::kFnGameMain, 19, kPreGameMain,
                         sizeof(kPreGameMain),
                         reinterpret_cast<void*>(&HookedGameMain),
                         reinterpret_cast<void**>(&g_orig_game_main),
                         "GameMain"));
  }

  if (cfg.m2ex_mode) {
    // Bounds-safe forward basename scan for slashless .cas texture names (M2EX Mode).
    {
      static constexpr uint8_t kOldSlashScan[35] = {
          0x80, 0x39, 0x00, 0x48, 0x8d, 0x49, 0x01, 0x75, 0xf7, 0x31, 0xc0, 0x3c,
          0x2f, 0x74, 0x14, 0x90, 0x0f, 0xb6, 0xc0, 0x83, 0xf8, 0x5c, 0x74, 0x0b,
          0x0f, 0xb6, 0x41, 0xfe, 0x48, 0xff, 0xc9, 0x3c, 0x2f, 0x75, 0xed,
      };
      static constexpr uint8_t kNewSlashScan[35] = {
          0x48, 0x89, 0xce, 0x8a, 0x06, 0x84, 0xc0, 0x74, 0x10, 0x48, 0xff, 0xc6,
          0x3c, 0x2f, 0x74, 0x04, 0x3c, 0x5c, 0x75, 0xef, 0x48, 0x89, 0xf1, 0xeb,
          0xea, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90,
      };
      static constexpr const char* kSlashLabels[4] = {
          "SlashScan0_0b26f0", "SlashScan1_aa08e0", "SlashScan2_b1ca00", "SlashScan3_bdb760",
      };
      int slash_ok = 0;
      for (size_t i = 0; i < 4; ++i) {
        const bool ok = PatchBytes(addr::kPatchSlashScanSites[i], kOldSlashScan, kNewSlashScan,
                                   sizeof(kOldSlashScan), kSlashLabels[i]);
        record(ok);
        if (ok) ++slash_ok;
      }
      std::fprintf(stderr, "[ironcrown-feral] slash-scan bounds patches applied: %d/4\n", slash_ok);
    }
  }

  if (cfg.m2ex_mode || cfg.garrisons || cfg.replenish > 0 || cfg.diagnostic_log) {
    static constexpr uint8_t kPreEventDispatch[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0xd8, 0x01, 0x00, 0x00};
    record(InstallDetour(addr::kFnEventDispatcher, 20, kPreEventDispatch,
                         sizeof(kPreEventDispatch),
                         reinterpret_cast<void*>(&HookedEventDispatcher),
                         reinterpret_cast<void**>(&g_orig_event_dispatcher), "EventDispatcher"));
  }

  if (cfg.garrisons) {
    static constexpr uint8_t kPreRetrain[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x78};
    record(InstallDetour(addr::kFnSettlementRetrainUnit, 17, kPreRetrain, sizeof(kPreRetrain),
                         reinterpret_cast<void*>(&HookedSettlementRetrainUnit),
                         reinterpret_cast<void**>(&g_orig_retrain_unit),
                         "Settlement::RetrainUnit"));

    static constexpr uint8_t kPreDetachPrimary[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x89,
        0xfb, 0x48, 0x8b, 0x7f, 0x68, 0x48, 0x85, 0xff};
    record(InstallDetour(addr::kFnResidenceDetachPrimaryArmy, 16, kPreDetachPrimary,
                         sizeof(kPreDetachPrimary),
                         reinterpret_cast<void*>(&HookedDetachPrimaryArmy),
                         reinterpret_cast<void**>(&g_orig_detach_primary_army),
                         "GARRISON_RESIDENCE::DetachPrimaryArmy"));

    static constexpr uint8_t kPreUpdateTabs[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0xa8, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnCampaignHudUpdateTabs, 20, kPreUpdateTabs,
                         sizeof(kPreUpdateTabs),
                         reinterpret_cast<void*>(&HookedHudUpdateTabs),
                         reinterpret_cast<void**>(&g_orig_hud_update_tabs),
                         "CAMPAIGN_MAP_HUD::UpdateTabs"));

    static constexpr uint8_t kPreOnWidgetEvent[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x53, 0x48, 0x83, 0xec, 0x68, 0x49, 0x89, 0xf6};
    record(InstallDetour(addr::kFnCampaignHudOnWidgetEvent, 16, kPreOnWidgetEvent,
                         sizeof(kPreOnWidgetEvent),
                         reinterpret_cast<void*>(&HookedHudOnWidgetEvent),
                         reinterpret_cast<void**>(&g_orig_hud_on_widget_event),
                         "CAMPAIGN_MAP_HUD::OnWidgetEvent"));

    static constexpr uint8_t kPrePerFrameSync[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x68};
    record(InstallDetour(addr::kFnCampaignHudPerFrameSync, 17, kPrePerFrameSync,
                         sizeof(kPrePerFrameSync),
                         reinterpret_cast<void*>(&HookedHudPerFrameSync),
                         reinterpret_cast<void**>(&g_orig_hud_per_frame_sync),
                         "CAMPAIGN_MAP_HUD::PerFrameSync"));
  }

  if (cfg.garrisons || cfg.group_army_cards) {
    static constexpr uint8_t kPreBuildChar[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x88, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnCampaignHudBuildForChar, 20, kPreBuildChar,
                         sizeof(kPreBuildChar),
                         reinterpret_cast<void*>(&HookedHudBuildForChar),
                         reinterpret_cast<void**>(&g_orig_hud_build_char),
                         "CAMPAIGN_MAP_HUD::BuildForCharacter"));

    record(InstallDetour(addr::kFnCampaignHudBuildForSett, 20, kPreBuildChar,
                         sizeof(kPreBuildChar),
                         reinterpret_cast<void*>(&HookedHudBuildForSett),
                         reinterpret_cast<void**>(&g_orig_hud_build_sett),
                         "CAMPAIGN_MAP_HUD::BuildForSettlement"));

    static constexpr uint8_t kPreBuildFort[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0x98, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnCampaignHudBuildForFort, 20, kPreBuildFort,
                         sizeof(kPreBuildFort),
                         reinterpret_cast<void*>(&HookedHudBuildForFort),
                         reinterpret_cast<void**>(&g_orig_hud_build_fort),
                         "CAMPAIGN_MAP_HUD::BuildForFort"));
  }

  // Exact land-army soldier counts in pre-battle & campaign UI (also fixes fid >= 32 OOB intel read).
  {
    static constexpr uint8_t kPreCountMenForSide[16] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x54, 0x53, 0x89, 0xf3, 0x49, 0x89, 0xfe};
    record(InstallDetour(addr::kFnArmyCountMenForSide, 16, kPreCountMenForSide,
                         sizeof(kPreCountMenForSide),
                         reinterpret_cast<void*>(&HookedArmyCountMenForSide),
                         reinterpret_cast<void**>(&g_orig_army_count_men_for_side),
                         "ARMY::CountMenForSide_exact"));
  }

  if (cfg.garrisons) {
    static constexpr uint8_t kPreBattleReg[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55,
        0x41, 0x54, 0x53, 0x50, 0x48, 0x89, 0xf3, 0x49, 0x89, 0xfe};
    record(InstallDetour(addr::kFnBattleRegisterArmy, 20, kPreBattleReg,
                         sizeof(kPreBattleReg),
                         reinterpret_cast<void*>(&HookedBattleRegisterArmy),
                         reinterpret_cast<void**>(&g_orig_battle_register_army),
                         "Battle::RegisterArmy"));

    static constexpr uint8_t kPreArmyMerge[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x50, 0x41, 0x89, 0xd7};
    record(InstallDetour(addr::kFnArmyMerge, 17, kPreArmyMerge, sizeof(kPreArmyMerge),
                         reinterpret_cast<void*>(&HookedArmyMerge),
                         reinterpret_cast<void**>(&g_orig_army_merge),
                         "Army::Merge"));

    static constexpr uint8_t kPreArmyDoMerge[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x54, 0x53, 0x49, 0x89, 0xf6, 0x48, 0x89, 0xfb};
    static constexpr uint8_t kPreArmyCanTakeUnits[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x50, 0x48, 0x89, 0xf3};
    static constexpr uint8_t kPreResidenceCanAdmit[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x54, 0x53, 0x49, 0x89, 0xf6, 0x49, 0x89, 0xff};
    record(InstallDetour(addr::kFnResidenceCanAdmit, 17, kPreResidenceCanAdmit,
                         sizeof(kPreResidenceCanAdmit),
                         reinterpret_cast<void*>(&HookedResidenceCanAdmit),
                         reinterpret_cast<void**>(&g_orig_residence_can_admit),
                         "GARRISON_RESIDENCE::CanAdmit"));
    static constexpr uint8_t kPreCharacterSettle[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x18};
    record(InstallDetour(addr::kFnCharacterSettle, 17, kPreCharacterSettle,
                         sizeof(kPreCharacterSettle),
                         reinterpret_cast<void*>(&HookedCharacterSettle),
                         reinterpret_cast<void**>(&g_orig_character_settle),
                         "CHARACTER::Settle"));
    record(InstallDetour(addr::kFnArmyDoMerge, 17, kPreArmyDoMerge, sizeof(kPreArmyDoMerge),
                         reinterpret_cast<void*>(&HookedArmyDoMerge),
                         reinterpret_cast<void**>(&g_orig_army_do_merge),
                         "Army::DoMerge"));
    record(InstallDetour(addr::kFnArmyCanTakeUnitsA, 17, kPreArmyCanTakeUnits,
                         sizeof(kPreArmyCanTakeUnits),
                         reinterpret_cast<void*>(&HookedArmyCanTakeUnitsA),
                         reinterpret_cast<void**>(&g_orig_army_can_take_units_a),
                         "Army::CanTakeUnitsA"));
    record(InstallDetour(addr::kFnArmyCanTakeUnitsB, 17, kPreArmyCanTakeUnits,
                         sizeof(kPreArmyCanTakeUnits),
                         reinterpret_cast<void*>(&HookedArmyCanTakeUnitsB),
                         reinterpret_cast<void**>(&g_orig_army_can_take_units_b),
                         "Army::CanTakeUnitsB"));

    static constexpr uint8_t kPreArmyMove134[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x18};
    static constexpr uint8_t kPreArmyMove2[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x54, 0x53, 0x49, 0x89, 0xd7, 0x49, 0x89, 0xf6};

    record(InstallDetour(addr::kFnArmyMove1, 17, kPreArmyMove134, sizeof(kPreArmyMove134),
                         reinterpret_cast<void*>(&HookedArmyMove1),
                         reinterpret_cast<void**>(&g_orig_army_move1),
                         "Army::Move1"));
    record(InstallDetour(addr::kFnArmyMove2, 17, kPreArmyMove2, sizeof(kPreArmyMove2),
                         reinterpret_cast<void*>(&HookedArmyMove2),
                         reinterpret_cast<void**>(&g_orig_army_move2),
                         "Army::Move2"));
    record(InstallDetour(addr::kFnArmyMove3, 17, kPreArmyMove134, sizeof(kPreArmyMove134),
                         reinterpret_cast<void*>(&HookedArmyMove3),
                         reinterpret_cast<void**>(&g_orig_army_move3),
                         "Army::Move3"));
    record(InstallDetour(addr::kFnArmyMove4, 17, kPreArmyMove134, sizeof(kPreArmyMove134),
                         reinterpret_cast<void*>(&HookedArmyMove4),
                         reinterpret_cast<void**>(&g_orig_army_move4),
                         "Army::Move4"));

    static constexpr uint8_t kPreUnitCardUpdate[17] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41,
        0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x38};
    record(InstallDetour(addr::kFnUiUnitCardUpdate, 17, kPreUnitCardUpdate,
                         sizeof(kPreUnitCardUpdate),
                         reinterpret_cast<void*>(&HookedUiUnitCardUpdate),
                         reinterpret_cast<void**>(&g_orig_ui_unit_card_update),
                         "UI_UNIT_CARD::Update"));

    static constexpr uint8_t kPreUnitCardOnDragStart[20] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x50,
        0x48, 0x89, 0xfb, 0x80, 0xbf, 0x24, 0x01, 0x00, 0x00, 0x00};
    record(InstallDetour(addr::kFnUiUnitCardOnDragStart, 20, kPreUnitCardOnDragStart,
                         sizeof(kPreUnitCardOnDragStart),
                         reinterpret_cast<void*>(&HookedUiUnitCardOnDragStart),
                         reinterpret_cast<void**>(&g_orig_ui_unit_card_on_drag_start),
                         "UI_UNIT_CARD::OnDragStart"));
  }

  if (cfg.garrisons || cfg.cmd_drag) {
    record(PatchVtableSlot(addr::kVtUiUnitCardOnMouseEventSlot,
                           addr::kFnUiUnitCardOnMouseEventExpected,
                           reinterpret_cast<void*>(&HookedUiUnitCardOnMouseEvent),
                           reinterpret_cast<void**>(&g_orig_ui_unit_card_on_mouse_event),
                           "UI_UNIT_CARD::OnMouseEvent"));
  }

  return stats;
}

}  // namespace mfmtw::feral

// ============================================================================
// Throw-site logger (2026-12-19): FatalError 361 after "[std-exception] vector" only told us that a
// std::out_of_range / length_error escaped the main loop, not where it was thrown. Interpose
// __cxa_throw and log the game-side return addresses for those two types (first 20 throws), then
// rethrow unchanged. Other exception types (used for normal control flow) are not logged.
// ============================================================================
#include <typeinfo>

extern "C" [[noreturn]] void __cxa_throw(void*, std::type_info*, void (*)(void*));

namespace {
std::atomic<uint32_t> g_logic_throw_logged{0};

[[noreturn]] void IroncrownCxaThrow(void* obj, std::type_info* tinfo, void (*dest)(void*)) {
  const auto& cfg = mfmtw::qol::GetConfig();
  if (!cfg.m2ex_mode && !cfg.diagnostic_log) {
    __cxa_throw(obj, tinfo, dest);
  }
  const char* tname = tinfo ? tinfo->name() : nullptr;
  if (tname && (std::strstr(tname, "out_of_range") || std::strstr(tname, "length_error")) &&
      g_logic_throw_logged.fetch_add(1, std::memory_order_relaxed) < 20u) {
    const char* what = "";
    if (obj) {
      what = static_cast<const std::exception*>(obj)->what();
    }
    void* frames[16];
    const int n = backtrace(frames, 16);
    const uintptr_t slide = mfmtw::feral::MainSlide();
    std::fprintf(stderr, "[ironcrown-feral][throw] %s what='%s' from:", tname, what ? what : "");
    for (int i = 1; i < n; ++i) {
      const uintptr_t a = reinterpret_cast<uintptr_t>(frames[i]);
      Dl_info info{};
      const bool in_game = dladdr(frames[i], &info) && info.dli_fname &&
                           std::strstr(info.dli_fname, "Medieval II Total War") != nullptr;
      if (in_game) {
        std::fprintf(stderr, " 0x%llx", static_cast<unsigned long long>(a - slide));
      }
    }
    std::fprintf(stderr, "\n");
    std::fflush(stderr);
  }
  __cxa_throw(obj, tinfo, dest);
}

struct InterposeEntry {
  const void* replacement;
  const void* original;
};
__attribute__((used, section("__DATA,__interpose"))) const InterposeEntry kInterposeCxaThrow = {
    reinterpret_cast<const void*>(&IroncrownCxaThrow), reinterpret_cast<const void*>(&__cxa_throw)};
}  // namespace
