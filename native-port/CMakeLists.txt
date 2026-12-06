cmake_minimum_required(VERSION 3.25)
project(mod_for_mac_tw LANGUAGES C CXX OBJCXX)

include(FetchContent)
set(X86RECOMP_PIN "94d677cb5347886ca95f2a0b63f505468d90b2ab")
FetchContent_Declare(x86recomp
  GIT_REPOSITORY https://github.com/Awis13/x86recomp.git
  GIT_TAG "${X86RECOMP_PIN}"
  GIT_SHALLOW FALSE)
FetchContent_MakeAvailable(x86recomp)

set(MFMTW_LIFTED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/out/entrypoint" CACHE PATH
  "Directory containing generated C++ for the user's Medieval II executable")
if(NOT EXISTS "${MFMTW_LIFTED_DIR}/table.cpp")
  message(FATAL_ERROR
    "Lifted code is missing at ${MFMTW_LIFTED_DIR}. Run scripts/build-native.sh first.")
endif()

recomp_add_lifted(mfmtw_lifted "${MFMTW_LIFTED_DIR}")
# SDL3 for the host cursor (src/hle_compat.cpp); the same package x86recomp uses.
find_package(SDL3 REQUIRED CONFIG)
add_executable(mod_for_mac_tw
  src/main.cpp
  src/hle_compat.cpp
  src/shader_asm.cpp
  src/cursor_files.cpp
  src/qol_features.cpp
  src/qol_runtime_bridge.cpp
  src/qol_console_hook.cpp
  src/garrison.cpp
  src/garrison_runtime.cpp
  src/fps_overlay.mm
  $<TARGET_OBJECTS:mfmtw_lifted>)
target_compile_features(mod_for_mac_tw PRIVATE cxx_std_20)
if(APPLE)
  target_link_libraries(mod_for_mac_tw PRIVATE "-framework Cocoa" "-framework QuartzCore")
endif()

# Register the platform/media HLE modules used by this PE. Steamworks and
# several legacy utility DLLs are not implemented here yet; the import audit
# and first runtime report will identify the exact compatibility work needed.
target_link_libraries(mod_for_mac_tw PRIVATE
  SDL3::SDL3
  recomp_runtime
  recomp_d3d9
  recomp_d3d8
  recomp_d3d7
  recomp_dinput8
  recomp_xinput
  recomp_mss32
  recomp_bink
  recomp_dsound
  recomp_wmvcore
  recomp_ucrt
  recomp_dbghelp
  recomp_online
  recomp_xlive)
