//===-- MahoragaFrameLowering.cpp - Frame Lowering for Mahoraga -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MahoragaFrameLowering.h"
#include "Mahoraga.h"
#include "MahoragaInstrInfo.h"
#include "MahoragaSubtarget.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/Target/TargetMachine.h"

using namespace llvm;

bool MahoragaFrameLowering::hasFPImpl(const MachineFunction &MF) const {
  return MF.getFrameInfo().hasVarSizedObjects() ||
         MF.getFunction().hasFnAttribute("frame-pointer");
}

StackOffset
MahoragaFrameLowering::getFrameIndexReference(const MachineFunction &MF, int FI,
                                              Register &FrameReg) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  uint64_t StackSize = MFI.getStackSize();
  int64_t RaPad = MFI.hasCalls() ? 8 : 0;
  int64_t Offset = MFI.getObjectOffset(FI) - RaPad;
  if (hasFP(MF)) {
    FrameReg = Mahoraga::R8;
    return StackOffset::getFixed(Offset);
  }
  FrameReg = Mahoraga::R2;
  return StackOffset::getFixed(Offset + static_cast<int64_t>(StackSize));
}

void MahoragaFrameLowering::emitPrologue(MachineFunction &MF,
                                         MachineBasicBlock &MBB) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
  MachineBasicBlock::iterator MBBI = MBB.begin();
  DebugLoc DL;

  // Always capture return PC from CSR_LINK (0x02) into ra (r1) on entry.
  BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_GET_LINK), Mahoraga::R1);

  bool NeedsRA = MFI.hasCalls();
  uint64_t StackSize = alignTo(MFI.getStackSize() + (NeedsRA ? 8 : 0),
                               getStackAlignment());

  if (StackSize > 0) {
    BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_ADDI), Mahoraga::R2)
        .addReg(Mahoraga::R2)
        .addImm(-static_cast<int64_t>(StackSize));
    if (NeedsRA) {
      BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_ST_D))
          .addReg(Mahoraga::R1)
          .addReg(Mahoraga::R2)
          .addImm(static_cast<int64_t>(StackSize) - 8);
    }
    if (hasFP(MF)) {
      BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_ADDI), Mahoraga::R8)
          .addReg(Mahoraga::R2)
          .addImm(static_cast<int64_t>(StackSize));
    }
  }
  MFI.setStackSize(StackSize);
}

void MahoragaFrameLowering::emitEpilogue(MachineFunction &MF,
                                         MachineBasicBlock &MBB) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
  MachineBasicBlock::iterator MBBI = MBB.getFirstTerminator();
  DebugLoc DL = MBBI != MBB.end() ? MBBI->getDebugLoc() : DebugLoc();

  uint64_t StackSize = MFI.getStackSize();
  if (StackSize > 0) {
    if (MFI.hasCalls()) {
      BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_LD_D), Mahoraga::R1)
          .addReg(Mahoraga::R2)
          .addImm(static_cast<int64_t>(StackSize) - 8);
    }
    BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_ADDI), Mahoraga::R2)
        .addReg(Mahoraga::R2)
        .addImm(static_cast<int64_t>(StackSize));
  }
}
