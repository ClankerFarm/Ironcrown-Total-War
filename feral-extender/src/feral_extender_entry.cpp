#include "hook_engine.h"
#include "hooks_modules.h"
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

__attribute__((constructor)) void IroncrownFeralInit() {
  mfmtw::qol::InitFromEnv();
  ComputeMainTextBounds();
  g_pid = ::getpid();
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
    std::fprintf(stderr,
                 "[ironcrown-feral] warning: loaded into non-matching binary (%s); hooks skipped\n",
                 image_name ? image_name : "(unknown)");
    std::fflush(stderr);
    return;
  }

  mfmtw::feral::InstallCocoaInputHook();

  mfmtw::feral::HookStats total{};
  auto accumulate = [&](const mfmtw::feral::HookStats& s) {
    total.installed += s.installed;
    total.failed += s.failed;
  };
  {
    // Prevent the Feral presentation viewport-shrinking/resizing bug at 0x10155cac0
    // by returning the input rectangle unchanged in xmm0:xmm1.
    constexpr uint64_t kViewportTransformVa = 0x10155cac0ULL;
    constexpr uint8_t kExpected[10] = {
        0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x48};
    constexpr uint8_t kPassthrough[10] = {
        0xF2, 0x0F, 0x10, 0x06,        // movsd (%rsi), %xmm0
        0xF2, 0x0F, 0x10, 0x4E, 0x08,  // movsd 8(%rsi), %xmm1
        0xC3};                         // retq
    const auto* cur = reinterpret_cast<const uint8_t*>(kViewportTransformVa + g_main_slide);
    if (std::memcmp(cur, kPassthrough, sizeof(kPassthrough)) != 0) {
      if (mfmtw::feral::PatchBytes(kViewportTransformVa, kExpected, kPassthrough,
                                   sizeof(kPassthrough), "ViewportShrinkFix")) {
        ++total.installed;
      } else {
        ++total.failed;
      }
    }
  }
  if (cfg.m2ex_mode) {
    accumulate(mfmtw::feral::InstallCasOverflowFixHooks());
    accumulate(mfmtw::feral::InstallUiTexturePageCapHooks());
    accumulate(mfmtw::feral::InstallTextureRegistryCapHooks());
    accumulate(mfmtw::feral::InstallLimitExtenderHooks());
    accumulate(mfmtw::feral::InstallExtendedRegionsHooks());
    accumulate(mfmtw::feral::InstallExtendedFactionsHooks());
    accumulate(mfmtw::feral::InstallMovieInputHooks());
    accumulate(mfmtw::feral::InstallCombatFixHooks());
    accumulate(mfmtw::feral::InstallBattleTerrainGuardHooks());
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
      "[ironcrown-feral] hooks active: installed=%d failed=%d (m2ex_mode=%d ext_limits=%d ext_regions=%d ext_factions=%d windowed=%d wasd=%d cmd_drag=%d run_default=%d clear_markers=%d health_bars=%d fog_owned=%d cam=%d rot_cam=%d speed12x=%d night=%d cutscenes=%d skip_intro=%d armour=%d pop_disband=%d console=%d garrisons=%d replenish=%d)\n",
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
      cfg.replenish);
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
