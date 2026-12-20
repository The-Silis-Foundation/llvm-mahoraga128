//===-- MahoragaMCTargetDesc.h - Mahoraga Target Descriptions ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_MAHORAGA_MCTARGETDESC_MAHORAGAMCTARGETDESC_H
#define LLVM_LIB_TARGET_MAHORAGA_MCTARGETDESC_MAHORAGAMCTARGETDESC_H

#include "llvm/Support/DataTypes.h"
#include <memory>

namespace llvm {
class MCAsmBackend;
class MCCodeEmitter;
class MCContext;
class MCInstrInfo;
class MCObjectTargetWriter;
class MCRegisterInfo;
class MCSubtargetInfo;
class MCTargetOptions;
class Target;

MCCodeEmitter *createMahoragaMCCodeEmitter(const MCInstrInfo &MCII,
                                           MCContext &Ctx);
MCAsmBackend *createMahoragaAsmBackend(const Target &T,
                                       const MCSubtargetInfo &STI,
                                       const MCRegisterInfo &MRI,
                                       const MCTargetOptions &Options);
std::unique_ptr<MCObjectTargetWriter>
createMahoragaELFObjectWriter(uint8_t OSABI, bool Is64Bit);

} // namespace llvm

#define GET_REGINFO_ENUM
#include "MahoragaGenRegisterInfo.inc"

#define GET_INSTRINFO_ENUM
#include "MahoragaGenInstrInfo.inc"

#endif
