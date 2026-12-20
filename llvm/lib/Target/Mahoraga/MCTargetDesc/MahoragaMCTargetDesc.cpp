//===-- MahoragaMCTargetDesc.cpp - Mahoraga Target Descriptions -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MahoragaMCTargetDesc.h"
#include "MahoragaInstPrinter.h"
#include "MahoragaMCAsmInfo.h"
#include "TargetInfo/MahoragaTargetInfo.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCELFStreamer.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"

using namespace llvm;

#define GET_INSTRINFO_MC_DESC
#include "MahoragaGenInstrInfo.inc"

#define GET_REGINFO_MC_DESC
#include "MahoragaGenRegisterInfo.inc"

#define GET_SUBTARGETINFO_MC_DESC
#include "MahoragaGenSubtargetInfo.inc"

static MCInstrInfo *createMahoragaMCInstrInfo() {
  auto *X = new MCInstrInfo();
  InitMahoragaMCInstrInfo(X);
  return X;
}

static MCRegisterInfo *createMahoragaMCRegisterInfo(const Triple &) {
  auto *X = new MCRegisterInfo();
  InitMahoragaMCRegisterInfo(X, Mahoraga::R1);
  return X;
}

static MCSubtargetInfo *
createMahoragaMCSubtargetInfo(const Triple &TT, StringRef CPU, StringRef FS) {
  if (CPU.empty())
    CPU = "generic";
  return createMahoragaMCSubtargetInfoImpl(TT, CPU, /*TuneCPU=*/CPU, FS);
}

static MCAsmInfo *createMahoragaMCAsmInfo(const MCRegisterInfo &,
                                          const Triple &TT,
                                          const MCTargetOptions &Options) {
  return new MahoragaMCAsmInfo(TT, Options);
}

static MCInstPrinter *createMahoragaMCInstPrinter(const Triple &,
                                                  unsigned,
                                                  const MCAsmInfo &MAI,
                                                  const MCInstrInfo &MII,
                                                  const MCRegisterInfo &MRI) {
  return new MahoragaInstPrinter(MAI, MII, MRI);
}

namespace {
class MahoragaTargetELFStreamer : public MCTargetStreamer {
  MCELFStreamer &ELFStreamer;
public:
  MahoragaTargetELFStreamer(MCStreamer &S)
      : MCTargetStreamer(S), ELFStreamer(static_cast<MCELFStreamer &>(S)) {}
  void finish() override {
    ELFStreamer.getWriter().setELFHeaderEFlags(ELF::EF_MAHORAGA_B64);
  }
};
} // namespace

static MCTargetStreamer *
createMahoragaObjectTargetStreamer(MCStreamer &S, const MCSubtargetInfo &) {
  return new MahoragaTargetELFStreamer(S);
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeMahoragaTargetMC() {
  Target &T = getTheMahoraga64Target();
  TargetRegistry::RegisterMCAsmInfo(T, createMahoragaMCAsmInfo);
  TargetRegistry::RegisterMCInstrInfo(T, createMahoragaMCInstrInfo);
  TargetRegistry::RegisterMCRegInfo(T, createMahoragaMCRegisterInfo);
  TargetRegistry::RegisterMCSubtargetInfo(T, createMahoragaMCSubtargetInfo);
  TargetRegistry::RegisterMCCodeEmitter(T, createMahoragaMCCodeEmitter);
  TargetRegistry::RegisterMCAsmBackend(T, createMahoragaAsmBackend);
  TargetRegistry::RegisterMCInstPrinter(T, createMahoragaMCInstPrinter);
  TargetRegistry::RegisterObjectTargetStreamer(
      T, createMahoragaObjectTargetStreamer);
}
