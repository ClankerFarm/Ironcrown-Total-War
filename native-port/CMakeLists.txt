cmake_minimum_required(VERSION 3.25)
project(mod_for_mac_tw LANGUAGES C CXX OBJCXX)

include(FetchContent)
set(X86RECOMP_PIN "94d677cb5347886ca95f2a0b63f505468d90b2ab")
FetchContent_Declare(x86recomp
  GIT_REPOSITORY https://github.com/Awis13/x86recomp.git
  GIT_TAG "${X86RECOMP_PIN}"
  GIT_SHALLOW FALSE)
FetchContent_MakeAvailable(x86recomp)

option(MFMTW_BUILD_SDK_ONLY
  "Build only the pre-compiled runtime library and probe without lifted game code" OFF)

set(MFMTW_LIFTED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/out/entrypoint" CACHE PATH
  "Directory containing generated C++ for the user's Medieval II executable")

# SDL3 for the host cursor (src/hle_compat.cpp); the same package x86recomp uses.
find_package(SDL3 REQUIRED CONFIG)

add_library(ironcrown_port STATIC
  src/main.cpp
  src/hle_compat.cpp
  src/shader_asm.cpp
  src/cursor_files.cpp
  src/qol_features.cpp
  src/qol_runtime_bridge.cpp
  src/qol_console_hook.cpp
  src/garrison.cpp
  src/garrison_runtime.cpp
  src/fps_overlay.mm)
target_compile_features(ironcrown_port PUBLIC cxx_std_20)
if(APPLE)
  target_link_libraries(ironcrown_port PUBLIC "-framework Cocoa" "-framework QuartzCore")
endif()

# Register the platform/media HLE modules used by this PE. Steamworks and
# several legacy utility DLLs are not implemented here yet; the import audit
# and first runtime report will identify the exact compatibility work needed.
target_link_libraries(ironcrown_port PUBLIC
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

if(MFMTW_BUILD_SDK_ONLY)
  file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/qol_console_hook.cpp" _hook_src)
  string(REGEX MATCHALL "f_[0-9A-Fa-f]+_lifted" _lifted_syms "${_hook_src}")
  list(REMOVE_DUPLICATES _lifted_syms)
  set(_sdk_stub_body "// Auto-generated stub for linking ironcrown_port during SDK packaging.\nnamespace recomp { struct Ctx; namespace gen {\n")
  foreach(_sym IN LISTS _lifted_syms)
    string(APPEND _sdk_stub_body "void ${_sym}(::recomp::Ctx&) {}\n")
  endforeach()
  string(APPEND _sdk_stub_body "} }\n")
  set(_sdk_stub "${CMAKE_CURRENT_BINARY_DIR}/sdk_probe_stub.cpp")
  file(WRITE "${_sdk_stub}" "${_sdk_stub_body}")
  add_executable(ironcrown_sdk_probe "${_sdk_stub}")
  target_compile_features(ironcrown_sdk_probe PRIVATE cxx_std_20)
  if(APPLE)
    target_link_options(ironcrown_sdk_probe PRIVATE
      "-Wl,-force_load,$<TARGET_FILE:ironcrown_port>")
  endif()
  target_link_libraries(ironcrown_sdk_probe PRIVATE ironcrown_port)
else()
  if(NOT EXISTS "${MFMTW_LIFTED_DIR}/table.cpp")
    message(FATAL_ERROR
      "Lifted code is missing at ${MFMTW_LIFTED_DIR}. Run scripts/build-engine.sh first.")
  endif()

  recomp_add_lifted(mfmtw_lifted "${MFMTW_LIFTED_DIR}")
  add_executable(mod_for_mac_tw $<TARGET_OBJECTS:mfmtw_lifted>)
  target_compile_features(mod_for_mac_tw PRIVATE cxx_std_20)
  if(APPLE)
    target_link_options(mod_for_mac_tw PRIVATE
      "-Wl,-force_load,$<TARGET_FILE:ironcrown_port>")
  endif()
  target_link_libraries(mod_for_mac_tw PRIVATE ironcrown_port)
endif()
