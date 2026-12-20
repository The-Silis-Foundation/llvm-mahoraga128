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
#include "MahoragaMachineFunctionInfo.h"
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

void MahoragaFrameLowering::determineCalleeSaves(MachineFunction &MF,
                                                 BitVector &SavedRegs,
                                                 RegScavenger *RS) const {
  TargetFrameLowering::determineCalleeSaves(MF, SavedRegs, RS);
  // ra (r1) is saved/restored explicitly in prologue/epilogue.
  // s0/fp (r8) is only saved explicitly when hasFP(MF) is true.
  SavedRegs.reset(Mahoraga::R1);
  if (hasFP(MF))
    SavedRegs.reset(Mahoraga::R8);
}

bool MahoragaFrameLowering::spillCalleeSavedRegisters(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
    ArrayRef<CalleeSavedInfo> CSI, const TargetRegisterInfo *TRI) const {
  const MachineFunction &MF = *MBB.getParent();
  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
  bool SaveFP = hasFP(MF);
  DebugLoc DL = MI != MBB.end() ? MI->getDebugLoc() : DebugLoc();
  for (const auto &CS : CSI) {
    Register Reg = CS.getReg();
    if (Reg == Mahoraga::R1 || (Reg == Mahoraga::R8 && SaveFP))
      continue;
    BuildMI(MBB, MI, DL, TII.get(Mahoraga::P_ST_D))
        .addReg(Reg, getKillRegState(true))
        .addFrameIndex(CS.getFrameIdx())
        .addImm(0);
  }
  return true;
}

bool MahoragaFrameLowering::restoreCalleeSavedRegisters(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
    MutableArrayRef<CalleeSavedInfo> CSI, const TargetRegisterInfo *TRI) const {
  const MachineFunction &MF = *MBB.getParent();
  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
  bool SaveFP = hasFP(MF);
  DebugLoc DL = MI != MBB.end() ? MI->getDebugLoc() : DebugLoc();
  for (const auto &CS : reverse(CSI)) {
    Register Reg = CS.getReg();
    if (Reg == Mahoraga::R1 || (Reg == Mahoraga::R8 && SaveFP))
      continue;
    BuildMI(MBB, MI, DL, TII.get(Mahoraga::P_LD_D), Reg)
        .addFrameIndex(CS.getFrameIdx())
        .addImm(0);
  }
  return true;
}

bool MahoragaFrameLowering::hasReservedCallFrame(
    const MachineFunction &MF) const {
  return !MF.getFrameInfo().hasVarSizedObjects();
}

MachineBasicBlock::iterator MahoragaFrameLowering::eliminateCallFramePseudoInstr(
    MachineFunction &MF, MachineBasicBlock &MBB,
    MachineBasicBlock::iterator MI) const {
  if (!hasReservedCallFrame(MF)) {
    int64_t Amount = MI->getOperand(0).getImm();
    if (Amount != 0) {
      if (MI->getOpcode() == Mahoraga::ADJCALLSTACKDOWN)
        Amount = -Amount;
      const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
      BuildMI(MBB, MI, MI->getDebugLoc(), TII.get(Mahoraga::P_ADDI),
              Mahoraga::R2)
          .addReg(Mahoraga::R2)
          .addImm(Amount);
    }
  }
  return MBB.erase(MI);
}

StackOffset
MahoragaFrameLowering::getFrameIndexReference(const MachineFunction &MF, int FI,
                                              Register &FrameReg) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  uint64_t StackSize = MFI.getStackSize();
  int64_t FixedPad = (MFI.hasCalls() ? 8 : 0) + (hasFP(MF) ? 8 : 0);
  int64_t Offset = MFI.getObjectOffset(FI);
  if (!MFI.isFixedObjectIndex(FI))
    Offset -= FixedPad;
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
  const auto *MHFI = MF.getInfo<MahoragaFunctionInfo>();
  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
  MachineBasicBlock::iterator MBBI = MBB.begin();
  DebugLoc DL;

  // Always capture return PC from CSR_LINK (0x02) into ra (r1) on entry.
  BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_GET_LINK), Mahoraga::R1);

  bool NeedsRA = MFI.hasCalls();
  bool NeedsFP = hasFP(MF);
  uint64_t VASave = MHFI->getVarArgsSaveSize();
  uint64_t FixedPad = (NeedsRA ? 8 : 0) + (NeedsFP ? 8 : 0);
  uint64_t BaseSize = std::max(MFI.getStackSize(), VASave);
  uint64_t StackSize = alignTo(BaseSize + FixedPad, getStackAlignment());

  if (StackSize > 0) {
    BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_ADDI), Mahoraga::R2)
        .addReg(Mahoraga::R2)
        .addImm(-static_cast<int64_t>(StackSize));
    if (NeedsRA) {
      BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_ST_D))
          .addReg(Mahoraga::R1)
          .addReg(Mahoraga::R2)
          .addImm(static_cast<int64_t>(StackSize - VASave) - 8);
    }
    if (NeedsFP) {
      int64_t FPOff =
          static_cast<int64_t>(StackSize - VASave) - (NeedsRA ? 16 : 8);
      BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_ST_D))
          .addReg(Mahoraga::R8)
          .addReg(Mahoraga::R2)
          .addImm(FPOff);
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
  const auto *MHFI = MF.getInfo<MahoragaFunctionInfo>();
  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
  MachineBasicBlock::iterator MBBI = MBB.getFirstTerminator();
  DebugLoc DL = MBBI != MBB.end() ? MBBI->getDebugLoc() : DebugLoc();

  uint64_t StackSize = MFI.getStackSize();
  uint64_t VASave = MHFI->getVarArgsSaveSize();
  bool NeedsRA = MFI.hasCalls();
  bool NeedsFP = hasFP(MF);
  if (StackSize > 0) {
    if (NeedsFP) {
      // Restore sp from fp before popping saved fp/ra (critical for
      // DYNAMIC_STACKALLOC / VLA / alloca functions where sp moved).
      BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_ADDI), Mahoraga::R2)
          .addReg(Mahoraga::R8)
          .addImm(-static_cast<int64_t>(StackSize));
      int64_t FPOff =
          static_cast<int64_t>(StackSize - VASave) - (NeedsRA ? 16 : 8);
      BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_LD_D), Mahoraga::R8)
          .addReg(Mahoraga::R2)
          .addImm(FPOff);
    }
    if (NeedsRA) {
      BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_LD_D), Mahoraga::R1)
          .addReg(Mahoraga::R2)
          .addImm(static_cast<int64_t>(StackSize - VASave) - 8);
    }
    BuildMI(MBB, MBBI, DL, TII.get(Mahoraga::P_ADDI), Mahoraga::R2)
        .addReg(Mahoraga::R2)
        .addImm(static_cast<int64_t>(StackSize));
  }
}
