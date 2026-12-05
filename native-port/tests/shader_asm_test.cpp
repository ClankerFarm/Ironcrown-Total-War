// Unit test for src/shader_asm.cpp: hand-written shaders (not game data)
// against tokens worked out from the D3D9 shader bytecode format.
#include "shader_asm.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int failures = 0;

void Expect(const char* name, const std::string& source, const std::vector<uint32_t>& want) {
  std::vector<uint32_t> got;
  std::string error;
  if (!mfmtw::AssembleShader(source, {}, &got, &error)) {
    std::printf("FAIL %s: %s\n", name, error.c_str());
    ++failures;
    return;
  }
  if (got != want) {
    std::printf("FAIL %s: tokens differ\n  got: ", name);
    for (uint32_t t : got) std::printf("%08X ", t);
    std::printf("\n want: ");
    for (uint32_t t : want) std::printf("%08X ", t);
    std::printf("\n");
    ++failures;
    return;
  }
  std::printf("ok   %s\n", name);
}

void ExpectError(const char* name, const std::string& source) {
  std::vector<uint32_t> got;
  std::string error;
  if (mfmtw::AssembleShader(source, {}, &got, &error)) {
    std::printf("FAIL %s: assembled, expected an error\n", name);
    ++failures;
    return;
  }
  std::printf("ok   %s (%s)\n", name, error.c_str());
}

}  // namespace

int main() {
  // vs_1_1: declarations, masks, swizzles, negation, a0-relative constants,
  // rasterizer outputs; SM1 instruction tokens carry no length.
  Expect("vs_1_1",
         "vs_1_1\n"
         "dcl_position0 v0\n"
         "dcl_normal0 v3\n"
         "mov r4, v0 ; comment\n"
         "#line 3 \"x.vsh\"\n"
         "dp3 r0.x, r5, -c[1]\n"
         "m4x3 r4, v0, c[a0.x + 20 + 2]\n"
         "mov oPos, r6\n"
         "exp oFog, r8.x\n",
         {0xFFFE0101, 0x0000001F, 0x80000000, 0x900F0000, 0x0000001F, 0x80000003, 0x900F0003,
          0x00000001, 0x800F0004, 0x90E40000, 0x00000008, 0x80010000, 0x80E40005, 0xA1E40001,
          0x00000015, 0x800F0004, 0x90E40000, 0xA0E42016, 0x00000001, 0xC00F0000, 0x80E40006,
          0x0000000E, 0xC00F0001, 0x80000008, 0x0000FFFF});
  // "vs .1 .1": the spelling the game's preprocessed sources use.
  Expect("vs dotted", "vs .1 .1\nmov oD0, v1\n",
         {0xFFFE0101, 0x00000001, 0xD00F0000, 0x90E40001, 0x0000FFFF});
  // ps_2_0: instruction lengths, sampler declarations, colour output.
  Expect("ps_2_0",
         "ps_2_0\n"
         "dcl t0.xy\n"
         "dcl_2d s0\n"
         "texld r0, t0, s0\n"
         "mov oC0, r0\n",
         {0xFFFF0200, 0x0200001F, 0x80000000, 0xB0030000, 0x0200001F, 0x90000000, 0xA00F0800,
          0x03000042, 0x800F0000, 0xB0E40000, 0xA0E40800, 0x02000001, 0x800F0800, 0x80E40000,
          0x0000FFFF});
  ExpectError("unknown instruction", "vs_1_1\nfoo r0, r1\n");
  ExpectError("undefined macro", "vs_1_1\nmov oD0, ALL_ONE\n");
  ExpectError("no version", "mov r0, r1\n");
  std::printf(failures ? "%d failure(s)\n" : "all passed\n", failures);
  return failures ? 1 : 0;
}
