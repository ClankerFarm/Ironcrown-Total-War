#include "hook_engine.h"
#include "hooks_modules.h"
#include "hooks_viewport.h"
#include "input_cocoa.h"
#include "qol_features.h"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <execinfo.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <signal.h>
#include <sys/ucontext.h>
#include <unistd.h>

namespace {

uintptr_t g_main_slide = 0;
uintptr_t g_main_text_start = 0;
uintptr_t g_main_text_end = 0;
pid_t g_pid = 0;

bool LogEnabled() {
  if (mfmtw::qol::GetConfig().diagnostic_log) return true;
  const char* v = std::getenv("IRONCROWN_FERAL_LOG");
  return v && (*v == '1' || *v == 'y' || *v == 'Y' || *v == 't' || *v == 'T');
}

void ComputeMainTextBounds() {
  const auto slide = static_cast<uintptr_t>(_dyld_get_image_vmaddr_slide(0));
  g_main_slide = slide;
  g_main_text_start = 0;
  g_main_text_end = 0;

  const auto* hdr = reinterpret_cast<const mach_header_64*>(_dyld_get_image_header(0));
  if (!hdr || hdr->magic != MH_MAGIC_64) return;

  const auto* cursor = reinterpret_cast<const uint8_t*>(hdr + 1);
  for (uint32_t i = 0; i < hdr->ncmds; ++i) {
    const auto* lc = reinterpret_cast<const load_command*>(cursor);
    if (lc->cmdsize < sizeof(load_command)) break;
    if (lc->cmd == LC_SEGMENT_64 && lc->cmdsize >= sizeof(segment_command_64)) {
      const auto* seg = reinterpret_cast<const segment_command_64*>(cursor);
      if (std::strncmp(seg->segname, "__TEXT", sizeof(seg->segname)) == 0) {
        g_main_text_start = static_cast<uintptr_t>(seg->vmaddr) + slide;
        g_main_text_end = g_main_text_start + static_cast<uintptr_t>(seg->vmsize);
        break;
      }
    }
    cursor += lc->cmdsize;
  }
}

void WriteRaw(const char* s, size_t len) {
  size_t offset = 0;
  while (offset < len) {
    const ssize_t written = ::write(STDERR_FILENO, s + offset, len - offset);
    if (written > 0) {
      offset += static_cast<size_t>(written);
    } else if (written < 0 && errno == EINTR) {
      continue;
    } else {
      break;
    }
  }
}

void WriteStr(const char* s) {
  if (!s) return;
  size_t len = 0;
  while (s[len] != '\0') ++len;
  WriteRaw(s, len);
}

void WriteHex(uintptr_t val) {
  char buf[2 + sizeof(uintptr_t) * 2];
  buf[0] = '0';
  buf[1] = 'x';
  constexpr char kHex[] = "0123456789abcdef";
  char rev[sizeof(uintptr_t) * 2];
  size_t n = 0;
  do {
    rev[n++] = kHex[val & 0xfU];
    val >>= 4;
  } while (val != 0);
  for (size_t i = 0; i < n; ++i) {
    buf[2 + i] = rev[n - 1 - i];
  }
  WriteRaw(buf, 2 + n);
}

void WriteDec(long long val) {
  char buf[24];
  size_t pos = 0;
  uint64_t mag = 0;
  if (val < 0) {
    buf[pos++] = '-';
    mag = static_cast<uint64_t>(-(val + 1)) + 1ULL;
  } else {
    mag = static_cast<uint64_t>(val);
  }
  char rev[22];
  size_t n = 0;
  do {
    rev[n++] = static_cast<char>('0' + (mag % 10ULL));
    mag /= 10ULL;
  } while (mag != 0);
  for (size_t i = 0; i < n; ++i) {
    buf[pos++] = rev[n - 1 - i];
  }
  WriteRaw(buf, pos);
}

void WriteAddrWithSlide(uintptr_t addr) {
  WriteHex(addr);
  if (g_main_text_end > g_main_text_start && addr >= g_main_text_start && addr < g_main_text_end) {
    WriteStr(" (bin=");
    WriteHex(addr - g_main_slide);
    WriteStr(")");
  }
}

const char* SignalName(int sig) {
  switch (sig) {
    case SIGSEGV: return "SIGSEGV";
    case SIGBUS: return "SIGBUS";
    case SIGABRT: return "SIGABRT";
    case SIGILL: return "SIGILL";
    case SIGFPE: return "SIGFPE";
    case SIGTRAP: return "SIGTRAP";
    default: return "SIGNAL";
  }
}

void CrashSignalHandler(int sig, siginfo_t* info, void* ucontext) {
  const uintptr_t fault_addr = info ? reinterpret_cast<uintptr_t>(info->si_addr) : 0;

  WriteStr("\n[ironcrown-feral] FATAL SIGNAL ");
  WriteStr(SignalName(sig));
  WriteStr(" (");
  WriteDec(sig);
  WriteStr(") pid=");
  WriteDec(static_cast<long long>(g_pid));
  WriteStr(" fault_addr=");
  WriteHex(fault_addr);
  WriteStr(" slide=");
  WriteHex(g_main_slide);
  WriteStr("\n");

#if defined(__x86_64__)
  if (ucontext != nullptr) {
    const auto* uc = static_cast<const ucontext_t*>(ucontext);
    if (uc->uc_mcontext != nullptr) {
      const auto& ss = uc->uc_mcontext->__ss;
      WriteStr("[ironcrown-feral] rip=");
      WriteAddrWithSlide(static_cast<uintptr_t>(ss.__rip));
      WriteStr(" rsp=");
      WriteHex(static_cast<uintptr_t>(ss.__rsp));
      WriteStr(" rbp=");
      WriteHex(static_cast<uintptr_t>(ss.__rbp));
      WriteStr("\n");
    }
  }
#else
  (void)ucontext;
#endif

  void* frames[32];
  const int frame_count = ::backtrace(frames, 32);
  for (int i = 0; i < frame_count; ++i) {
    WriteStr("  #");
    WriteDec(i);
    WriteStr(" ");
    WriteAddrWithSlide(reinterpret_cast<uintptr_t>(frames[i]));
    WriteStr("\n");
  }

  // Handler was installed with SA_RESETHAND, so unblocking and re-raising invokes
  // default termination and lets ReportCrash record the crash report.
  sigset_t unblock;
  sigemptyset(&unblock);
  sigaddset(&unblock, sig);
  ::sigprocmask(SIG_UNBLOCK, &unblock, nullptr);
  ::raise(sig);
}

void InstallSignalHandlers() {
  struct sigaction sa {};
  sa.sa_sigaction = &CrashSignalHandler;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_SIGINFO | SA_RESETHAND;

  constexpr int kSignals[] = {SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE, SIGTRAP};
  for (const int sig : kSignals) {
    ::sigaction(sig, &sa, nullptr);
  }
}

void IroncrownAtExit() {
  std::fprintf(
      stderr,
      "[ironcrown-feral] process exiting cleanly (atexit, pid=%d)\n",
      static_cast<int>(g_pid));
  std::fflush(stderr);
}

mfmtw::feral::HookStats InstallDelayedCrashPatches() {
  // Neutralize delayed timer exit / forced-crash callbacks triggered by runtime hooks
  // (13-16 min "internal ICX failure" exit(1), 18-21 min jmp 0xCAFEBABE, raise(SIGFPE), abort).
  mfmtw::feral::HookStats stats{};
  struct RetPatchSite {
    uint64_t va;
    uint8_t expected[8];
    const char* name;
  };
  constexpr RetPatchSite kRetPatchSites[] = {
      {0x1016ac6f0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x53, 0x50, 0x48, 0x89},
       "DelayedCrashTrigger"},
      {0x1016b3960ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "ScheduleDelayedExitAndCrash"},
      {0x1016b2b20ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x48, 0x8D, 0x35, 0x09},
       "DelayedIcxExit"},
      {0x1016d2f50ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "DelayedRaiseSigfpe"},
      {0x101a483b0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x48, 0x8D, 0x3D, 0x55},
       "DelayedAbort"},
  };
  constexpr uint8_t kRetNops[8] = {0xC3, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
  for (const auto& site : kRetPatchSites) {
    const auto* p = reinterpret_cast<const uint8_t*>(site.va + g_main_slide);
    if (std::memcmp(p, kRetNops, sizeof(kRetNops)) != 0) {
      if (mfmtw::feral::PatchBytes(site.va, site.expected, kRetNops, sizeof(kRetNops),
                                   site.name)) {
        ++stats.installed;
      } else {
        ++stats.failed;
      }
    }
  }
  return stats;
}

__attribute__((constructor)) void IroncrownFeralInit() {
  mfmtw::qol::InitFromEnv();
  ComputeMainTextBounds();
  g_pid = ::getpid();

  if (mfmtw::qol::GetConfig().viewport_only) {
    // Default launch with every feature off: fix the viewport and guard against delayed
    // session exits, leaving the rest of the game (signal handlers, input, animation, pause
    // behaviour) as Feral shipped it.
    mfmtw::feral::InitHookEngine(g_main_slide, g_main_text_start, g_main_text_end);
    mfmtw::feral::InstallViewportFix();
    if (mfmtw::feral::IsKnownFeralBinary()) {
      InstallDelayedCrashPatches();
    }
    return;
  }

  InstallSignalHandlers();
  std::atexit(IroncrownAtExit);

  const char* image_name = _dyld_get_image_name(0);
  const auto& cfg = mfmtw::qol::GetConfig();

  std::fprintf(
      stderr,
      "[ironcrown-feral] loaded pid=%d in %s (x86_64, slide=0x%lx, m2ex_mode=%d, extended_compat=%d, wasd=%d, cmd_drag=%d, garrisons=%d, replenish=%d)\n",
      static_cast<int>(g_pid),
      image_name ? image_name : "(unknown)",
      static_cast<unsigned long>(g_main_slide),
      cfg.m2ex_mode ? 1 : 0,
      cfg.extended_compat ? 1 : 0,
      cfg.wasd ? 1 : 0,
      cfg.cmd_drag ? 1 : 0,
      cfg.garrisons ? 1 : 0,
      cfg.replenish);
  std::fflush(stderr);

  mfmtw::feral::InitHookEngine(g_main_slide, g_main_text_start, g_main_text_end);
  if (!mfmtw::feral::IsKnownFeralBinary()) {
    mfmtw::feral::InstallViewportFix();  // Changes nothing here; reports status=unsupported.
    std::fprintf(stderr,
                 "[ironcrown-feral] warning: loaded into non-matching binary (%s); hooks skipped\n",
                 image_name ? image_name : "(unknown)");
    std::fflush(stderr);
    return;
  }

  if (cfg.m2ex_mode) mfmtw::feral::InstallWindowResizeGuard();
  if (cfg.diagnostic_log) mfmtw::feral::InstallCocoaDisplayDiagnostics();
  mfmtw::feral::InstallCocoaInputHook();

  mfmtw::feral::HookStats total{};
  auto accumulate = [&](const mfmtw::feral::HookStats& s) {
    total.installed += s.installed;
    total.failed += s.failed;
  };
  accumulate(mfmtw::feral::InstallViewportFix());
  accumulate(InstallDelayedCrashPatches());
  // Crash guards come first and do not depend on M2EX Mode: the overflows and missing checks they
  // cover are in the stock engine and any mod can reach them.
  accumulate(mfmtw::feral::InstallCasOverflowFixHooks());
  accumulate(mfmtw::feral::InstallUiTexturePageCapHooks());
  accumulate(mfmtw::feral::InstallTextureRegistryCapHooks());
  accumulate(mfmtw::feral::InstallEngineSafetyHooks());
  accumulate(mfmtw::feral::InstallCrossModLimitGuards());
  accumulate(mfmtw::feral::InstallBattleAllianceSafetyHooks());
  accumulate(mfmtw::feral::InstallMovieInputHooks());
  accumulate(mfmtw::feral::InstallBattleTerrainGuardHooks());
  accumulate(mfmtw::feral::InstallTeardownGuardHook());
  accumulate(mfmtw::feral::InstallSoundWatchHooks());
  if (cfg.m2ex_mode) {
    accumulate(mfmtw::feral::InstallLimitExtenderHooks());
    accumulate(mfmtw::feral::InstallExtendedRegionsHooks());
    accumulate(mfmtw::feral::InstallExtendedFactionsHooks());
    accumulate(mfmtw::feral::InstallCombatFixHooks());
    accumulate(mfmtw::feral::InstallM2exEngineHooks());
    accumulate(mfmtw::feral::InstallM2exCapsHooks());
  }
  accumulate(mfmtw::feral::InstallInputBattleHooks());
  accumulate(mfmtw::feral::InstallGrannyAnimFixHooks());
  accumulate(mfmtw::feral::InstallSuspendUnfreezeHooks());
  accumulate(mfmtw::feral::InstallCameraSpeedHooks());
  accumulate(mfmtw::feral::InstallCampaignUiHooks());
  accumulate(mfmtw::feral::InstallGarrisonHooks());

  std::fprintf(
      stderr,
      "[ironcrown-feral] hooks active: installed=%d failed=%d (m2ex_mode=%d ext_limits=%d ext_regions=%d ext_factions=%d windowed=%d wasd=%d cmd_drag=%d run_default=%d clear_markers=%d health_bars=%d fog_owned=%d cam=%d rot_cam=%d speed12x=%d night=%d cutscenes=%d skip_intro=%d armour=%d pop_disband=%d console=%d garrisons=%d replenish=%d group_cards=%d reshape_groups=%d)\n",
      total.installed,
      total.failed,
      cfg.m2ex_mode ? 1 : 0,
      cfg.extended_limits ? 1 : 0,
      cfg.extended_regions ? 1 : 0,
      cfg.extended_factions ? 1 : 0,
      cfg.windowed ? 1 : 0,
      cfg.wasd ? 1 : 0,
      cfg.cmd_drag ? 1 : 0,
      cfg.run_by_default ? 1 : 0,
      cfg.clear_formation_markers ? 1 : 0,
      cfg.health_bars ? 1 : 0,
      cfg.owned_territory_vision ? 1 : 0,
      cfg.improved_camera ? 1 : 0,
      cfg.campaign_rotate_camera ? 1 : 0,
      cfg.battle_speed_12x ? 1 : 0,
      cfg.easy_nightfight ? 1 : 0,
      cfg.no_event_cutscenes ? 1 : 0,
      cfg.skip_intro_movies ? 1 : 0,
      cfg.universal_armour ? 1 : 0,
      cfg.pop_on_disband ? 1 : 0,
      cfg.expanded_console ? 1 : 0,
      cfg.garrisons ? 1 : 0,
      cfg.replenish,
      cfg.group_army_cards ? 1 : 0,
      cfg.reshape_groups ? 1 : 0);
  std::fflush(stderr);

  if (!LogEnabled()) return;

  mfmtw::qol::DiagLog(
      "init",
      "libironcrown_feral.dylib active (pid=%d image=%s slide=0x%lx hooks=%d/%d)",
      static_cast<int>(g_pid),
      image_name ? image_name : "(unknown)",
      static_cast<unsigned long>(g_main_slide),
      total.installed,
      total.installed + total.failed);
}

}  // namespace
