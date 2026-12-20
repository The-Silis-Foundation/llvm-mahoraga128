//===-- MahoragaMCAsmInfo.h - Mahoraga Asm Info -----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_MAHORAGA_MCTARGETDESC_MAHORAGAMCASMINFO_H
#define LLVM_LIB_TARGET_MAHORAGA_MCTARGETDESC_MAHORAGAMCASMINFO_H

#include "llvm/MC/MCAsmInfoELF.h"

namespace llvm {
class Triple;

class MahoragaMCAsmInfo : public MCAsmInfoELF {
public:
  explicit MahoragaMCAsmInfo(const Triple &TT, const MCTargetOptions &Options);
};

} // namespace llvm

#endif
