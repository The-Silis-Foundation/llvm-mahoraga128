//===-- MahoragaMCAsmInfo.cpp - Mahoraga Asm Properties -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MahoragaMCAsmInfo.h"
#include "llvm/TargetParser/Triple.h"

using namespace llvm;

MahoragaMCAsmInfo::MahoragaMCAsmInfo(const Triple &TT,
                                     const MCTargetOptions &Options)
    : MCAsmInfoELF(TT, Options) {
  IsLittleEndian = true;
  CodePointerSize = CalleeSaveStackSlotSize = 8;
  CommentString = "#";
  AlignmentIsInBytes = false;
  SupportsDebugInformation = false;
  Data16bitsDirective = "\t.half\t";
  Data32bitsDirective = "\t.word\t";
  Data64bitsDirective = "\t.dword\t";
  ZeroDirective = "\t.zero\t";
  AllowAtInName = true;
  UseIntegratedAssembler = true;
}
