//===-- Mahoraga.td - Describe the Mahoraga Target ---------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

include "llvm/Target/Target.td"

include "MahoragaRegisterInfo.td"
defm : RemapAllTargetPseudoPointerOperands<GPR>;
include "MahoragaCallingConv.td"
include "MahoragaInstrInfo.td"

def MahoragaInstrInfo : InstrInfo;

def : ProcessorModel<"generic", NoSchedModel, []>;

def Mahoraga : Target {
  let InstructionSet = MahoragaInstrInfo;
}
