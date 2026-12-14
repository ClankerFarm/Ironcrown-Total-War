#include "fps_overlay.h"
#include "qol_features.h"
#include "runtime/log.h"
#include "runtime/runtime.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <string>
#include <unistd.h>
#include <vector>

#if defined(__APPLE__)
#include <crt_externs.h>
#else
extern char** environ;
#endif

namespace fs = std::filesystem;

bool g_is_tamriel_enhanced = false;
namespace mfmtw::te_ui {
std::string RedirectSharedPage(const std::string& guest_path);
}
std::string (*g_prev_read_redirect)(const std::string&) = nullptr;

namespace {

bool StartsWith(const char* str, const char* prefix) {
  return str && prefix && std::strncmp(str, prefix, std::strlen(prefix)) == 0;
}

void LogDiagnosticBanner(const char* argv0, const fs::path& install, const std::string& game_args) {
  std::time_t now = std::time(nullptr);
  std::tm utc_tm{};
  gmtime_r(&now, &utc_tm);
  char ts[64] = {};
  std::strftime(ts, sizeof ts, "%Y-%m-%dT%H:%M:%SZ", &utc_tm);

  mfmtw::qol::DiagLog("session", "banner utc=%s pid=%ld exe=%s", ts,
                      static_cast<long>(getpid()), argv0 ? argv0 : "");
  mfmtw::qol::DiagLog("session", "install_dir=%s", install.string().c_str());
  mfmtw::qol::DiagLog("session", "game_args=%s", game_args.empty() ? "(none)" : game_args.c_str());

  char** envp = nullptr;
#if defined(__APPLE__)
  if (char*** ep = _NSGetEnviron()) envp = *ep;
#else
  envp = environ;
#endif
  if (envp) {
    std::vector<std::string> relevant;
    for (char** p = envp; *p; ++p) {
      if (StartsWith(*p, "MFMTW_") || StartsWith(*p, "IRONCROWN-TW_") ||
          StartsWith(*p, "MOD-FOR-MAC-TW_") || StartsWith(*p, "RECOMP_")) {
        relevant.emplace_back(*p);
      }
    }
    std::sort(relevant.begin(), relevant.end());
    for (const std::string& entry : relevant) {
      mfmtw::qol::DiagLog("env", "%s", entry.c_str());
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::cerr << "Usage: ironcrown_tw <Medieval II install folder> [game arguments...]\n";
    return 2;
  }

  std::error_code ec;
  const fs::path install = fs::canonical(argv[1], ec);
  if (ec || !fs::is_directory(install)) {
    std::cerr << "Game install folder is not accessible: " << argv[1] << '\n';
    return 2;
  }
  const fs::path exe = install / "medieval2.exe";
  if (!fs::is_regular_file(exe)) {
    std::cerr << "Missing Windows game executable: " << exe << '\n';
    return 2;
  }

  std::string game_args;
  std::vector<std::string> game_arg_list;
  for (int i = 2; i < argc; ++i) {
    if (!game_args.empty()) game_args += ' ';
    game_args += argv[i];
    game_arg_list.emplace_back(argv[i]);
  }
  {
    auto contains_ci = [](const char* haystack, const char* needle) {
      if (!haystack || !needle) return false;
      std::string h(haystack);
      std::transform(h.begin(), h.end(), h.begin(),
                     [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
      return h.find(needle) != std::string::npos;
    };
    g_is_tamriel_enhanced = contains_ci(game_args.c_str(), "testwup_enhanced") ||
                            contains_ci(std::getenv("MFMTW_MOD_DIR"), "testwup_enhanced");
  }

  // Diagnostics: MFMTW_TRACE=1 enables the runtime's import-call trace (the
  // pinned runtime never sets g_trace itself). Narrow it with the runtime's
  // own "IRONCROWN-TW_TRACE_FILTER" (substring of "dll!name").
  if (const char* trace = std::getenv("MFMTW_TRACE"); trace && std::strcmp(trace, "1") == 0)
    recomp::g_trace = true;
  mfmtw::qol::InitFromEnv();
  const auto& qcfg = mfmtw::qol::GetConfig();
  if (qcfg.diagnostic_log) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    LogDiagnosticBanner(argv[0], install, game_args);
  }
  if (qcfg.expanded_console || qcfg.garrisons || qcfg.replenish > 0)
    mfmtw::qol::LoadFactionNames(install.string(), game_arg_list);

  recomp::GameConfig game;
  game.id = "ironcrown-tw";
  game.guest_dir = R"(C:\Games\Medieval II Total War)";
  game.exe_name = "medieval2.exe";
  // Relocated EducDatabase::entries[2048] + expanded Campaign / DiplomacyTable storage (0x28000000..0x28400000).
  game.reserve_ranges.push_back({0x28000000u, 0x400000u, true});
  game.large_address_aware = true;
  game.fullscreen = recomp::GameConfig::Fullscreen::Window;
  // Medieval II reads absolute cursor positions and uses the system cursor
  // (LoadImage/SetCursor); with the runtime's virtual cursor (ClipCursor,
  // exclusive mode) the pointer moved but was invisible.
  game.absolute_pointer = true;
  game.filter_dinput_keyboard = &mfmtw::qol::FilterDInputKeyboard;
  game.filter_sdl_event = &mfmtw::qol::FilterSdlEvent;
  const bool have_campaign_ai = qcfg.improved_campaign_ai && !qcfg.campaign_ai_xml.empty() &&
                                fs::is_regular_file(qcfg.campaign_ai_xml, ec);
  const bool have_battle_ai = qcfg.improved_battle_ai &&
                              ((!qcfg.formations_ai_txt.empty() &&
                                fs::is_regular_file(qcfg.formations_ai_txt, ec)) ||
                               (!qcfg.pathfinding_txt.empty() &&
                                fs::is_regular_file(qcfg.pathfinding_txt, ec)));
  if (have_campaign_ai || have_battle_ai) {
    game.read_redirect = [](const std::string& guest_path) -> std::string {
      std::string lower = guest_path;
      std::transform(lower.begin(), lower.end(), lower.begin(),
                     [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
      const auto stage_file = [&guest_path](std::once_flag& flag, bool& ready,
                                             const std::string& src, const char* name,
                                             const char* label) -> std::string {
        std::call_once(flag, [&]() {
          if (src.empty()) return;
          const fs::path dst = fs::path(recomp::DataDir()) / "drive_c" / "mfmtw_ai" / name;
          std::error_code copy_ec;
          fs::create_directories(dst.parent_path(), copy_ec);
          if (!copy_ec) {
            fs::copy_file(src, dst, fs::copy_options::overwrite_existing, copy_ec);
          }
          if (!copy_ec) {
            ready = true;
            std::fprintf(stderr, "qol: redirecting %s -> %s\n", name, label);
          } else {
            std::fprintf(stderr, "qol: failed to stage %s: %s\n", name,
                         copy_ec.message().c_str());
          }
        });
        if (!ready) return {};
        std::string result = std::string(R"(C:\mfmtw_ai\)") + name;
        mfmtw::qol::DiagLog("redirect", "guest=%s -> %s", guest_path.c_str(), result.c_str());
        return result;
      };
      const auto& cfg = mfmtw::qol::GetConfig();
      if (cfg.improved_campaign_ai &&
          (lower.ends_with("\\descr_campaign_ai_db.xml") ||
           lower.ends_with("/descr_campaign_ai_db.xml"))) {
        static std::once_flag once;
        static bool ready = false;
        return stage_file(once, ready, cfg.campaign_ai_xml, "descr_campaign_ai_db.xml",
                          "improved campaign AI");
      }
      if (cfg.improved_battle_ai &&
          (lower.ends_with("\\descr_formations_ai.txt") ||
           lower.ends_with("/descr_formations_ai.txt"))) {
        static std::once_flag once;
        static bool ready = false;
        return stage_file(once, ready, cfg.formations_ai_txt, "descr_formations_ai.txt",
                          "improved battle formations");
      }
      if (cfg.improved_battle_ai &&
          (lower.ends_with("\\descr_pathfinding.txt") ||
           lower.ends_with("/descr_pathfinding.txt"))) {
        static std::once_flag once;
        static bool ready = false;
        return stage_file(once, ready, cfg.pathfinding_txt, "descr_pathfinding.txt",
                          "improved battle pathfinding");
      }
      return {};
    };
  }
  // Tamriel Enhanced: accept/cancel button icons (see hle_compat.cpp).
  if (qcfg.extended_compat && g_is_tamriel_enhanced) {
    g_prev_read_redirect = game.read_redirect;
    game.read_redirect = [](const std::string& guest_path) -> std::string {
      std::string r = mfmtw::te_ui::RedirectSharedPage(guest_path);
      if (!r.empty()) return r;
      return g_prev_read_redirect ? g_prev_read_redirect(guest_path) : std::string{};
    };
  }
  game.on_frame_presented = [](double fps, double frame_ms) {
    const auto& cfg = mfmtw::qol::GetConfig();
    if (cfg.diagnostic_log) {
      static bool first_frame_logged = false;
      if (!first_frame_logged) {
        first_frame_logged = true;
        mfmtw::qol::DiagLog("frame", "first frame presented (fps=%.1f frame_ms=%.2f)", fps,
                            frame_ms);
      }
      static auto last_hb = std::chrono::steady_clock::now();
      const auto now = std::chrono::steady_clock::now();
      if (std::chrono::duration_cast<std::chrono::seconds>(now - last_hb).count() >= 15) {
        last_hb = now;
        mfmtw::qol::DiagLog("heartbeat", "alive fps=%.1f frame_ms=%.2f", fps, frame_ms);
      }
    }
    {
      static bool view_dist_patched = false;
      if (!view_dist_patched && recomp::g_proc &&
          recomp::g_proc->mem.IsCommitted(0x0133E6E0u)) {
        view_dist_patched = true;
        constexpr recomp::gaddr kUnitSpriteMaxDistVa = 0x0133E6E0u;
        constexpr uint32_t kFloat400 = 0x43C80000u;
        constexpr uint32_t kFloat2000 = 0x44FA0000u;
        if (recomp::Rd32(kUnitSpriteMaxDistVa) == kFloat400) {
          recomp::Wr32(kUnitSpriteMaxDistVa, kFloat2000);
          mfmtw::qol::DiagLog("qol", "extended unit far-cull distance (400 -> 2000)");
        }
      }
      static bool border_vb_patched = false;
      if (!border_vb_patched && recomp::g_proc &&
          recomp::g_proc->mem.IsCommitted(0x016236E4u)) {
        border_vb_patched = true;
        constexpr recomp::gaddr kBorderVbMaxVertsVa = 0x016236E4u;
        if (recomp::Rd32(kBorderVbMaxVertsVa) == 40000u) {
          recomp::Wr32(kBorderVbMaxVertsVa, 262144u);
          mfmtw::qol::DiagLog("compat", "expanded strat-map border vertex buffer cap (40000 -> 262144)");
        }
      }
    }
    if (cfg.improved_camera) {
      static bool camera_patched = false;
      if (!camera_patched) {
        camera_patched = true;
        constexpr recomp::gaddr kBattleMinHeightVa = 0x01339E00u;
        constexpr recomp::gaddr kBattleMaxHeightVa = 0x01339E04u;
        constexpr recomp::gaddr kStratMaxZoomVa = 0x0133A024u;
        constexpr uint32_t kFloat0_5 = 0x3F000000u;
        constexpr uint32_t kFloat3 = 0x40400000u;
        constexpr uint32_t kFloat40 = 0x42200000u;
        constexpr uint32_t kFloat100 = 0x42C80000u;
        constexpr uint32_t kFloat150 = 0x43160000u;
        if (recomp::Rd32(kBattleMinHeightVa) == kFloat3) {
          recomp::Wr32(kBattleMinHeightVa, kFloat0_5);
        }
        if (recomp::Rd32(kBattleMaxHeightVa) == kFloat40) {
          recomp::Wr32(kBattleMaxHeightVa, kFloat150);
        }
        if (recomp::Rd32(kStratMaxZoomVa) == kFloat40) {
          recomp::Wr32(kStratMaxZoomVa, kFloat100);
        }
        std::fprintf(stderr,
                     "qol: improved camera applied (battle height 0.5..150, campaign max zoom 100, free battle camera)\n");
      }
    }
    if (recomp::g_proc) {
      constexpr recomp::gaddr kEventCutscenesVa = 0x01639F0Cu;
      constexpr recomp::gaddr kRestrictCameraVa = 0x01639F0Fu;
      constexpr recomp::gaddr kLiveBattleRestrictCameraVa = 0x0193D7B9u;
      constexpr recomp::gaddr kCampaignPtrVa = 0x02C2BF9Cu;
      constexpr uint32_t kCampaignRestrictCameraOff = 0x3CF8u;
      constexpr recomp::gaddr kUnlimitedMenVa = 0x02C6D85Bu;
      if (cfg.improved_camera) {
        if (recomp::g_proc->mem.IsCommitted(kRestrictCameraVa) &&
            recomp::Rd8(kRestrictCameraVa) != 0) {
          recomp::Wr8(kRestrictCameraVa, 0u);
          mfmtw::qol::DiagLog("qol", "disabled battle camera restriction (free battle camera)");
        }
        if (recomp::g_proc->mem.IsCommitted(kLiveBattleRestrictCameraVa) &&
            recomp::Rd8(kLiveBattleRestrictCameraVa) != 0) {
          recomp::Wr8(kLiveBattleRestrictCameraVa, 0u);
          mfmtw::qol::DiagLog("qol", "disabled live battle camera restriction (free battle camera)");
        }
        if (recomp::g_proc->mem.IsCommitted(kCampaignPtrVa)) {
          const uint32_t camp = recomp::Rd32(kCampaignPtrVa);
          if (camp != 0 && recomp::g_proc->mem.IsCommitted(camp + kCampaignRestrictCameraOff) &&
              recomp::Rd8(camp + kCampaignRestrictCameraOff) != 0) {
            recomp::Wr8(camp + kCampaignRestrictCameraOff, 0u);
            mfmtw::qol::DiagLog("qol", "disabled campaign save battle camera restriction");
          }
        }
      }
      if (cfg.no_event_cutscenes && recomp::g_proc->mem.IsCommitted(kEventCutscenesVa) &&
          recomp::Rd8(kEventCutscenesVa) != 0) {
        recomp::Wr8(kEventCutscenesVa, 0u);
        mfmtw::qol::DiagLog("qol", "disabled battle event cutscenes flag");
      }
      if (cfg.unlimited_men && recomp::g_proc->mem.IsCommitted(kUnlimitedMenVa) &&
          recomp::Rd8(kUnlimitedMenVa) != 1u) {
        recomp::Wr8(kUnlimitedMenVa, 1u);
        mfmtw::qol::DiagLog("qol", "enabled unlimited battlefield reinforcements flag");
      }
    }
    mfmtw::qol::OnFrame();
    mfmtw::fps::EnsureAppIcon();
    if (cfg.fps_overlay) mfmtw::fps::OnFramePresented(fps, frame_ms);
  };
  game.thread_qos = [](recomp::gaddr entry, uint64_t, recomp::platform::ThreadQos* out) {
    out->cls = (entry == 0) ? recomp::platform::ThreadQos::kUserInteractive
                            : recomp::platform::ThreadQos::kUserInitiated;
    out->relative = 0;
    return true;
  };
  game.video_memory_mb = 4096;
  game.total_phys_mb = 8192;
  game.lifted_dlls = {
      {"msvcp71.dll", 0},
      {"msvcr71.dll", 0},
      {"granny2.dll", 0},
  };

  const int rc = recomp::RunProcess(game, exe.string(), install.string(), game_args);
  mfmtw::qol::DiagLog("session", "engine process exiting with code %d", rc);
  return rc;
}
