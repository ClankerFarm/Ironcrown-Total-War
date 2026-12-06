#include "fps_overlay.h"
#include "qol_features.h"
#include "runtime/log.h"
#include "runtime/runtime.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <string>
#include <vector>

namespace fs = std::filesystem;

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

  // Diagnostics: MFMTW_TRACE=1 enables the runtime's import-call trace (the
  // pinned runtime never sets g_trace itself). Narrow it with the runtime's
  // own "IRONCROWN-TW_TRACE_FILTER" (substring of "dll!name").
  if (const char* trace = std::getenv("MFMTW_TRACE"); trace && std::strcmp(trace, "1") == 0)
    recomp::g_trace = true;
  mfmtw::qol::InitFromEnv();
  const auto& qcfg = mfmtw::qol::GetConfig();
  if (qcfg.expanded_console || qcfg.garrisons || qcfg.replenish > 0)
    mfmtw::qol::LoadFactionNames(install.string(), game_arg_list);

  recomp::GameConfig game;
  game.id = "ironcrown-tw";
  game.guest_dir = R"(C:\Games\Medieval II Total War)";
  game.exe_name = "medieval2.exe";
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
      const auto stage_file = [](std::once_flag& flag, bool& ready, const std::string& src,
                                 const char* name, const char* label) -> std::string {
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
        return ready ? (std::string(R"(C:\mfmtw_ai\)") + name) : std::string{};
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
  game.on_frame_presented = [](double fps, double frame_ms) {
    const auto& cfg = mfmtw::qol::GetConfig();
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
                     "qol: improved camera applied (battle height 0.5..150, campaign max zoom 100)\n");
      }
    }
    if (recomp::g_proc) {
      constexpr recomp::gaddr kEventCutscenesVa = 0x01639F0Cu;
      constexpr recomp::gaddr kUnlimitedMenVa = 0x02C6D85Bu;
      if (cfg.no_event_cutscenes && recomp::g_proc->mem.IsCommitted(kEventCutscenesVa) &&
          recomp::Rd8(kEventCutscenesVa) != 0) {
        recomp::Wr8(kEventCutscenesVa, 0u);
      }
      if (cfg.unlimited_men && recomp::g_proc->mem.IsCommitted(kUnlimitedMenVa) &&
          recomp::Rd8(kUnlimitedMenVa) != 1u) {
        recomp::Wr8(kUnlimitedMenVa, 1u);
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

  return recomp::RunProcess(game, exe.string(), install.string(), game_args);
}
