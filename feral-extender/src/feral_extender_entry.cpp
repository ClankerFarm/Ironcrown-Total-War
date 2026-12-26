#include "stability.h"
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
#include <dispatch/dispatch.h>
#include <dlfcn.h>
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

  // Stay on the existing signal-safe integer writer. No stdio or locks.
  ironstats::Record(ironstats::Fatal);
  WriteStr("[ironcrown-feral][stability] fatal individual_hits=unmeasured");
  for (size_t i = 0; i < ironstats::Count; ++i) {
    WriteStr(" ");
    WriteStr(ironstats::labels[i]);
    WriteStr("=");
    WriteDec(ironstats::events[i].load(std::memory_order_relaxed));
  }
  WriteStr("\n");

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

using NTimerAddFn = uint64_t (*)(const void*, void*, double, double);
using NThreadPoolEnqueueFn = void (*)(void*, const void*);
using NThreadDispatchFn = void (*)(const void*, void*);

NTimerAddFn g_orig_ntimer_add = nullptr;
NThreadPoolEnqueueFn g_orig_nthreadpool_enqueue = nullptr;
NThreadDispatchFn g_orig_nthread_dispatch = nullptr;

bool IsCanonicalUserPtr(uintptr_t addr) {
  return addr >= 0x100000000ULL && addr < 0x0000800000000000ULL;
}

bool IsValidCodeAddress(uintptr_t addr) {
  if (addr >= g_main_text_start && addr < g_main_text_end) return true;
  if (!IsCanonicalUserPtr(addr)) return false;
  Dl_info info{};
  return ::dladdr(reinterpret_cast<const void*>(addr), &info) != 0 && info.dli_fbase != nullptr;
}

bool IsExitOrAbortTarget(uintptr_t addr) {
  static const uintptr_t kBlocked[] = {
      reinterpret_cast<uintptr_t>(&::_exit),
      reinterpret_cast<uintptr_t>(&::exit),
      reinterpret_cast<uintptr_t>(&::_Exit),
      reinterpret_cast<uintptr_t>(&::abort),
      reinterpret_cast<uintptr_t>(&::raise),
      reinterpret_cast<uintptr_t>(::dlsym(RTLD_DEFAULT, "__exit")),
  };
  for (uintptr_t b : kBlocked) {
    if (b != 0 && addr == b) return true;
  }
  return false;
}

bool IsNeuteredRetStub(uintptr_t addr) {
  if (addr < g_main_text_start || addr + 8 > g_main_text_end) return false;
  static constexpr uint8_t kRetNops[8] = {0xC3, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
  return std::memcmp(reinterpret_cast<const void*>(addr), kRetNops, sizeof(kRetNops)) == 0;
}

bool IsFnPtrWrapperThunk(uintptr_t call_addr, size_t* target_offset_out) {
  if (call_addr < g_main_text_start || call_addr + 32 > g_main_text_end) return false;
  const auto* c = reinterpret_cast<const uint8_t*>(call_addr);
  if (c[0] != 0x55 || c[1] != 0x48 || c[2] != 0x89 || c[3] != 0xE5) return false;
  // Pattern A: push rbp; mov rbp,rsp; pop rbp; jmpq *0x8(%rdi)
  if (c[4] == 0x5D && c[5] == 0xFF && c[6] == 0x67 && c[7] == 0x08) {
    *target_offset_out = 0x08;
    return true;
  }
  // Pattern B: push rbp; mov rbp,rsp; movq 0x8(%rdi), %r{ax,cx,dx,si}; ...; pop rbp; jmpq *%reg
  if (c[4] == 0x48 && c[5] == 0x8B && c[7] == 0x08 &&
      (c[6] == 0x47 || c[6] == 0x4F || c[6] == 0x57 || c[6] == 0x77)) {
    for (size_t i = 8; i + 3 <= 32; ++i) {
      if (c[i] == 0x5D && c[i + 1] == 0xFF && (c[i + 2] >= 0xE0 && c[i + 2] <= 0xE7)) {
        *target_offset_out = 0x08;
        return true;
      }
    }
  }
  return false;
}

void CountWall(const char* door, ironstats::Event reason, uintptr_t target = 0) {
  const auto kind = std::strcmp(door, "NTimer::Add") == 0 ? ironstats::Timer :
                    std::strcmp(door, "NThreadPool::Enqueue") == 0 ? ironstats::Pool :
                    ironstats::Dispatch;
  ironstats::Wall(kind, reason, target);
}

bool ShouldBlockDeferredCallback(const void* std_func_void, const char* door) {
  if (!std_func_void) return false;
  const auto* fn_bytes = reinterpret_cast<const uint8_t*>(std_func_void);
  const uintptr_t f_ptr = *reinterpret_cast<const uintptr_t*>(fn_bytes + 0x20);
  if (f_ptr == 0) return false;
  if (!IsCanonicalUserPtr(f_ptr)) {
    CountWall(door, ironstats::InvalidObject);
    std::fprintf(stderr, "[ironcrown-feral][wall] blocked %s: invalid __f_=0x%llx\n",
                 door, static_cast<unsigned long long>(f_ptr));
    std::fflush(stderr);
    return true;
  }
  const uintptr_t vtable_ptr = *reinterpret_cast<const uintptr_t*>(f_ptr);
  if (!IsCanonicalUserPtr(vtable_ptr)) {
    CountWall(door, ironstats::InvalidTable);
    std::fprintf(stderr, "[ironcrown-feral][wall] blocked %s: invalid vtable=0x%llx\n",
                 door, static_cast<unsigned long long>(vtable_ptr));
    std::fflush(stderr);
    return true;
  }
  const uintptr_t call_addr = *reinterpret_cast<const uintptr_t*>(vtable_ptr + 0x30);
  if (!IsValidCodeAddress(call_addr) || IsExitOrAbortTarget(call_addr) ||
      IsNeuteredRetStub(call_addr)) {
    CountWall(door, ironstats::BadCall, call_addr);
    std::fprintf(stderr,
                 "[ironcrown-feral][wall] blocked %s: bad __call=0x%llx (unslid=0x%llx)\n",
                 door, static_cast<unsigned long long>(call_addr),
                 static_cast<unsigned long long>(
                     call_addr >= g_main_slide ? call_addr - g_main_slide : 0));
    std::fflush(stderr);
    return true;
  }
  size_t target_offset = 0;
  if (IsFnPtrWrapperThunk(call_addr, &target_offset)) {
    const uintptr_t target = *reinterpret_cast<const uintptr_t*>(f_ptr + target_offset);
    if (!IsValidCodeAddress(target) || IsExitOrAbortTarget(target) ||
        IsNeuteredRetStub(target)) {
      CountWall(door, ironstats::BadWrapped, target);
      std::fprintf(stderr,
                   "[ironcrown-feral][wall] blocked %s: bad fnptr target=0x%llx via thunk=0x%llx\n",
                   door, static_cast<unsigned long long>(target),
                   static_cast<unsigned long long>(call_addr - g_main_slide));
      std::fflush(stderr);
      return true;
    }
  }
  return false;
}

uint64_t HookedNTimerAdd(const void* std_func_void, void* token, double delay, double repeat) {
  if (ShouldBlockDeferredCallback(std_func_void, "NTimer::Add")) return 0;
  return g_orig_ntimer_add(std_func_void, token, delay, repeat);
}

void HookedNThreadPoolEnqueue(void* pool, const void* std_func_void) {
  if (ShouldBlockDeferredCallback(std_func_void, "NThreadPool::Enqueue")) return;
  g_orig_nthreadpool_enqueue(pool, std_func_void);
}

void HookedNThreadDispatch(const void* std_func_void, void* arg) {
  if (ShouldBlockDeferredCallback(std_func_void, "NThread::Dispatch")) return;
  g_orig_nthread_dispatch(std_func_void, arg);
}

// Only the background poller owns its previous snapshot. Exit reads a fresh
// one independently, including interventions since the last ten-second poll.
void ReportStability(const char* phase, const ironstats::Snapshot& snap,
                     const ironstats::Snapshot* previous = nullptr) {
  char line[1536];
  int used = std::snprintf(line, sizeof(line),
      "[ironcrown-feral][stability] %s firewall=%llu individual_hits=unmeasured "
      "viewport_passthrough_preventions=unmeasured", phase,
      static_cast<unsigned long long>(snap.Firewall()));
  for (size_t i = 0; i < ironstats::Count && used >= 0 && size_t(used) < sizeof(line); ++i) {
    used += std::snprintf(line + used, sizeof(line) - used, " %s=%llu", ironstats::labels[i],
                          static_cast<unsigned long long>(snap.values[i]));
  }
  std::fprintf(stderr, "%s\n", line);
  for (size_t i = 0; i < ironstats::site_count; ++i) {
    if (!snap.blocks[i] || (previous && previous->blocks[i] == snap.blocks[i])) continue;
    const auto& site = ironstats::sites[i];
    std::fprintf(stderr, "[ironcrown-feral][wall-total] %s unslid=0x%llx blocked=%llu\n",
                 site.name, static_cast<unsigned long long>(site.address - g_main_slide),
                 static_cast<unsigned long long>(snap.blocks[i]));
  }
}

void PollStability(void*) {
  static ironstats::Snapshot previous{};
  const auto snap = ironstats::Read();
  if (snap != previous) {
    ReportStability("cumulative", snap, &previous);
    previous = snap;
  }
  dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC),
                   dispatch_get_global_queue(QOS_CLASS_BACKGROUND, 0), nullptr, PollStability);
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
      // Obfuscated malloc_auto_gc_classifier anti-tamper subsystem:
      // 2 random-memcpy crash bombs + their dispatchers
      {0x1016b94f0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "MoveRootSetLam0Bomb"},
      {0x1016b9280ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "MoveRootSetLam0"},
      {0x1016b96c0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "MoveRootSetLam0Inner"},
      {0x101414c80ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x53, 0x50, 0x48, 0x8B},
       "MoveRootSetLam2Bomb"},
      {0x101414a90ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "MoveRootSetLam2"},
      // 5 sibling delayed poison/callback bombs
      {0x1010ae5f0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "FreePurgedRootsLam2"},
      {0x101659c90ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "FreePurgedRootsLam"},
      {0x101461890ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "HeapSweepLam"},
      {0x101683b70ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "MarkHeapLam2"},
      {0x10138ee00ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x53, 0x50, 0x48, 0x89},
       "RecycleTraceLam1"},
      // 4 NThreadPool dispatch trampolines for the subsystem
      {0x100f60510ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "SweepRegistersLam0"},
      {0x1012bdca0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "HeapSweepLam0"},
      {0x1014e73a0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "MarkSweepLam0"},
      {0x1016d2d60ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "CopyZonesLam0"},
      // Remaining 12 malloc_auto_gc_classifier lambdas (100% coverage: 27/27 lambdas)
      {0x100e16ef0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "RecycleTraceLam0"},
      {0x100f1c7f0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "SweepRegistersLam1"},
      {0x100f1c990ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "SweepRegistersLam1Inner"},
      {0x100f60700ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x48, 0x83, 0xEC, 0x10},
       "SweepRegistersLam0Inner"},
      {0x1012bdea0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "HeapSweepLam0Inner"},
      {0x101308750ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "MarkHeapLam1"},
      {0x1013088d0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "MarkHeapLam1Inner"},
      {0x1013e0da0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "FreePurgedRootsLam1"},
      {0x1013e0f20ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "FreePurgedRootsLam1Inner"},
      {0x1014b0e80ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "MarkHeapRootsLam1"},
      {0x1014b1020ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "MarkHeapRootsLam1Inner"},
      {0x1014b11c0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x48, 0x83, 0xEC, 0x20},
       "MarkHeapRootsLam1Inner2"},
      // All 12 TLV-gated GOT-staged delayed exit bombs (_exit / __exit / __Exit via std::function)
      {0x1010ae230ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "DelayedGotExit_10ae230"},
      {0x1012bd8a0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "DelayedGotExit_12bd8a0"},
      {0x101308390ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "DelayedGotExit_1308390"},
      {0x1013e0a50ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "DelayedGotExit_13e0a50"},
      {0x1013e1060ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "DelayedGotExit_13e1060"},
      {0x101414fb0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "DelayedGotExit_1414fb0"},
      {0x1014614e0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "DelayedGotExit_14614e0"},
      {0x101659810ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "DelayedGotExit_1659810"},
      {0x10166a250ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "DelayedGotExit_166a250"},
      {0x101683710ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56},
       "DelayedGotExit_1683710"},
      {0x1016b8590ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "DelayedGotExit_16b8590"},
      {0x1016b99e0ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "DelayedGotExit_16b99e0"},
      // Delayed garbage-pointer jump bomb (std::bind<void(*)(uint16_t, uint16_t, float)> -> jmp *%rcx)
      {0x100f1d500ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48},
       "DelayedGarbageJumpSched_f1d500"},
      {0x100f1d850ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x48, 0x8B, 0x4F, 0x08},
       "DelayedGarbageJumpThunk_f1d850"},
      {0x100e17080ULL,
       {0x55, 0x48, 0x89, 0xE5, 0x48, 0x8B, 0x4F, 0x08},
       "DelayedGarbageJumpThunk_e17080"},
  };
  constexpr uint8_t kRetNops[8] = {0xC3, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
  static_assert(sizeof(kRetPatchSites) / sizeof(*kRetPatchSites) <= ironstats::capacity);
  if (ironstats::site_count == 0) {
    for (const auto& entry : kRetPatchSites) {
      auto& slot = ironstats::sites[ironstats::site_count++];
      slot.address = entry.va + g_main_slide;
      slot.name = entry.name;
    }
  }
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

  // Front-door callback wall: inspect every delayed timer / thread-pool / thread-dispatch
  // request and deny any callback that jumps to a non-code garbage pointer, calls an
  // exit/abort primitive, or targets an already-neutered delayed-crash stub.
  auto record_wall = [&](bool ok) {
    if (ok) {
      ++stats.installed;
    } else {
      ++stats.failed;
    }
  };
  static bool wall_installed = false;
  if (!wall_installed) {
    static constexpr uint8_t kPreNTimerAdd[16] = {
        0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56,
        0x53, 0x48, 0x83, 0xEC, 0x48, 0x48, 0x89, 0xF3};
    static constexpr uint8_t kPreNThreadPoolEnqueue[19] = {
        0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x48,
        0x83, 0xEC, 0x48, 0x49, 0x89, 0xF7, 0x49, 0x89, 0xFE};
    static constexpr uint8_t kPreNThreadDispatch[19] = {
        0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x48,
        0x83, 0xEC, 0x58, 0x49, 0x89, 0xF6, 0x49, 0x89, 0xFF};
    const bool ok1 = mfmtw::feral::InstallDetour(
        0x100dabc00ULL, 16, kPreNTimerAdd, sizeof(kPreNTimerAdd),
        reinterpret_cast<void*>(&HookedNTimerAdd),
        reinterpret_cast<void**>(&g_orig_ntimer_add), "Wall_NTimerAdd");
    const bool ok2 = mfmtw::feral::InstallDetour(
        0x100dd8510ULL, 19, kPreNThreadPoolEnqueue, sizeof(kPreNThreadPoolEnqueue),
        reinterpret_cast<void*>(&HookedNThreadPoolEnqueue),
        reinterpret_cast<void**>(&g_orig_nthreadpool_enqueue), "Wall_NThreadPoolEnqueue");
    const bool ok3 = mfmtw::feral::InstallDetour(
        0x100dc0290ULL, 19, kPreNThreadDispatch, sizeof(kPreNThreadDispatch),
        reinterpret_cast<void*>(&HookedNThreadDispatch),
        reinterpret_cast<void**>(&g_orig_nthread_dispatch), "Wall_NThreadDispatch");
    record_wall(ok1);
    record_wall(ok2);
    record_wall(ok3);
    wall_installed = ok1 && ok2 && ok3;
  }
  std::fprintf(stderr, "[ironcrown-feral][stability] listed_targets=%zu wall_ready=%d "
                       "m2ex_mode=%d viewport_only=%d diagnostics=%d\n",
               ironstats::site_count, wall_installed, mfmtw::qol::GetConfig().m2ex_mode,
               mfmtw::qol::GetConfig().viewport_only, mfmtw::qol::GetConfig().diagnostic_log);
  std::atexit([] { ReportStability("final", ironstats::Read()); });
  ReportStability("start", ironstats::Read());
  PollStability(nullptr);
  return stats;
}

__attribute__((constructor)) void IroncrownFeralInit() {
  mfmtw::qol::InitFromEnv();
  ComputeMainTextBounds();
  g_pid = ::getpid();

  if (mfmtw::qol::GetConfig().viewport_only) {
    // Default launch with every feature off: fix the viewport, guard against delayed session
    // exits, and keep the stock-engine crash/overflow guards active (including bare data/...
    // mod asset resolution for stock-cap mods like BOTETv3), leaving signal handlers, input,
    // animation, UI and pause behaviour as Feral shipped them.
    mfmtw::feral::InitHookEngine(g_main_slide, g_main_text_start, g_main_text_end);
    mfmtw::feral::InstallViewportFix();
    if (mfmtw::feral::IsKnownFeralBinary()) {
      InstallDelayedCrashPatches();
      mfmtw::feral::InstallCasOverflowFixHooks();
      mfmtw::feral::InstallUiTexturePageCapHooks();
      mfmtw::feral::InstallTextureRegistryCapHooks();
      mfmtw::feral::InstallEffectAtlasHooks();
      mfmtw::feral::InstallEngineSafetyHooks();
      mfmtw::feral::InstallCrossModLimitGuards();
      mfmtw::feral::InstallBattleAllianceSafetyHooks();
      mfmtw::feral::InstallBattleTerrainGuardHooks();
      mfmtw::feral::InstallGraphicsHooks();
      mfmtw::feral::InstallBloodPoolHooks();
      mfmtw::feral::InstallMetalGraphicsHooks();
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
  accumulate(mfmtw::feral::InstallEffectAtlasHooks());
  accumulate(mfmtw::feral::InstallEngineSafetyHooks());
  accumulate(mfmtw::feral::InstallCrossModLimitGuards());
  accumulate(mfmtw::feral::InstallBattleAllianceSafetyHooks());
  accumulate(mfmtw::feral::InstallMovieInputHooks());
  accumulate(mfmtw::feral::InstallBattleTerrainGuardHooks());
  accumulate(mfmtw::feral::InstallGraphicsHooks());
  accumulate(mfmtw::feral::InstallBloodPoolHooks());
  mfmtw::feral::InstallMetalGraphicsHooks();
  accumulate(mfmtw::feral::InstallTeardownGuardHook());
  accumulate(mfmtw::feral::InstallSoundWatchHooks());
  if (cfg.m2ex_mode) {
    accumulate(mfmtw::feral::InstallLimitExtenderHooks());
    accumulate(mfmtw::feral::InstallExtendedRegionsHooks());
    accumulate(mfmtw::feral::InstallExtendedFactionsHooks());
    accumulate(mfmtw::feral::InstallCombatFixHooks());
    accumulate(mfmtw::feral::InstallCharacterVoiceHooks());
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
