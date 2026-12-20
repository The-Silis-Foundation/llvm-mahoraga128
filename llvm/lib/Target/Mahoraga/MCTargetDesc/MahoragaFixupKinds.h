//===-- MahoragaFixupKinds.h - Mahoraga Specific Fixup Entries --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_MAHORAGA_MCTARGETDESC_MAHORAGAFIXUPKINDS_H
#define LLVM_LIB_TARGET_MAHORAGA_MCTARGETDESC_MAHORAGAFIXUPKINDS_H

#include "llvm/MC/MCFixup.h"

namespace llvm::Mahoraga {
enum Fixups {
  fixup_mahoraga_imm19_s = FirstTargetFixupKind,
  fixup_mahoraga_imm19_pcrel,
  fixup_mahoraga_imm32_s,
  fixup_mahoraga_abs_lo32,
  fixup_mahoraga_abs_hi32,
  fixup_mahoraga_call,
  fixup_mahoraga_jump,
  fixup_mahoraga_pcrel_hi32,
  fixup_mahoraga_pcrel_lo32,
  LastTargetFixupKind,
  NumTargetFixupKinds = LastTargetFixupKind - FirstTargetFixupKind
};
} // namespace llvm::Mahoraga

#endif
