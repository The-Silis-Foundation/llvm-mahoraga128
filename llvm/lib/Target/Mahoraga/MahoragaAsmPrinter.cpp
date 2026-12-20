//===-- MahoragaAsmPrinter.cpp - Mahoraga LLVM assembly writer ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/MahoragaFixupKinds.h"
#include "Mahoraga.h"
#include "MahoragaBundle.h"
#include "MahoragaTargetMachine.h"
#include "TargetInfo/MahoragaTargetInfo.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineConstantPool.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/CodeGen/MachineModuleInfo.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"

using namespace llvm;
using namespace llvm::MahoragaBundle;

#define DEBUG_TYPE "asm-printer"

namespace {
class MahoragaAsmPrinter : public AsmPrinter {
  unsigned Scratch0 = 5; // t0 (r5) reserved
  unsigned Scratch1 = 6; // t1 (r6) reserved
  unsigned LabelCounter = 0;

  unsigned regNum(Register R) const {
    return TM.getMCRegisterInfo().getEncodingValue(R);
  }

  void emitW(uint64_t W) {
    MCInst MI;
    MI.setOpcode(Mahoraga::BUNDLE64);
    MI.addOperand(MCOperand::createImm(static_cast<int64_t>(W)));
    OutStreamer->emitInstruction(MI, getSubtargetInfo());
  }

  void emitWF(uint64_t W, unsigned FK, const MCExpr *E) {
    MCInst MI;
    MI.setOpcode(Mahoraga::BUNDLE64_FIXUP);
    MI.addOperand(MCOperand::createImm(static_cast<int64_t>(W)));
    MI.addOperand(MCOperand::createImm(FK));
    MI.addOperand(MCOperand::createExpr(E));
    OutStreamer->emitInstruction(MI, getSubtargetInfo());
  }

  void emitNop() { emitW(nop()); }

  void emitLi(unsigned Rd, int64_t Imm) {
    if (isInt<19>(Imm)) {
      emitW(li19(Rd, Imm));
    } else if (isInt<32>(Imm)) {
      emitW(li32(Rd, Imm));
    } else {
      // Full 64-bit constant: (hi32 << 32) | (uint32_t)lo32
      int32_t Hi = static_cast<int32_t>(Imm >> 32);
      uint32_t Lo = static_cast<uint32_t>(Imm & 0xFFFFFFFFULL);
      emitW(li32(Rd, Hi));
      unsigned g[4] = {};
      unsigned sA[4] = {0, 2 /*RFR1=Rd*/, 0, 0}, dA[4] = {0, 20 /*SHIFT0.A*/, 0, 0};
      emitW(mkFmt01(0, Rd, 0, g, sA, dA));
      emitW(li19(Scratch1, 32));
      unsigned sT[4] = {0, 0, 2 /*RFR0=Scratch1*/, 0}, dT[4] = {0, 0, 5 /*SLL*/, 0};
      emitW(mkFmt01(Scratch1, 0, 0, g, sT, dT));
      emitNop();
      unsigned sR[4] = {0, 5 /*SHIFT0.RES*/, 0, 0}, dR[4] = {0, 1 /*RFW0=Rd*/, 0, 0};
      emitW(mkFmt01(0, 0, Rd, g, sR, dR));
      if (Lo != 0) {
        emitW(li32(Scratch1, static_cast<int32_t>(Lo)));
        if (Lo & 0x80000000U) {
          emitW(li19(Scratch0, 32));
          unsigned sSL[4] = {0, 0, 2 /*RFR0=Scratch0*/, 0}, dSL[4] = {0, 0, 5 /*SLL*/, 0};
          unsigned sSR[4] = {0, 0, 2 /*RFR0=Scratch0*/, 0}, dSR[4] = {0, 0, 6 /*SRL*/, 0};
          emitW(mkFmt01(0, Scratch1, 0, g, sA, dA));
          emitW(mkFmt01(Scratch0, 0, 0, g, sSL, dSL));
          emitNop();
          emitW(mkFmt01(0, 0, Scratch1, g, sR, dR));
          emitW(mkFmt01(0, Scratch1, 0, g, sA, dA));
          emitW(mkFmt01(Scratch0, 0, 0, g, sSR, dSR));
          emitNop();
          emitW(mkFmt01(0, 0, Scratch1, g, sR, dR));
        }
        emitAluRR(Rd, Rd, Scratch1, 12 /*OR*/);
      }
    }
  }

  void emitAluRR(unsigned Rd, unsigned Rs1, unsigned Rs2, unsigned AluDst) {
    unsigned g[4] = {};
    unsigned sA[4] = {2, 0, 0, 0}, dA[4] = {3 /*ALU0.A*/, 0, 0, 0};
    unsigned sT[4] = {2, 0, 0, 0}, dT[4] = {AluDst, 0, 0, 0};
    unsigned sR[4] = {4 /*ALU0.RES*/, 0, 0, 0}, dR[4] = {1 /*RFW0*/, 0, 0, 0};
    emitW(mkFmt01(Rs1, 0, 0, g, sA, dA));
    emitW(mkFmt01(Rs2, 0, 0, g, sT, dT));
    emitNop();
    emitW(mkFmt01(0, 0, Rd, g, sR, dR));
  }

  void emitShiftRR(unsigned Rd, unsigned Rs1, unsigned Rs2, unsigned ShfDst) {
    unsigned g[4] = {};
    unsigned sA[4] = {0, 2 /*RFR1*/, 0, 0}, dA[4] = {0, 20 /*SHIFT0.A*/, 0, 0};
    unsigned sT[4] = {0, 0, 2 /*RFR0*/, 0}, dT[4] = {0, 0, ShfDst, 0};
    unsigned sR[4] = {0, 5 /*SHIFT0.RES*/, 0, 0}, dR[4] = {0, 1 /*RFW0*/, 0, 0};
    emitW(mkFmt01(0, Rs1, 0, g, sA, dA));
    emitW(mkFmt01(Rs2, 0, 0, g, sT, dT));
    emitNop();
    emitW(mkFmt01(0, 0, Rd, g, sR, dR));
  }

  void emitMulRR(unsigned Rd, unsigned Rs1, unsigned Rs2) {
    unsigned g[4] = {};
    unsigned sA[4] = {0, 0, 0, 2 /*RFR0*/}, dA[4] = {0, 0, 0, 3 /*MUL0.A*/};
    unsigned sT[4] = {0, 0, 0, 2 /*RFR0*/}, dT[4] = {0, 0, 0, 4 /*MUL0.TRIG_MUL*/};
    unsigned sR[4] = {0, 0, 0, 5 /*MUL0.RES*/}, dR[4] = {0, 0, 0, 1 /*RFW0*/};
    emitW(mkFmt01(Rs1, 0, 0, g, sA, dA));
    emitW(mkFmt01(Rs2, 0, 0, g, sT, dT));
    emitNop();
    emitNop();
    emitW(mkFmt01(0, 0, Rd, g, sR, dR));
  }

  void emitLoad(unsigned Rd, unsigned Base, int64_t Off, unsigned LsuDst) {
    unsigned EffBase = Base;
    if (Off != 0) {
      emitLi(Scratch0, Off);
      emitAluRR(Scratch0, Base, Scratch0, 5 /*ADD*/);
      EffBase = Scratch0;
    }
    unsigned g[4] = {};
    unsigned sA[4] = {2, 0, 0, 0}, dA[4] = {20 /*LSU0.ADDR*/, 0, 0, 0};
    unsigned sT[4] = {0, 0, 0, 2 /*RFR0=zero*/}, dT[4] = {0, 0, 0, LsuDst};
    unsigned sR[4] = {6 /*LSU0.RDATA*/, 0, 0, 0}, dR[4] = {1 /*RFW0*/, 0, 0, 0};
    emitW(mkFmt01(EffBase, 0, 0, g, sA, dA));
    emitW(mkFmt01(0, 0, 0, g, sT, dT));
    emitNop();
    emitNop();
    emitW(mkFmt01(0, 0, Rd, g, sR, dR));
  }

  void emitStore(unsigned Val, unsigned Base, int64_t Off, unsigned LsuDst) {
    unsigned EffBase = Base;
    if (Off != 0) {
      emitLi(Scratch0, Off);
      emitAluRR(Scratch0, Base, Scratch0, 5 /*ADD*/);
      EffBase = Scratch0;
    }
    unsigned g[4] = {};
    unsigned sA[4] = {2 /*RFR0*/, 2 /*RFR1*/, 0, 0};
    unsigned dA[4] = {20 /*LSU0.ADDR*/, 27 /*LSU0.WDATA*/, 0, 0};
    unsigned sT[4] = {0, 0, 0, 2 /*RFR0=zero*/}, dT[4] = {0, 0, 0, LsuDst};
    emitW(mkFmt01(EffBase, Val, 0, g, sA, dA));
    emitW(mkFmt01(0, 0, 0, g, sT, dT));
  }

  void emitCmp(unsigned Rd, unsigned Rs1, unsigned Rs2, int64_t CC) {
    unsigned AluDst = 15; // CMP_EQ
    bool Invert = false;
    switch (CC) {
    case 0: AluDst = 15; break; // EQ
    case 1: AluDst = 15; Invert = true; break; // NE
    case 2: AluDst = 16; break; // LTU
    case 3: AluDst = 17; break; // LTS
    case 4: AluDst = 25; break; // GTU
    case 5: AluDst = 26; break; // GTS
    case 6: AluDst = 25; Invert = true; break; // LEU = !GTU
    case 7: AluDst = 26; Invert = true; break; // LES = !GTS
    case 8: AluDst = 16; Invert = true; break; // GEU = !LTU
    case 9: AluDst = 17; Invert = true; break; // GES = !LTS
    default: break;
    }
    emitAluRR(Rd, Rs1, Rs2, AluDst);
    if (Invert) {
      emitW(li19(Scratch1, 1));
      emitAluRR(Rd, Rd, Scratch1, 13 /*XOR*/);
    }
  }

  const MCExpr *getSymExpr(const MachineOperand &MO) {
    MCSymbol *Sym = nullptr;
    if (MO.isGlobal())
      Sym = getSymbol(MO.getGlobal());
    else if (MO.isSymbol())
      Sym = GetExternalSymbolSymbol(MO.getSymbolName());
    else if (MO.isCPI())
      Sym = GetCPISymbol(MO.getIndex());
    else if (MO.isBlockAddress())
      Sym = GetBlockAddressSymbol(MO.getBlockAddress());
    else if (MO.isMBB())
      Sym = MO.getMBB()->getSymbol();
    const MCExpr *E = MCSymbolRefExpr::create(Sym, OutContext);
    if ((MO.isGlobal() || MO.isBlockAddress()) && MO.getOffset() != 0)
      E = MCBinaryExpr::createAdd(
          E, MCConstantExpr::create(MO.getOffset(), OutContext), OutContext);
    return E;
  }

public:
  static char ID;
  MahoragaAsmPrinter(TargetMachine &TM, std::unique_ptr<MCStreamer> Streamer)
      : AsmPrinter(TM, std::move(Streamer), ID) {}

  StringRef getPassName() const override { return "Mahoraga Assembly Printer"; }

  bool PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                       const char *ExtraCode, raw_ostream &OS) override {
    const MachineOperand &MO = MI->getOperand(OpNo);
    if (MO.isReg()) {
      static const char *const kNames[32] = {
          "zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2",
          "s0",   "s1", "a0", "a1", "a2", "a3", "a4", "a5",
          "a6",   "a7", "s2", "s3", "s4", "s5", "s6", "s7",
          "s8",   "s9", "s10","s11","t3", "t4", "t5", "t6"};
      unsigned R = regNum(MO.getReg());
      OS << (R < 32 ? kNames[R] : "zero");
      return false;
    }
    if (MO.isImm()) {
      OS << MO.getImm();
      return false;
    }
    return AsmPrinter::PrintAsmOperand(MI, OpNo, ExtraCode, OS);
  }

  void emitInstruction(const MachineInstr *MI) override {
    switch (MI->getOpcode()) {
    case Mahoraga::BUNDLE64:
      emitW(static_cast<uint64_t>(MI->getOperand(0).getImm()));
      return;
    case Mahoraga::P_NOP:
      emitNop();
      return;
    case Mahoraga::P_MOV:
      emitW(mov(regNum(MI->getOperand(0).getReg()),
                regNum(MI->getOperand(1).getReg())));
      return;
    case Mahoraga::P_LI:
      emitLi(regNum(MI->getOperand(0).getReg()), MI->getOperand(1).getImm());
      return;
    case Mahoraga::P_LGA:
      emitWF(mkFmt10(0, 0, regNum(MI->getOperand(0).getReg()), 1, 1, 0),
             Mahoraga::fixup_mahoraga_abs_lo32, getSymExpr(MI->getOperand(1)));
      return;
    case Mahoraga::P_GET_LINK: {
      unsigned Rd = regNum(MI->getOperand(0).getReg());
      emitW(mkFmt00(0, 0, 0, 0, 1, 27 /*CSR_RD*/, 0, 0, 0, 2 /*CSR_LINK*/));
      unsigned g[4] = {}, s[4] = {7 /*GCU0.CSR*/, 0, 0, 0}, d[4] = {1, 0, 0, 0};
      emitW(mkFmt01(0, 0, Rd, g, s, d));
      return;
    }
    case Mahoraga::P_ADD: emitAluRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 5); return;
    case Mahoraga::P_SUB: emitAluRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 6); return;
    case Mahoraga::P_AND: emitAluRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 11); return;
    case Mahoraga::P_OR:  emitAluRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 12); return;
    case Mahoraga::P_XOR: emitAluRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 13); return;
    case Mahoraga::P_SLL: emitShiftRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 5); return;
    case Mahoraga::P_SRL: emitShiftRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 6); return;
    case Mahoraga::P_SRA: emitShiftRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 7); return;
    case Mahoraga::P_MUL: emitMulRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg())); return;
    case Mahoraga::P_ADDI: {
      unsigned Rd = regNum(MI->getOperand(0).getReg());
      unsigned Rs = regNum(MI->getOperand(1).getReg());
      int64_t Imm = MI->getOperand(2).getImm();
      if (Imm == 0) {
        if (Rd != Rs) emitW(mov(Rd, Rs));
      } else {
        emitLi(Scratch0, Imm);
        emitAluRR(Rd, Rs, Scratch0, 5 /*ADD*/);
      }
      return;
    }
    case Mahoraga::P_LD_B:  emitLoad(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 15); return;
    case Mahoraga::P_LD_BU: emitLoad(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 16); return;
    case Mahoraga::P_LD_H:  emitLoad(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 17); return;
    case Mahoraga::P_LD_HU: emitLoad(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 18); return;
    case Mahoraga::P_LD_W:  emitLoad(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 19); return;
    case Mahoraga::P_LD_WU: {
      unsigned Rd = regNum(MI->getOperand(0).getReg());
      emitLoad(Rd, regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 19);
      emitLi(Scratch1, 0x00000000FFFFFFFFLL);
      emitAluRR(Rd, Rd, Scratch1, 11 /*AND*/);
      return;
    }
    case Mahoraga::P_LD_D:  emitLoad(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 23); return;
    case Mahoraga::P_ST_B:  emitStore(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 20); return;
    case Mahoraga::P_ST_H:  emitStore(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 21); return;
    case Mahoraga::P_ST_W:  emitStore(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 22); return;
    case Mahoraga::P_ST_D:  emitStore(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 24); return;
    case Mahoraga::P_CMP:
      emitCmp(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()),
              regNum(MI->getOperand(2).getReg()), MI->getOperand(3).getImm());
      return;
    case Mahoraga::P_SELECT: {
      unsigned Rd = regNum(MI->getOperand(0).getReg());
      unsigned C = regNum(MI->getOperand(1).getReg());
      unsigned TV = regNum(MI->getOperand(2).getReg());
      unsigned FV = regNum(MI->getOperand(3).getReg());
      unsigned g0[4] = {}, s0[4] = {2, 0, 0, 0}, d0[4] = {23 /*B0*/, 0, 0, 0};
      emitW(mkFmt01(C, 0, 0, g0, s0, d0));
      unsigned gT[4] = {3 /*B0*/, 0, 0, 0}, sT[4] = {2, 0, 0, 0}, dT[4] = {1, 0, 0, 0};
      emitW(mkFmt01(TV, 0, Rd, gT, sT, dT));
      unsigned gF[4] = {4 /*NB0*/, 0, 0, 0};
      emitW(mkFmt01(FV, 0, Rd, gF, sT, dT));
      return;
    }
    case Mahoraga::P_BR:
      emitWF(mkFmt10(0, 0, 0, 1, 30 /*JUMP*/, 0),
             Mahoraga::fixup_mahoraga_jump, getSymExpr(MI->getOperand(0)));
      return;
    case Mahoraga::P_BRCC: {
      unsigned Rs1 = regNum(MI->getOperand(0).getReg());
      unsigned Rs2 = regNum(MI->getOperand(1).getReg());
      int64_t CC = MI->getOperand(2).getImm();
      emitCmp(Scratch0, Rs1, Rs2, CC);
      unsigned g[4] = {}, s[4] = {2, 0, 0, 0}, d[4] = {23 /*B0*/, 0, 0, 0};
      emitW(mkFmt01(Scratch0, 0, 0, g, s, d));
      emitWF(mkFmt10(0, 0, Scratch1, 1, 1, 0),
             Mahoraga::fixup_mahoraga_abs_lo32, getSymExpr(MI->getOperand(3)));
      emitW(mkFmt00(Scratch1, 0, 0, 3 /*B0*/, 2 /*RFR0*/, 30 /*JUMP*/, 0, 0, 0, 0));
      return;
    }
    case Mahoraga::P_CALL:
      emitWF(mkFmt10(0, 0, 0, 1, 31 /*CALL*/, 0),
             Mahoraga::fixup_mahoraga_call, getSymExpr(MI->getOperand(0)));
      return;
    case Mahoraga::P_CALL_REG:
      emitW(mkFmt00(regNum(MI->getOperand(0).getReg()), 0, 0, 0, 2, 31 /*CALL*/, 0, 0, 0, 0));
      return;
    case Mahoraga::P_RET:
      emitW(mkFmt00(1 /*ra*/, 0, 0, 0, 2, 30 /*JUMP*/, 0, 0, 0, 0));
      return;
    case Mahoraga::P_ATOMIC_SWAP_D:
    case Mahoraga::P_ATOMIC_ADD_D: {
      unsigned Rd = regNum(MI->getOperand(0).getReg());
      unsigned Addr = regNum(MI->getOperand(1).getReg());
      unsigned Val = regNum(MI->getOperand(2).getReg());
      MCSymbol *Loop = OutContext.createTempSymbol("mhg_amo", LabelCounter++);
      OutStreamer->emitLabel(Loop);
      unsigned g[4] = {};
      unsigned sA[4] = {2, 0, 0, 0}, dA[4] = {20, 0, 0, 0};
      unsigned sLR[4] = {0, 0, 0, 2}, dLR[4] = {0, 0, 0, 27 /*LR_D*/};
      unsigned sR[4] = {6, 0, 0, 0}, dR[4] = {1, 0, 0, 0};
      emitW(mkFmt01(Addr, 0, 0, g, sA, dA));
      emitW(mkFmt01(0, 0, 0, g, sLR, dLR));
      emitNop();
      emitNop();
      emitW(mkFmt01(0, 0, Rd, g, sR, dR));
      unsigned NewReg = Val;
      if (MI->getOpcode() == Mahoraga::P_ATOMIC_ADD_D) {
        emitAluRR(Scratch0, Rd, Val, 5 /*ADD*/);
        NewReg = Scratch0;
      }
      unsigned sW[4] = {2, 2, 0, 0}, dW[4] = {20, 27 /*WDATA*/, 0, 0};
      unsigned sSC[4] = {0, 0, 0, 2}, dSC[4] = {0, 0, 0, 28 /*SC_D*/};
      emitW(mkFmt01(Addr, NewReg, 0, g, sW, dW));
      emitW(mkFmt01(0, 0, 0, g, sSC, dSC));
      emitNop();
      emitNop();
      emitW(mkFmt01(0, 0, Scratch1, g, sR, dR));
      unsigned sB[4] = {2, 0, 0, 0}, dB[4] = {23 /*B0*/, 0, 0, 0};
      emitW(mkFmt01(Scratch1, 0, 0, g, sB, dB));
      const MCExpr *LE = MCSymbolRefExpr::create(Loop, OutContext);
      emitWF(mkFmt10(0, 0, Scratch1, 1, 1, 0), Mahoraga::fixup_mahoraga_abs_lo32, LE);
      emitW(mkFmt00(Scratch1, 0, 0, 3 /*B0*/, 2, 30 /*JUMP*/, 0, 0, 0, 0));
      return;
    }
    default:
      llvm_unreachable("unhandled Mahoraga instruction in AsmPrinter");
    }
  }
};
char MahoragaAsmPrinter::ID = 0;
} // namespace

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeMahoragaAsmPrinter() {
  RegisterAsmPrinter<MahoragaAsmPrinter> X(getTheMahoraga64Target());
}
