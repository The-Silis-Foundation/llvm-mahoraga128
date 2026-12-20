//===-- MahoragaInstrInfo.cpp - Mahoraga Instruction Info -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MahoragaInstrInfo.h"
#include "Mahoraga.h"
#include "MahoragaSubtarget.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"

using namespace llvm;

#define GET_INSTRINFO_CTOR_DTOR
#include "MahoragaGenInstrInfo.inc"

MahoragaInstrInfo::MahoragaInstrInfo(const MahoragaSubtarget &STI)
    : MahoragaGenInstrInfo(STI, RI, Mahoraga::ADJCALLSTACKDOWN,
                           Mahoraga::ADJCALLSTACKUP, 0, Mahoraga::P_RET) {}

void MahoragaInstrInfo::copyPhysReg(MachineBasicBlock &MBB,
                                    MachineBasicBlock::iterator MI,
                                    const DebugLoc &DL, Register DestReg,
                                    Register SrcReg, bool KillSrc,
                                    bool RenamableDest,
                                    bool RenamableSrc) const {
  BuildMI(MBB, MI, DL, get(Mahoraga::P_MOV), DestReg)
      .addReg(SrcReg, getKillRegState(KillSrc));
}

void MahoragaInstrInfo::storeRegToStackSlot(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI, Register SrcReg,
    bool isKill, int FrameIndex, const TargetRegisterClass *RC, Register VReg,
    MachineInstr::MIFlag Flags) const {
  DebugLoc DL = MI != MBB.end() ? MI->getDebugLoc() : DebugLoc();
  BuildMI(MBB, MI, DL, get(Mahoraga::P_ST_D))
      .addReg(SrcReg, getKillRegState(isKill))
      .addFrameIndex(FrameIndex)
      .addImm(0);
}

void MahoragaInstrInfo::loadRegFromStackSlot(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI, Register DestReg,
    int FrameIndex, const TargetRegisterClass *RC, Register VReg,
    unsigned SubReg, MachineInstr::MIFlag Flags) const {
  DebugLoc DL = MI != MBB.end() ? MI->getDebugLoc() : DebugLoc();
  BuildMI(MBB, MI, DL, get(Mahoraga::P_LD_D), DestReg)
      .addFrameIndex(FrameIndex)
      .addImm(0);
}

unsigned MahoragaInstrInfo::insertBranch(MachineBasicBlock &MBB,
                                         MachineBasicBlock *TBB,
                                         MachineBasicBlock *FBB,
                                         ArrayRef<MachineOperand> Cond,
                                         const DebugLoc &DL,
                                         int *BytesAdded) const {
  assert(TBB && "insertBranch must not be told to insert a fallthrough");
  assert(Cond.empty() && "Conditional insertBranch not implemented");
  assert(!FBB && "Two-way insertBranch requires Cond");
  BuildMI(&MBB, DL, get(Mahoraga::P_BR)).addMBB(TBB);
  if (BytesAdded)
    *BytesAdded = 8;
  return 1;
}
