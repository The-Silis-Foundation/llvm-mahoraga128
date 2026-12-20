//===-- MahoragaSubtarget.cpp - Mahoraga Subtarget Info -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MahoragaSubtarget.h"

using namespace llvm;

#define DEBUG_TYPE "mahoraga-subtarget"

#define GET_SUBTARGETINFO_TARGET_DESC
#define GET_SUBTARGETINFO_CTOR
#include "MahoragaGenSubtargetInfo.inc"

MahoragaSubtarget::MahoragaSubtarget(const Triple &TT, StringRef CPU,
                                     StringRef FS, const TargetMachine &TM)
    : MahoragaGenSubtargetInfo(TT, CPU.empty() ? "generic" : CPU,
                               CPU.empty() ? "generic" : CPU, FS),
      InstrInfo(*this), FrameLowering(*this), TLInfo(TM, *this) {}
