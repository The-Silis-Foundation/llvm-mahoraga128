//===-- MahoragaRegisterInfo.cpp - Mahoraga Register Info -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MahoragaRegisterInfo.h"
#include "Mahoraga.h"
#include "MahoragaSubtarget.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/TargetFrameLowering.h"
#include "llvm/CodeGen/TargetInstrInfo.h"

using namespace llvm;

#define GET_REGINFO_TARGET_DESC
#include "MahoragaGenRegisterInfo.inc"

MahoragaRegisterInfo::MahoragaRegisterInfo()
    : MahoragaGenRegisterInfo(Mahoraga::R1) {}

const MCPhysReg *
MahoragaRegisterInfo::getCalleeSavedRegs(const MachineFunction *MF) const {
  return CSR_Mahoraga64_SaveList;
}

const uint32_t *
MahoragaRegisterInfo::getCallPreservedMask(const MachineFunction &MF,
                                           CallingConv::ID CC) const {
  return CSR_Mahoraga64_RegMask;
}

BitVector MahoragaRegisterInfo::getReservedRegs(const MachineFunction &MF) const {
  BitVector Reserved(getNumRegs());
  Reserved.set(Mahoraga::R0); // zero (CSR_RF_SINK=0x40)
  Reserved.set(Mahoraga::R1); // ra
  Reserved.set(Mahoraga::R2); // sp
  Reserved.set(Mahoraga::R3); // gp
  Reserved.set(Mahoraga::R4); // tp
  Reserved.set(Mahoraga::R5); // t0 (post-RA lowering scratch)
  Reserved.set(Mahoraga::R6); // t1 (post-RA lowering scratch)
  Reserved.set(Mahoraga::B0);
  Reserved.set(Mahoraga::B1);
  if (MF.getSubtarget().getFrameLowering()->hasFP(MF))
    Reserved.set(Mahoraga::R8); // s0/fp
  return Reserved;
}

bool MahoragaRegisterInfo::eliminateFrameIndex(MachineBasicBlock::iterator II,
                                               int SPAdj, unsigned FIOperandNum,
                                               RegScavenger *RS) const {
  MachineInstr &MI = *II;
  MachineFunction &MF = *MI.getParent()->getParent();
  int FI = MI.getOperand(FIOperandNum).getIndex();

  Register FrameReg;
  StackOffset Off = MF.getSubtarget().getFrameLowering()->getFrameIndexReference(
      MF, FI, FrameReg);
  int64_t Offset = Off.getFixed() + SPAdj;

  MI.getOperand(FIOperandNum).ChangeToRegister(FrameReg, false);
  if (FIOperandNum + 1 < MI.getNumOperands() &&
      MI.getOperand(FIOperandNum + 1).isImm()) {
    Offset += MI.getOperand(FIOperandNum + 1).getImm();
    MI.getOperand(FIOperandNum + 1).setImm(Offset);
  }
  return false;
}

Register MahoragaRegisterInfo::getFrameRegister(const MachineFunction &MF) const {
  return MF.getSubtarget().getFrameLowering()->hasFP(MF) ? Mahoraga::R8
                                                         : Mahoraga::R2;
}
