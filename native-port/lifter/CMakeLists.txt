cmake_minimum_required(VERSION 3.25)
project(MFMTWRecompLift LANGUAGES C CXX)
include(FetchContent)

if(NOT X86RECOMP_ROOT OR NOT EXISTS "${X86RECOMP_ROOT}/tools/lifter/CMakeLists.txt")
  message(FATAL_ERROR "Set X86RECOMP_ROOT to the pinned x86recomp checkout")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Build only the upstream PE lifter and the image parser it needs. This keeps
# the feasibility probe independent of the full SDL/Metal game runtime.
add_library(recomp_image STATIC
  "${X86RECOMP_ROOT}/src/runtime/guest_memory.cpp"
  "${X86RECOMP_ROOT}/src/runtime/pe_image.cpp"
  "${X86RECOMP_ROOT}/src/runtime/unwind.cpp"
  "${X86RECOMP_ROOT}/src/runtime/log.cpp")
target_include_directories(recomp_image PUBLIC "${X86RECOMP_ROOT}/src")
target_compile_features(recomp_image PUBLIC cxx_std_20)

add_subdirectory("${X86RECOMP_ROOT}/tools/lifter" "x86recomp-lifter")
