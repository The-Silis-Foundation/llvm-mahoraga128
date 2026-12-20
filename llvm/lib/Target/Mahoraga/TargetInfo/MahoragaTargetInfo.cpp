//===-- MahoragaTargetInfo.cpp - Mahoraga Target Implementation -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "TargetInfo/MahoragaTargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"

using namespace llvm;

Target &llvm::getTheMahoraga64Target() {
  static Target TheMahoraga64Target;
  return TheMahoraga64Target;
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeMahoragaTargetInfo() {
  RegisterTarget<Triple::mahoraga64> X(getTheMahoraga64Target(), "mahoraga64",
                                       "64-bit Mahoraga TTA-SWAR", "Mahoraga");
}
