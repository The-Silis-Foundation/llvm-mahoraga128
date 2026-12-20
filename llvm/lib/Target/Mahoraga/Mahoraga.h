//===-- Mahoraga.h - Top-level interface for Mahoraga -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_MAHORAGA_MAHORAGA_H
#define LLVM_LIB_TARGET_MAHORAGA_MAHORAGA_H

#include "MCTargetDesc/MahoragaMCTargetDesc.h"
#include "llvm/Support/CodeGen.h"

namespace llvm {
class FunctionPass;
class MahoragaTargetMachine;
class PassRegistry;

FunctionPass *createMahoragaISelDag(MahoragaTargetMachine &TM,
                                    CodeGenOptLevel OptLevel);
FunctionPass *createMahoragaExpandPseudoPass();
void initializeMahoragaExpandPseudoPass(PassRegistry &);
void initializeMahoragaDAGToDAGISelLegacyPass(PassRegistry &);

} // namespace llvm

#endif
