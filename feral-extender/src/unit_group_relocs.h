#pragma once
// Unit-group bounds (0x1008817b0): the 160-entry {float x, z} stack array at -0x640(%rbp) grows to
// 2048 entries. Frame +0x3b00; every array displacement, the memset size and both rsp adjustments.

#include <cstddef>
#include <cstdint>

namespace mfmtw::feral::relocs {

#ifndef MFMTW_RELOC_ENTRY_DEFINED
#define MFMTW_RELOC_ENTRY_DEFINED
struct RelocEntry {
  uint64_t patch_va;
  uint32_t expected_u32;
  uint32_t new_u32;
};
#endif

inline constexpr RelocEntry kUnitGroupRelocs[] = {
    {0x1008817c0ULL, 0x618U, 0x4118U},  // subq $0x618, %rsp
    {0x1008817caULL, 0xfffff9c0U, 0xffffbec0U},  // leaq -0x640(%rbp), %rdi
    {0x1008817cfULL, 0x500U, 0x4000U},  // movl $0x500, %esi
    {0x1008818c9ULL, 0xfffff9c0U, 0xffffbec0U},  // movss %xmm0, -0x640(%rbp,%rcx,8)
    {0x1008818d2ULL, 0xfffff9c4U, 0xffffbec4U},  // movss %xmm1, -0x63c(%rbp,%rcx,8)
    {0x1008818f0ULL, 0xfffff9c8U, 0xffffbec8U},  // movss %xmm0, -0x638(%rbp,%rcx,8)
    {0x1008818f9ULL, 0xfffff9ccU, 0xffffbeccU},  // movss %xmm1, -0x634(%rbp,%rcx,8)
    {0x100881924ULL, 0xfffff9c0U, 0xffffbec0U},  // movss %xmm0, -0x640(%rbp,%rcx,8)
    {0x10088192dULL, 0xfffff9c4U, 0xffffbec4U},  // movss %xmm1, -0x63c(%rbp,%rcx,8)
    {0x100881965ULL, 0xfffff9c0U, 0xffffbec0U},  // movsd -0x640(%rbp,%rdi,8), %xmm1
    {0x100881971ULL, 0xfffff9c8U, 0xffffbec8U},  // movsd -0x638(%rbp,%rdi,8), %xmm0
    {0x10088197dULL, 0xfffff9d0U, 0xffffbed0U},  // movsd -0x630(%rbp,%rdi,8), %xmm1
    {0x100881989ULL, 0xfffff9d8U, 0xffffbed8U},  // movsd -0x628(%rbp,%rdi,8), %xmm0
    {0x100881995ULL, 0xfffff9e0U, 0xffffbee0U},  // movsd -0x620(%rbp,%rdi,8), %xmm1
    {0x1008819a1ULL, 0xfffff9e8U, 0xffffbee8U},  // movsd -0x618(%rbp,%rdi,8), %xmm0
    {0x1008819adULL, 0xfffff9f0U, 0xffffbef0U},  // movsd -0x610(%rbp,%rdi,8), %xmm1
    {0x1008819b9ULL, 0xfffff9f8U, 0xffffbef8U},  // movsd -0x608(%rbp,%rdi,8), %xmm0
    {0x1008819d2ULL, 0xfffff9c0U, 0xffffbec0U},  // leaq -0x640(,%rdi,8), %rdi
    {0x100881a35ULL, 0xfffff9c0U, 0xffffbec0U},  // movsd -0x640(%rbp,%rdx,8), %xmm4
    {0x100881a50ULL, 0xfffff9c8U, 0xffffbec8U},  // movsd -0x638(%rbp,%rdx,8), %xmm0
    {0x100881a7eULL, 0xfffff9c0U, 0xffffbec0U},  // movsd -0x640(%rbp,%rdx,8), %xmm4
    {0x100881b55ULL, 0xfffff9c0U, 0xffffbec0U},  // movss -0x640(%rbp,%rcx,8), %xmm7
    {0x100881b5fULL, 0xfffff9c4U, 0xffffbec4U},  // movss -0x63c(%rbp,%rcx,8), %xmm8
    {0x100881b8cULL, 0xfffff9c8U, 0xffffbec8U},  // movss -0x638(%rbp,%rcx,8), %xmm0
    {0x100881b99ULL, 0xfffff9ccU, 0xffffbeccU},  // movss -0x634(%rbp,%rcx,8), %xmm4
    {0x100881bcbULL, 0xfffff9c0U, 0xffffbec0U},  // movss -0x640(%rbp,%rcx,8), %xmm7
    {0x100881bd5ULL, 0xfffff9c4U, 0xffffbec4U},  // movss -0x63c(%rbp,%rcx,8), %xmm8
    {0x100881e8aULL, 0x618U, 0x4118U},  // addq $0x618, %rsp
};
inline constexpr size_t kUnitGroupRelocsCount = 28;

}  // namespace mfmtw::feral::relocs
