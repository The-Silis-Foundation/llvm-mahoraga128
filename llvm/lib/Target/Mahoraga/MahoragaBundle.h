//===-- MahoragaBundle.h - Shared 64-bit TTA bundle encoders ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
// Canonical 64-bit compact bundle encoders (G_BUNDLE_W=64, NUM_BUSES=4)
// matching rtl/core/mahoraga_core.vhd and docs/abi_mahoraga64.md.
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_MAHORAGA_MAHORAGABUNDLE_H
#define LLVM_LIB_TARGET_MAHORAGA_MAHORAGABUNDLE_H

#include <cstdint>

namespace llvm::MahoragaBundle {

static inline unsigned encodeG2(unsigned g3) {
  switch (g3) {
  case 0: return 0; // ALWAYS
  case 3: return 1; // B0
  case 4: return 2; // NB0
  case 7: return 3; // B1
  default: return 0;
  }
}

static inline uint64_t mkFmt00(unsigned r0, unsigned r1, unsigned w0,
                               unsigned g0, unsigned s0, unsigned d0,
                               unsigned g1, unsigned s1, unsigned d1,
                               uint64_t imm19, unsigned halt = 0) {
  uint64_t w = (0ULL << 62) | ((uint64_t)halt << 55) |
               ((uint64_t)(r0 & 31) << 50) | ((uint64_t)(r1 & 31) << 45) |
               ((uint64_t)(w0 & 31) << 40);
  w |= ((uint64_t)(g0 & 7) << 37) | ((uint64_t)(s0 & 7) << 34) |
       ((uint64_t)(d0 & 31) << 29);
  w |= ((uint64_t)(encodeG2(g1) & 3) << 27) | ((uint64_t)(s1 & 7) << 24) |
       ((uint64_t)(d1 & 31) << 19);
  w |= (imm19 & 0x7FFFFULL);
  return w;
}

static inline uint64_t mkFmt01(unsigned r0, unsigned r1, unsigned w0,
                               const unsigned g[4], const unsigned s[4],
                               const unsigned d[4], unsigned halt = 0) {
  uint64_t w = (1ULL << 62) | ((uint64_t)halt << 55) |
               ((uint64_t)(r0 & 31) << 50) | ((uint64_t)(r1 & 31) << 45) |
               ((uint64_t)(w0 & 31) << 40);
  for (int b = 0; b < 4; ++b) {
    unsigned sh = (3 - b) * 10;
    w |= ((uint64_t)(encodeG2(g[b]) & 3) << (sh + 8)) |
         ((uint64_t)(s[b] & 7) << (sh + 5)) |
         ((uint64_t)(d[b] & 31) << sh);
  }
  return w;
}

static inline uint64_t mkFmt10(unsigned r0, unsigned r1, unsigned w0,
                               unsigned s0, unsigned d0, uint64_t imm32,
                               unsigned halt = 0) {
  uint64_t w = (2ULL << 62) | ((uint64_t)halt << 55) |
               ((uint64_t)(r0 & 31) << 50) | ((uint64_t)(r1 & 31) << 45) |
               ((uint64_t)(w0 & 31) << 40);
  w |= ((uint64_t)(s0 & 7) << 37) | ((uint64_t)(d0 & 31) << 32) |
       (imm32 & 0xFFFFFFFFULL);
  return w;
}

static inline uint64_t nop() {
  unsigned z[4] = {};
  return mkFmt01(0, 0, 0, z, z, z, 0);
}

static inline uint64_t mov(unsigned rd, unsigned rs) {
  unsigned g[4] = {}, s[4] = {2, 0, 0, 0}, d[4] = {1, 0, 0, 0};
  return mkFmt01(rs, 0, rd, g, s, d);
}

static inline uint64_t li19(unsigned rd, int64_t imm) {
  return mkFmt00(0, 0, rd, 0, 1, 1, 0, 0, 0, static_cast<uint64_t>(imm));
}

static inline uint64_t li32(unsigned rd, int64_t imm) {
  return mkFmt10(0, 0, rd, 1, 1, static_cast<uint64_t>(imm));
}

} // namespace llvm::MahoragaBundle

#endif
