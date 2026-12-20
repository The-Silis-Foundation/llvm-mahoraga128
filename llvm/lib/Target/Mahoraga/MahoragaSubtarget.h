//===-- MahoragaSubtarget.h - Define Subtarget for Mahoraga -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_MAHORAGA_MAHORAGASUBTARGET_H
#define LLVM_LIB_TARGET_MAHORAGA_MAHORAGASUBTARGET_H

#include "MahoragaFrameLowering.h"
#include "MahoragaISelLowering.h"
#include "MahoragaInstrInfo.h"
#include "llvm/CodeGen/SelectionDAGTargetInfo.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"

#define GET_SUBTARGETINFO_HEADER
#include "MahoragaGenSubtargetInfo.inc"

namespace llvm {

class MahoragaSubtarget : public MahoragaGenSubtargetInfo {
  MahoragaInstrInfo InstrInfo;
  MahoragaFrameLowering FrameLowering;
  MahoragaTargetLowering TLInfo;
  SelectionDAGTargetInfo TSInfo;

public:
  MahoragaSubtarget(const Triple &TT, StringRef CPU, StringRef FS,
                    const TargetMachine &TM);

  void ParseSubtargetFeatures(StringRef CPU, StringRef TuneCPU, StringRef FS);

  const MahoragaInstrInfo *getInstrInfo() const override { return &InstrInfo; }
  const MahoragaFrameLowering *getFrameLowering() const override {
    return &FrameLowering;
  }
  const MahoragaRegisterInfo *getRegisterInfo() const override {
    return &InstrInfo.getRegisterInfo();
  }
  const MahoragaTargetLowering *getTargetLowering() const override {
    return &TLInfo;
  }
  const SelectionDAGTargetInfo *getSelectionDAGInfo() const override {
    return &TSInfo;
  }
};

} // namespace llvm

#endif
