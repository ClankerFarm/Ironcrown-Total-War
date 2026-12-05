#include "runtime/log.h"
#include "runtime/runtime.h"

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

int main(int argc, char** argv) {
  if (argc < 2) {
    std::cerr << "Usage: mod_for_mac_tw <Medieval II install folder> [game arguments...]\n";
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
  for (int i = 2; i < argc; ++i) {
    if (!game_args.empty()) game_args += ' ';
    game_args += argv[i];
  }

  // Diagnostics: MFMTW_TRACE=1 enables the runtime's import-call trace (the
  // pinned runtime never sets g_trace itself). Narrow it with the runtime's
  // own "MOD-FOR-MAC-TW_TRACE_FILTER" (substring of "dll!name").
  if (const char* trace = std::getenv("MFMTW_TRACE"); trace && std::strcmp(trace, "1") == 0)
    recomp::g_trace = true;

  recomp::GameConfig game;
  game.id = "mod-for-mac-tw";
  game.guest_dir = R"(C:\Games\Medieval II Total War)";
  game.exe_name = "medieval2.exe";
  game.fullscreen = recomp::GameConfig::Fullscreen::Window;
  // Medieval II reads absolute cursor positions and uses the system cursor
  // (LoadImage/SetCursor); with the runtime's virtual cursor (ClipCursor,
  // exclusive mode) the pointer moved but was invisible.
  game.absolute_pointer = true;
  game.video_memory_mb = 4096;
  game.total_phys_mb = 8192;
  game.lifted_dlls = {
      {"msvcp71.dll", 0},
      {"msvcr71.dll", 0},
      {"granny2.dll", 0},
  };

  return recomp::RunProcess(game, exe.string(), install.string(), game_args);
}
