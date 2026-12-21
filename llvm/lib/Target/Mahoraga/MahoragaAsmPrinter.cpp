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
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Compiler.h"

using namespace llvm;
using namespace llvm::MahoragaBundle;

#define DEBUG_TYPE "asm-printer"

static cl::opt<bool> EnablePacketizer(
    "mahoraga-enable-packetizer",
    cl::init(true),
    cl::desc("Enable Mahoraga multi-slot TTA move packetizer"));
static cl::opt<unsigned> AluLatency(
    "mahoraga-alu-latency",
    cl::init(2),
    cl::desc("ALU0 pipeline latency in cycles (1 or 2)"));
static cl::opt<bool> EnableBypass(
    "mahoraga-enable-bypass",
    cl::init(true),
    cl::desc("Enable single-consumer FU-to-FU direct bypassing via kill flags"));
static cl::opt<bool> EnableIfCvt(
    "mahoraga-enable-ifcvt",
    cl::init(true),
    cl::desc("Enable BOOL_RF guarded move lowering and P_CMP->B0 fusion"));

namespace {
class MahoragaAsmPrinter : public AsmPrinter {
  unsigned Scratch0 = 5; // t0 (r5) reserved
  unsigned Scratch1 = 6; // t1 (r6) reserved
  unsigned LabelCounter = 0;

  // Intra-basic-block operand-latch tracker (reset at every BB/call/branch/asm).
  // Matches synchronous read-before-write semantics in mahoraga_core.vhd:
  // a move into ALU0.A / LSU0.ADDR takes effect on the *next* bundle.
  int AluAReg = -1;
  int LsuAddrReg = -1;
  bool HasPrevFmt01 = false;
  uint64_t PrevWord = 0;
  unsigned PrevBusMask = 0;
  unsigned PrevR0 = 0, PrevR1 = 0, PrevW0 = 0;
  uint64_t PrevGprRdMask = 0, PrevGprWrMask = 0;
  bool PrevWritesFuIn = false;
  bool PrevIsTrig = false;
  bool PrevIsLsu = false;
  bool PrevIsAlu = false;
  bool PrevIsShf = false;
  bool PrevIsMul = false;
  bool PrevReadsR0 = false;
  bool PrevReadsR1 = false;
  bool PrevWritesW0 = false;
  bool HasOpenNop = false;

  // Single-consumer FU-to-FU bypass tracker (only valid while the producer's
  // FU.RES -> Rd writeback is still buffered in PrevWord before flushing).
  // FuResKind: 0=none, 1=ALU0.RES, 2=SHIFT0.RES, 3=MUL0.RES, 4=LSU0.RDATA
  unsigned PendResKind = 0;
  unsigned PendResRd   = 0;

  void setPendRes(unsigned Kind, unsigned Rd) {
    if (EnablePacketizer && EnableBypass && Rd != 0 && HasPrevFmt01 &&
        PrevBusMask == (Kind == 2 ? 0x2u : (Kind == 3 ? 0x8u : 0x1u))) {
      PendResKind = Kind;
      PendResRd   = Rd;
    } else {
      PendResKind = 0;
      PendResRd   = 0;
    }
  }

  void clearPendRes() {
    PendResKind = 0;
    PendResRd   = 0;
  }

  // Return BUS0 source code for PendResKind if wired, else 0.
  static unsigned bus0SrcForFu(unsigned Kind) {
    if (Kind == 1) return 4; // ALU0.RES
    if (Kind == 4) return 6; // LSU0.RDATA
    return 0;
  }
  // Return BUS1 source code for PendResKind if wired, else 0.
  static unsigned bus1SrcForFu(unsigned Kind) {
    if (Kind == 1) return 4; // ALU0.RES
    if (Kind == 2) return 5; // SHIFT0.RES
    return 0;
  }
  // Return BUS2 source code for PendResKind if wired, else 0.
  static unsigned bus2SrcForFu(unsigned Kind) {
    if (Kind == 2) return 5; // SHIFT0.RES
    if (Kind == 3) return 6; // MUL0.RES
    if (Kind == 4) return 7; // LSU0.RDATA
    return 0;
  }
  // Return BUS3 source code for PendResKind if wired, else 0.
  static unsigned bus3SrcForFu(unsigned Kind) {
    if (Kind == 1) return 4; // ALU0.RES
    if (Kind == 3) return 5; // MUL0.RES
    return 0;
  }

  bool canBypass(unsigned Rd, bool IsKill) const {
    return EnablePacketizer && EnableBypass && IsKill && Rd != 0 &&
           HasPrevFmt01 && PendResKind != 0 && PendResRd == Rd;
  }

  void dropPrevForBypass() {
    HasPrevFmt01 = false;
    HasOpenNop = false;
    clearPendRes();
  }

  // Basic-block latency-bubble filler queue (flushed at every BB/call/branch/asm).
  // Replaces dead NOP wait slots in-place with independent pure GPR/IMM moves
  // (li19 / li32 / mov) from later in the same basic block. Because NOPs are
  // replaced in-place, producer->consumer latency never shrinks, and because
  // only pure GPR/IMM moves (zero FU latch usage) are hoisted, trap/IRQ safety
  // and memory ordering are preserved by construction.
  struct BbItem {
    uint64_t Word = 0;
    bool IsNop = false;
    bool IsPureGpr = false;
    bool KnownMasks = false;
    uint64_t RdMask = 0;
    uint64_t WrMask = 0;
  };
  SmallVector<BbItem, 64> BbQueue;
  bool InFlushQueue = false;

  unsigned regNum(Register R) const {
    return TM.getMCRegisterInfo().getEncodingValue(R);
  }

  void resetTrackers() {
    AluAReg = -1;
    LsuAddrReg = -1;
    HasPrevFmt01 = false;
    HasOpenNop = false;
    PrevWord = 0;
    PrevBusMask = 0;
    PrevR0 = PrevR1 = PrevW0 = 0;
    PrevGprRdMask = PrevGprWrMask = 0;
    PrevWritesFuIn = PrevIsTrig = PrevIsLsu = PrevIsAlu = PrevIsShf = PrevIsMul = false;
    PrevReadsR0 = PrevReadsR1 = PrevWritesW0 = false;
    clearPendRes();
  }

  void invalidateGprLatch(unsigned Rd) {
    if (Rd != 0) {
      if (AluAReg == static_cast<int>(Rd))
        AluAReg = -1;
      if (LsuAddrReg == static_cast<int>(Rd))
        LsuAddrReg = -1;
    }
  }

  void emitRawW(uint64_t W, bool IsNop = false, bool IsPureGpr = false,
                uint64_t RdMask = 0, uint64_t WrMask = 0,
                bool KnownMasks = false) {
    if (EnablePacketizer && !InFlushQueue) {
      BbQueue.push_back({W, IsNop, IsPureGpr, KnownMasks, RdMask, WrMask});
      return;
    }
    MCInst MI;
    MI.setOpcode(Mahoraga::BUNDLE64);
    MI.addOperand(MCOperand::createImm(static_cast<int64_t>(W)));
    OutStreamer->emitInstruction(MI, getSubtargetInfo());
  }

  void flushBbQueue() {
    if (BbQueue.empty())
      return;
    if (EnablePacketizer) {
      for (size_t i = 0; i < BbQueue.size(); ++i) {
        if (!BbQueue[i].IsNop)
          continue;
        uint64_t InterRd = 0, InterWr = 0;
        size_t Limit = std::min(BbQueue.size(), i + 16);
        for (size_t j = i + 1; j < Limit; ++j) {
          const BbItem &Cand = BbQueue[j];
          if (Cand.IsPureGpr) {
            bool NoRAW = (Cand.RdMask & InterWr) == 0;
            bool NoWAW = (Cand.WrMask & InterWr) == 0;
            bool NoWAR = (Cand.WrMask & InterRd) == 0;
            if (NoRAW && NoWAW && NoWAR) {
              BbQueue[i] = Cand;
              BbQueue.erase(BbQueue.begin() + j);
              break;
            }
          }
          // Never hoist past any bundle whose exact register masks aren't known
          // (e.g. 64-bit emitLi using t0/t1, MUL, or custom inline sequences).
          if (!Cand.KnownMasks)
            break;
          InterRd |= Cand.RdMask;
          InterWr |= Cand.WrMask;
        }
      }
    }
    InFlushQueue = true;
    for (const BbItem &It : BbQueue) {
      MCInst MI;
      MI.setOpcode(Mahoraga::BUNDLE64);
      MI.addOperand(MCOperand::createImm(static_cast<int64_t>(It.Word)));
      OutStreamer->emitInstruction(MI, getSubtargetInfo());
    }
    InFlushQueue = false;
    BbQueue.clear();
  }

  void emitW(uint64_t W, bool IsNop = false, bool IsPureGpr = false,
             uint64_t RdMask = 0, uint64_t WrMask = 0,
             bool KnownMasks = false) {
    HasPrevFmt01 = false;
    HasOpenNop = false;
    emitRawW(W, IsNop, IsPureGpr, RdMask, WrMask, KnownMasks);
  }

  static uint64_t regBit(unsigned R) {
    return (R == 0 || R >= 64) ? 0ULL : (1ULL << R);
  }

  // Emit a single-slot FMT=01 move, optionally recording it for Tier-2
  // cross-instruction packing with the immediately following compatible move.
  void emitPackableFmt01(unsigned Bus, unsigned R0, unsigned R1, unsigned W0,
                         unsigned G, unsigned S, unsigned D,
                         bool IsAlu = false, bool IsShf = false,
                         bool IsMul = false, bool IsLsu = false,
                         bool IsTrig = false, bool WritesFuIn = false) {
    clearPendRes();
    unsigned g[4] = {}, s[4] = {}, d[4] = {};
    g[Bus] = G;
    s[Bus] = S;
    d[Bus] = D;
    uint64_t W = mkFmt01(R0, R1, W0, g, s, d);

    bool ReadsR0 = (S == 2 && (Bus == 0 || Bus == 2 || Bus == 3));
    bool ReadsR1 = (S == 2 && Bus == 1);
    bool WritesW0 = (D == 1);
    uint64_t RdMask = 0, WrMask = 0;
    if (R0 != 0 && ReadsR0)
      RdMask |= (1ULL << R0);
    if (R1 != 0 && ReadsR1)
      RdMask |= (1ULL << R1);
    if (W0 != 0 && WritesW0)
      WrMask |= (1ULL << W0);

    if (EnablePacketizer && HasPrevFmt01 && G == 0) {
      bool BusFree = (PrevBusMask & (1u << Bus)) == 0;
      bool R0Ok = (!ReadsR0 || !PrevReadsR0 || PrevR0 == R0);
      bool R1Ok = (!ReadsR1 || !PrevReadsR1 || PrevR1 == R1);
      bool W0Ok = (!WritesW0 || !PrevWritesW0 || PrevW0 == W0);
      bool NoRAW = (RdMask & PrevGprWrMask) == 0;
      bool NoWAW = (WrMask & PrevGprWrMask) == 0;
      bool NoWAR = (WrMask & PrevGprRdMask) == 0;
      // Never co-issue a write to an FU input latch with a trigger on the same FU,
      // never co-issue two LSU moves, and never co-issue two ops on the same FU.
      bool NoFuConflict =
          !(PrevIsAlu && IsAlu) &&
          !(PrevIsShf && IsShf) &&
          !(PrevIsMul && IsMul) &&
          !(PrevIsLsu && IsLsu) &&
          !(PrevWritesFuIn && WritesFuIn) &&
          !(PrevIsTrig && IsTrig);
      // Avoid merging a move that reads an FU result written in the prev slot
      bool ReadsFuRes = (Bus == 0 && (S == 4 || S == 5 || S == 6 || S == 7)) ||
                        (Bus == 1 && (S == 4 || S == 5 || S == 6)) ||
                        (Bus == 2 && (S == 4 || S == 5 || S == 6 || S == 7)) ||
                        (Bus == 3 && (S == 4 || S == 5 || S == 6));
      bool SafeFuRead = !ReadsFuRes || (!PrevIsAlu && !PrevIsShf && !PrevIsMul && !PrevIsLsu);

      if (BusFree && R0Ok && R1Ok && W0Ok && NoRAW && NoWAW && NoWAR &&
          NoFuConflict && SafeFuRead) {
        // Merge slot into PrevWord (update header R0/R1/W0 and slot bits)
        unsigned NewR0 = PrevReadsR0 ? PrevR0 : (ReadsR0 ? R0 : 0);
        unsigned NewR1 = PrevReadsR1 ? PrevR1 : (ReadsR1 ? R1 : 0);
        unsigned NewW0 = PrevWritesW0 ? PrevW0 : (WritesW0 ? W0 : 0);
        uint64_t Merged = PrevWord;
        Merged &= ~((0x1FULL << 50) | (0x1FULL << 45) | (0x1FULL << 40));
        Merged |= ((uint64_t)(NewR0 & 31) << 50) |
                  ((uint64_t)(NewR1 & 31) << 45) |
                  ((uint64_t)(NewW0 & 31) << 40);
        unsigned sh = (3 - Bus) * 10;
        Merged |= ((uint64_t)(encodeG2(G) & 3) << (sh + 8)) |
                  ((uint64_t)(S & 7) << (sh + 5)) |
                  ((uint64_t)(D & 31) << sh);
        // Replace pending word by emitting merged word and closing it
        PrevWord = Merged;
        PrevBusMask |= (1u << Bus);
        PrevR0 = NewR0;
        PrevR1 = NewR1;
        PrevW0 = NewW0;
        PrevGprRdMask |= RdMask;
        PrevGprWrMask |= WrMask;
        PrevWritesFuIn |= WritesFuIn;
        PrevIsTrig |= IsTrig;
        PrevIsLsu |= IsLsu;
        PrevIsAlu |= IsAlu;
        PrevIsShf |= IsShf;
        PrevIsMul |= IsMul;
        PrevReadsR0 |= ReadsR0;
        PrevReadsR1 |= ReadsR1;
        PrevWritesW0 |= WritesW0;
        return;
      }
      // Flush previous pending bundle
      emitRawW(PrevWord, false, false, PrevGprRdMask, PrevGprWrMask, true);
      HasPrevFmt01 = false;
    } else if (HasPrevFmt01) {
      emitRawW(PrevWord, false, false, PrevGprRdMask, PrevGprWrMask, true);
      HasPrevFmt01 = false;
    }

    if (EnablePacketizer && G == 0) {
      HasPrevFmt01 = true;
      HasOpenNop = false;
      PrevWord = W;
      PrevBusMask = (1u << Bus);
      PrevR0 = R0;
      PrevR1 = R1;
      PrevW0 = W0;
      PrevGprRdMask = RdMask;
      PrevGprWrMask = WrMask;
      PrevWritesFuIn = WritesFuIn;
      PrevIsTrig = IsTrig;
      PrevIsLsu = IsLsu;
      PrevIsAlu = IsAlu;
      PrevIsShf = IsShf;
      PrevIsMul = IsMul;
      PrevReadsR0 = ReadsR0;
      PrevReadsR1 = ReadsR1;
      PrevWritesW0 = WritesW0;
      return;
    }

    emitRawW(W, false, false, RdMask, WrMask, true);
  }

  void flushPending() {
    if (HasPrevFmt01) {
      emitRawW(PrevWord, false, false, PrevGprRdMask, PrevGprWrMask, true);
      HasPrevFmt01 = false;
    }
    clearPendRes();
    flushBbQueue();
    HasOpenNop = false;
  }

  void emitWF(uint64_t W, unsigned FK, const MCExpr *E) {
    flushPending();
    resetTrackers();
    MCInst MI;
    MI.setOpcode(Mahoraga::BUNDLE64_FIXUP);
    MI.addOperand(MCOperand::createImm(static_cast<int64_t>(W)));
    MI.addOperand(MCOperand::createImm(FK));
    MI.addOperand(MCOperand::createExpr(E));
    OutStreamer->emitInstruction(MI, getSubtargetInfo());
  }

  void emitNop() {
    if (HasPrevFmt01) {
      emitRawW(PrevWord, false, false, PrevGprRdMask, PrevGprWrMask, true);
      HasPrevFmt01 = false;
    }
    emitW(nop(), /*IsNop=*/true, /*IsPureGpr=*/false, 0, 0, true);
    HasOpenNop = true;
  }

  // Emit Rs -> ALU0.A explicitly on every ALU/AGU op.
  // Cross-instruction ALU0.A latch reuse is intentionally disabled because
  // ALU0.A is a transient FU input latch not saved/restored across traps/IRQs.
  void emitAluA(unsigned Rs) {
    emitPackableFmt01(/*Bus=*/0, /*R0=*/Rs, 0, 0, 0, /*S=RFR0*/ 2,
                      /*D=ALU0.A*/ 3, /*IsAlu=*/true, false, false, false,
                      false, /*WritesFuIn=*/true);
  }

  void emitLi(unsigned Rd, int64_t Imm) {
    if (isInt<19>(Imm)) {
      if (HasPrevFmt01) {
        emitRawW(PrevWord, false, false, PrevGprRdMask, PrevGprWrMask, true);
        HasPrevFmt01 = false;
      }
      emitW(li19(Rd, Imm), /*IsNop=*/false, /*IsPureGpr=*/true, 0, regBit(Rd),
            true);
      invalidateGprLatch(Rd);
    } else if (isInt<32>(Imm)) {
      if (HasPrevFmt01) {
        emitRawW(PrevWord, false, false, PrevGprRdMask, PrevGprWrMask, true);
        HasPrevFmt01 = false;
      }
      emitW(li32(Rd, Imm), /*IsNop=*/false, /*IsPureGpr=*/true, 0, regBit(Rd),
            true);
      invalidateGprLatch(Rd);
    } else {
      // Full 64-bit constant: (hi32 << 32) | (uint32_t)lo32
      int32_t Hi = static_cast<int32_t>(Imm >> 32);
      uint32_t Lo = static_cast<uint32_t>(Imm & 0xFFFFFFFFULL);
      flushPending();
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
      flushPending();
      resetTrackers();
    }
  }

  void emitAluRR(unsigned Rd, unsigned Rs1, unsigned Rs2, unsigned AluDst,
                 bool Rs1Kill = false, bool Rs2Kill = false) {
    if (EnablePacketizer) {
      // Single-consumer direct FU-to-FU bypass (elides dead GPR writeback).
      unsigned b1s = (Rs1 != Rs2 && canBypass(Rs1, Rs1Kill)) ? bus1SrcForFu(PendResKind) : 0;
      unsigned b0s = (Rs1 != Rs2 && b1s == 0 && canBypass(Rs2, Rs2Kill)) ? bus0SrcForFu(PendResKind) : 0;
      unsigned g[4] = {};
      unsigned s[4] = {b0s ? b0s : 2u, b1s ? b1s : 2u, 0, 0};
      unsigned d[4] = {AluDst, 19 /*ALU0.A*/, 0, 0};
      unsigned R0 = b0s ? 0u : Rs2;
      unsigned R1 = b1s ? 0u : Rs1;
      if (b0s || b1s) {
        dropPrevForBypass();
      } else if (HasPrevFmt01) {
        emitRawW(PrevWord, false, false, PrevGprRdMask, PrevGprWrMask, true);
        HasPrevFmt01 = false;
        clearPendRes();
      }
      uint64_t W = mkFmt01(R0, R1, 0, g, s, d);
      uint64_t RdMask = (b0s ? 0ULL : regBit(Rs2)) | (b1s ? 0ULL : regBit(Rs1));
      HasPrevFmt01 = true;
      HasOpenNop = false;
      PrevWord = W;
      PrevBusMask = 0x3u;
      PrevR0 = R0; PrevR1 = R1; PrevW0 = 0;
      PrevGprRdMask = RdMask; PrevGprWrMask = 0;
      PrevWritesFuIn = true; PrevIsTrig = true;
      PrevIsLsu = false; PrevIsAlu = true; PrevIsShf = false; PrevIsMul = false;
      PrevReadsR0 = (b0s == 0); PrevReadsR1 = (b1s == 0); PrevWritesW0 = false;
      if (AluLatency >= 2)
        emitNop();
      emitPackableFmt01(/*Bus=*/0, 0, 0, Rd, 0, /*S=ALU0.RES*/ 4,
                        /*D=RFW0*/ 1, /*IsAlu=*/true, false, false, false,
                        false, false);
      setPendRes(1, Rd);
      invalidateGprLatch(Rd);
      return;
    }
    emitAluA(Rs1);
    emitPackableFmt01(/*Bus=*/0, /*R0=*/Rs2, 0, 0, 0, /*S=RFR0*/ 2,
                      /*D=*/AluDst, /*IsAlu=*/true, false, false, false,
                      /*IsTrig=*/true, false);
    emitNop();
    emitPackableFmt01(/*Bus=*/0, 0, 0, Rd, 0, /*S=ALU0.RES*/ 4,
                      /*D=RFW0*/ 1, /*IsAlu=*/true, false, false, false,
                      false, false);
    invalidateGprLatch(Rd);
  }

  // Direct FMT=00 IMM19 -> ALU0.TRIG_* with co-issued Rs -> ALU0.A (1 cycle, atomic).
  void emitAluRI(unsigned Rd, unsigned Rs, int64_t Imm19, unsigned AluDst,
                 bool RsKill = false) {
    if (EnablePacketizer) {
      unsigned b1s = canBypass(Rs, RsKill) ? bus1SrcForFu(PendResKind) : 0;
      if (b1s != 0) {
        // Direct FU-to-FU bypass: BUS0: IMM19->ALU0.TRIG_* ; BUS1: FU.RES->ALU0.A
        dropPrevForBypass();
        emitW(mkFmt00(0, 0, 0,
                      0, /*S0=IMM*/ 1, AluDst,
                      0, /*S1=FU.RES*/ b1s, /*D1=ALU0.A*/ 19,
                      static_cast<uint64_t>(Imm19)),
              false, false, 0, 0, true);
        if (AluLatency >= 2)
          emitNop();
        emitPackableFmt01(/*Bus=*/0, 0, 0, Rd, 0, /*S=ALU0.RES*/ 4,
                          /*D=RFW0*/ 1, /*IsAlu=*/true, false, false, false,
                          false, false);
        setPendRes(1, Rd);
        invalidateGprLatch(Rd);
        return;
      }
      if (HasPrevFmt01) {
        emitRawW(PrevWord, false, false, PrevGprRdMask, PrevGprWrMask, true);
        HasPrevFmt01 = false;
        clearPendRes();
      }
      // BUS0: IMM19 -> ALU0.TRIG_* ; BUS1: RFR1(Rs) -> ALU0.A (dc=19)
      emitW(mkFmt00(0, /*R1=*/Rs, 0,
                    0, /*S0=IMM*/ 1, AluDst,
                    0, /*S1=RFR1*/ 2, /*D1=ALU0.A*/ 19,
                    static_cast<uint64_t>(Imm19)),
            false, false, regBit(Rs), 0, true);
      if (AluLatency >= 2)
        emitNop();
      emitPackableFmt01(/*Bus=*/0, 0, 0, Rd, 0, /*S=ALU0.RES*/ 4,
                        /*D=RFW0*/ 1, /*IsAlu=*/true, false, false, false,
                        false, false);
      setPendRes(1, Rd);
      invalidateGprLatch(Rd);
      return;
    }
    emitAluA(Rs);
    if (HasPrevFmt01) {
      emitRawW(PrevWord, false, false, PrevGprRdMask, PrevGprWrMask, true);
      HasPrevFmt01 = false;
    }
    emitW(mkFmt00(0, 0, 0, 0, /*S=IMM*/ 1, AluDst, 0, 0, 0,
                  static_cast<uint64_t>(Imm19)), false, false, 0, 0, true);
    emitNop();
    emitPackableFmt01(/*Bus=*/0, 0, 0, Rd, 0, /*S=ALU0.RES*/ 4,
                      /*D=RFW0*/ 1, /*IsAlu=*/true, false, false, false,
                      false, false);
    invalidateGprLatch(Rd);
  }

  void emitShiftRR(unsigned Rd, unsigned Rs1, unsigned Rs2, unsigned ShfDst,
                   bool Rs1Kill = false, bool Rs2Kill = false) {
    if (EnablePacketizer) {
      unsigned b1s = (Rs1 != Rs2 && canBypass(Rs1, Rs1Kill)) ? bus1SrcForFu(PendResKind) : 0;
      unsigned b2s = (Rs1 != Rs2 && b1s == 0 && canBypass(Rs2, Rs2Kill)) ? bus2SrcForFu(PendResKind) : 0;
      unsigned g[4] = {};
      unsigned s[4] = {0, b1s ? b1s : 2u, b2s ? b2s : 2u, 0};
      unsigned d[4] = {0, 20 /*SHIFT0.A*/, ShfDst, 0};
      unsigned R0 = b2s ? 0u : Rs2;
      unsigned R1 = b1s ? 0u : Rs1;
      if (b1s || b2s) {
        dropPrevForBypass();
      } else if (HasPrevFmt01) {
        emitRawW(PrevWord, false, false, PrevGprRdMask, PrevGprWrMask, true);
        HasPrevFmt01 = false;
        clearPendRes();
      }
      uint64_t W = mkFmt01(R0, R1, 0, g, s, d);
      uint64_t RdMask = (b2s ? 0ULL : regBit(Rs2)) | (b1s ? 0ULL : regBit(Rs1));
      HasPrevFmt01 = true;
      HasOpenNop = false;
      PrevWord = W;
      PrevBusMask = 0x6u;
      PrevR0 = R0; PrevR1 = R1; PrevW0 = 0;
      PrevGprRdMask = RdMask; PrevGprWrMask = 0;
      PrevWritesFuIn = true; PrevIsTrig = true;
      PrevIsLsu = false; PrevIsAlu = false; PrevIsShf = true; PrevIsMul = false;
      PrevReadsR0 = (b2s == 0); PrevReadsR1 = (b1s == 0); PrevWritesW0 = false;
      emitNop();
      emitPackableFmt01(/*Bus=*/1, 0, 0, Rd, 0, /*S=SHIFT0.RES*/ 5,
                        /*D=RFW0*/ 1, false, /*IsShf=*/true, false, false,
                        false, false);
      setPendRes(2, Rd);
      invalidateGprLatch(Rd);
      return;
    }
    emitPackableFmt01(/*Bus=*/1, 0, /*R1=*/Rs1, 0, 0, /*S=RFR1*/ 2,
                      /*D=SHIFT0.A*/ 20, false, /*IsShf=*/true, false, false,
                      false, /*WritesFuIn=*/true);
    emitPackableFmt01(/*Bus=*/2, /*R0=*/Rs2, 0, 0, 0, /*S=RFR0*/ 2,
                      /*D=*/ShfDst, false, /*IsShf=*/true, false, false,
                      /*IsTrig=*/true, false);
    emitNop();
    emitPackableFmt01(/*Bus=*/1, 0, 0, Rd, 0, /*S=SHIFT0.RES*/ 5,
                      /*D=RFW0*/ 1, false, /*IsShf=*/true, false, false,
                      false, false);
    invalidateGprLatch(Rd);
  }

  void emitMulRR(unsigned Rd, unsigned Rs1, unsigned Rs2) {
    flushPending();
    unsigned g[4] = {};
    unsigned sA[4] = {0, 0, 0, 2 /*RFR0*/}, dA[4] = {0, 0, 0, 3 /*MUL0.A*/};
    unsigned sT[4] = {0, 0, 0, 2 /*RFR0*/}, dT[4] = {0, 0, 0, 4 /*MUL0.TRIG_MUL*/};
    unsigned sR[4] = {0, 0, 0, 5 /*MUL0.RES*/}, dR[4] = {0, 0, 0, 1 /*RFW0*/};
    emitW(mkFmt01(Rs1, 0, 0, g, sA, dA));
    emitW(mkFmt01(Rs2, 0, 0, g, sT, dT));
    emitNop();
    emitNop();
    emitW(mkFmt01(0, 0, Rd, g, sR, dR));
    invalidateGprLatch(Rd);
  }

  void emitLoad(unsigned Rd, unsigned Base, int64_t Off, unsigned LsuDst,
                bool BaseKill = false) {
    if (EnablePacketizer && Off != 0 && isInt<19>(Off) && Base != Scratch0) {
      // Fast path: use LSU0's native Base+Offset AGU (eff = base_reg + trig_off).
      // Saves 2 bundles & 1 ALU wait NOP vs. ALU0 ADD, frees ALU0 completely,
      // and keeps IMM(Off)->t0 as a pure GPR move eligible for NOP bubble filling.
      if (HasPrevFmt01) {
        emitRawW(PrevWord, false, false, PrevGprRdMask, PrevGprWrMask, true);
        HasPrevFmt01 = false;
        clearPendRes();
      }
      emitW(li19(Scratch0, Off), /*IsNop=*/false, /*IsPureGpr=*/true, 0,
            regBit(Scratch0), true);
      emitPackableFmt01(/*Bus=*/0, /*R0=*/Base, 0, 0, 0, /*S=RFR0*/ 2,
                        /*D=LSU0.ADDR*/ 20, false, false, false,
                        /*IsLsu=*/true, false, /*WritesFuIn=*/true);
      LsuAddrReg = -1;
      emitPackableFmt01(/*Bus=*/3, /*R0=*/Scratch0, 0, 0, 0, /*S=RFR0*/ 2,
                        /*D=*/LsuDst, false, false, false, /*IsLsu=*/true,
                        /*IsTrig=*/true, false);
      emitNop();
      emitNop();
      emitPackableFmt01(/*Bus=*/0, 0, 0, Rd, 0, /*S=LSU0.RDATA*/ 6,
                        /*D=RFW0*/ 1, false, false, false, /*IsLsu=*/true,
                        false, false);
      setPendRes(4, Rd);
      invalidateGprLatch(Rd);
      return;
    }

    if (EnablePacketizer && Off == 0) {
      unsigned b0s = canBypass(Base, BaseKill) ? bus0SrcForFu(PendResKind) : 0;
      if (b0s != 0) {
        // Direct FU-to-FU bypass: BUS0: FU.RES -> LSU0.ADDR
        dropPrevForBypass();
        unsigned g[4] = {};
        unsigned sA[4] = {b0s, 0, 0, 0}, dA[4] = {20 /*LSU0.ADDR*/, 0, 0, 0};
        emitW(mkFmt01(0, 0, 0, g, sA, dA), false, false, 0, 0, true);
        emitPackableFmt01(/*Bus=*/3, 0, 0, 0, 0, /*S=RFR0=zero*/ 2,
                          /*D=*/LsuDst, false, false, false, /*IsLsu=*/true,
                          /*IsTrig=*/true, false);
        emitNop();
        emitNop();
        emitPackableFmt01(/*Bus=*/0, 0, 0, Rd, 0, /*S=LSU0.RDATA*/ 6,
                          /*D=RFW0*/ 1, false, false, false, /*IsLsu=*/true,
                          false, false);
        setPendRes(4, Rd);
        LsuAddrReg = -1;
        invalidateGprLatch(Rd);
        return;
      }
    }

    unsigned EffBase = Base;
    if (Off != 0) {
      emitLi(Scratch0, Off);
      emitAluRR(Scratch0, Base, Scratch0, 5 /*ADD*/);
      EffBase = Scratch0;
    }
    flushPending();
    unsigned g[4] = {};
    unsigned sA[4] = {2, 0, 0, 0}, dA[4] = {20 /*LSU0.ADDR*/, 0, 0, 0};
    unsigned sT[4] = {0, 0, 0, 2 /*RFR0=zero*/}, dT[4] = {0, 0, 0, LsuDst};
    unsigned sR[4] = {6 /*LSU0.RDATA*/, 0, 0, 0}, dR[4] = {1 /*RFW0*/, 0, 0, 0};
    emitW(mkFmt01(EffBase, 0, 0, g, sA, dA));
    emitW(mkFmt01(0, 0, 0, g, sT, dT));
    emitNop();
    emitNop();
    emitW(mkFmt01(0, 0, Rd, g, sR, dR));
    LsuAddrReg = -1;
    invalidateGprLatch(Rd);
  }

  void emitStore(unsigned Val, unsigned Base, int64_t Off, unsigned LsuDst,
                 bool ValKill = false, bool BaseKill = false) {
    if (EnablePacketizer && Off != 0 && isInt<19>(Off) && Base != Scratch0 &&
        Val != Scratch0) {
      // Fast path: use LSU0's native Base+Offset AGU (eff = base_reg + trig_off).
      // 3 bundles total (down from 5), 0 NOPs, 0 ALU0 usage, and IMM(Off)->t0
      // is a pure GPR move eligible for hoisting into preceding NOP bubbles.
      if (HasPrevFmt01) {
        emitRawW(PrevWord, false, false, PrevGprRdMask, PrevGprWrMask, true);
        HasPrevFmt01 = false;
        clearPendRes();
      }
      emitW(li19(Scratch0, Off), /*IsNop=*/false, /*IsPureGpr=*/true, 0,
            regBit(Scratch0), true);
      unsigned g[4] = {};
      unsigned sA[4] = {2 /*RFR0*/, 2 /*RFR1*/, 0, 0};
      unsigned dA[4] = {20 /*LSU0.ADDR*/, 27 /*LSU0.WDATA*/, 0, 0};
      emitW(mkFmt01(Base, Val, 0, g, sA, dA), false, false,
            regBit(Base) | regBit(Val), 0, true);
      emitPackableFmt01(/*Bus=*/3, /*R0=*/Scratch0, 0, 0, 0, /*S=RFR0*/ 2,
                        /*D=*/LsuDst, false, false, false, /*IsLsu=*/true,
                        /*IsTrig=*/true, false);
      LsuAddrReg = -1;
      return;
    }
    if (EnablePacketizer && Off == 0 && Base != Val) {
      unsigned b0s = canBypass(Base, BaseKill) ? bus0SrcForFu(PendResKind) : 0;
      unsigned b1s = (b0s == 0 && canBypass(Val, ValKill)) ? bus1SrcForFu(PendResKind) : 0;
      if (b0s || b1s) {
        // Direct FU-to-FU bypass into LSU0.ADDR or LSU0.WDATA.
        dropPrevForBypass();
        unsigned g[4] = {};
        unsigned sA[4] = {b0s ? b0s : 2u, b1s ? b1s : 2u, 0, 0};
        unsigned dA[4] = {20 /*LSU0.ADDR*/, 27 /*LSU0.WDATA*/, 0, 0};
        unsigned R0 = b0s ? 0u : Base;
        unsigned R1 = b1s ? 0u : Val;
        emitW(mkFmt01(R0, R1, 0, g, sA, dA), false, false,
              (b0s ? 0ULL : regBit(Base)) | (b1s ? 0ULL : regBit(Val)), 0, true);
        emitPackableFmt01(/*Bus=*/3, 0, 0, 0, 0, /*S=RFR0=zero*/ 2,
                          /*D=*/LsuDst, false, false, false, /*IsLsu=*/true,
                          /*IsTrig=*/true, false);
        LsuAddrReg = -1;
        return;
      }
    }

    unsigned EffBase = Base;
    if (Off != 0) {
      emitLi(Scratch0, Off);
      emitAluRR(Scratch0, Base, Scratch0, 5 /*ADD*/);
      EffBase = Scratch0;
    }
    flushPending();
    unsigned g[4] = {};
    unsigned sA[4] = {2 /*RFR0*/, 2 /*RFR1*/, 0, 0};
    unsigned dA[4] = {20 /*LSU0.ADDR*/, 27 /*LSU0.WDATA*/, 0, 0};
    unsigned sT[4] = {0, 0, 0, 2 /*RFR0=zero*/}, dT[4] = {0, 0, 0, LsuDst};
    emitW(mkFmt01(EffBase, Val, 0, g, sA, dA));
    emitW(mkFmt01(0, 0, 0, g, sT, dT));
    LsuAddrReg = -1;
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
      if (EnablePacketizer) {
        emitAluRI(Rd, Rd, 1, 13 /*XOR*/);
      } else {
        emitW(li19(Scratch1, 1));
        emitAluRR(Rd, Rd, Scratch1, 13 /*XOR*/);
      }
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

  void emitFunctionBodyStart() override {
    flushPending();
    resetTrackers();
  }

  void emitFunctionBodyEnd() override {
    flushPending();
    resetTrackers();
  }

  void emitBasicBlockStart(const MachineBasicBlock &MBB) override {
    flushPending();
    resetTrackers();
    AsmPrinter::emitBasicBlockStart(MBB);
  }

  void emitInlineAsmStart() const override {
    auto *Self = const_cast<MahoragaAsmPrinter *>(this);
    Self->flushPending();
    Self->resetTrackers();
    AsmPrinter::emitInlineAsmStart();
  }

  void emitInlineAsmEnd(const MCSubtargetInfo &StartInfo,
                        const MCSubtargetInfo *EndInfo,
                        const MachineInstr *MI) override {
    flushPending();
    resetTrackers();
    AsmPrinter::emitInlineAsmEnd(StartInfo, EndInfo, MI);
  }

  bool PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                       const char *ExtraCode, raw_ostream &OS) override {
    flushPending();
    resetTrackers();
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
      flushPending();
      resetTrackers();
      emitW(static_cast<uint64_t>(MI->getOperand(0).getImm()));
      return;
    case Mahoraga::P_NOP:
      emitNop();
      return;
    case Mahoraga::P_MOV: {
      unsigned Rd = regNum(MI->getOperand(0).getReg());
      unsigned Rs = regNum(MI->getOperand(1).getReg());
      emitPackableFmt01(/*Bus=*/0, /*R0=*/Rs, 0, Rd, 0, /*S=RFR0*/ 2,
                        /*D=RFW0*/ 1);
      invalidateGprLatch(Rd);
      return;
    }
    case Mahoraga::P_LI:
      emitLi(regNum(MI->getOperand(0).getReg()), MI->getOperand(1).getImm());
      return;
    case Mahoraga::P_LGA:
      emitWF(mkFmt10(0, 0, regNum(MI->getOperand(0).getReg()), 1, 1, 0),
             Mahoraga::fixup_mahoraga_abs_lo32, getSymExpr(MI->getOperand(1)));
      return;
    case Mahoraga::P_GET_LINK: {
      flushPending();
      unsigned Rd = regNum(MI->getOperand(0).getReg());
      emitW(mkFmt00(0, 0, 0, 0, 1, 27 /*CSR_RD*/, 0, 0, 0, 2 /*CSR_LINK*/));
      unsigned g[4] = {}, s[4] = {7 /*GCU0.CSR*/, 0, 0, 0}, d[4] = {1, 0, 0, 0};
      emitW(mkFmt01(0, 0, Rd, g, s, d));
      resetTrackers();
      return;
    }
    case Mahoraga::P_ADD: emitAluRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 5, MI->getOperand(1).isKill(), MI->getOperand(2).isKill()); return;
    case Mahoraga::P_SUB: emitAluRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 6, MI->getOperand(1).isKill(), MI->getOperand(2).isKill()); return;
    case Mahoraga::P_AND: emitAluRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 11, MI->getOperand(1).isKill(), MI->getOperand(2).isKill()); return;
    case Mahoraga::P_OR:  emitAluRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 12, MI->getOperand(1).isKill(), MI->getOperand(2).isKill()); return;
    case Mahoraga::P_XOR: emitAluRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 13, MI->getOperand(1).isKill(), MI->getOperand(2).isKill()); return;
    case Mahoraga::P_SLL: emitShiftRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 5, MI->getOperand(1).isKill(), MI->getOperand(2).isKill()); return;
    case Mahoraga::P_SRL: emitShiftRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 6, MI->getOperand(1).isKill(), MI->getOperand(2).isKill()); return;
    case Mahoraga::P_SRA: emitShiftRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg()), 7, MI->getOperand(1).isKill(), MI->getOperand(2).isKill()); return;
    case Mahoraga::P_MUL: emitMulRR(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), regNum(MI->getOperand(2).getReg())); return;
    case Mahoraga::P_ADDI: {
      unsigned Rd = regNum(MI->getOperand(0).getReg());
      unsigned Rs = regNum(MI->getOperand(1).getReg());
      int64_t Imm = MI->getOperand(2).getImm();
      bool RsKill = MI->getOperand(1).isKill();
      if (Imm == 0) {
        if (Rd != Rs) {
          emitPackableFmt01(/*Bus=*/0, /*R0=*/Rs, 0, Rd, 0, /*S=RFR0*/ 2,
                            /*D=RFW0*/ 1);
          invalidateGprLatch(Rd);
        }
      } else if (EnablePacketizer && isInt<19>(Imm)) {
        emitAluRI(Rd, Rs, Imm, 5 /*ADD*/, RsKill);
      } else {
        emitLi(Scratch0, Imm);
        emitAluRR(Rd, Rs, Scratch0, 5 /*ADD*/);
      }
      return;
    }
    case Mahoraga::P_LD_B:  emitLoad(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 15, MI->getOperand(1).isKill()); return;
    case Mahoraga::P_LD_BU: emitLoad(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 16, MI->getOperand(1).isKill()); return;
    case Mahoraga::P_LD_H:  emitLoad(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 17, MI->getOperand(1).isKill()); return;
    case Mahoraga::P_LD_HU: emitLoad(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 18, MI->getOperand(1).isKill()); return;
    case Mahoraga::P_LD_W:  emitLoad(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 19, MI->getOperand(1).isKill()); return;
    case Mahoraga::P_LD_WU: {
      unsigned Rd = regNum(MI->getOperand(0).getReg());
      emitLoad(Rd, regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 19, MI->getOperand(1).isKill());
      emitLi(Scratch1, 0x00000000FFFFFFFFLL);
      emitAluRR(Rd, Rd, Scratch1, 11 /*AND*/);
      return;
    }
    case Mahoraga::P_LD_D:  emitLoad(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 23, MI->getOperand(1).isKill()); return;
    case Mahoraga::P_ST_B:  emitStore(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 20, MI->getOperand(0).isKill(), MI->getOperand(1).isKill()); return;
    case Mahoraga::P_ST_H:  emitStore(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 21, MI->getOperand(0).isKill(), MI->getOperand(1).isKill()); return;
    case Mahoraga::P_ST_W:  emitStore(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 22, MI->getOperand(0).isKill(), MI->getOperand(1).isKill()); return;
    case Mahoraga::P_ST_D:  emitStore(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()), MI->getOperand(2).getImm(), 24, MI->getOperand(0).isKill(), MI->getOperand(1).isKill()); return;
    case Mahoraga::P_CMP:
      emitCmp(regNum(MI->getOperand(0).getReg()), regNum(MI->getOperand(1).getReg()),
              regNum(MI->getOperand(2).getReg()), MI->getOperand(3).getImm());
      return;
    case Mahoraga::P_SELECT: {
      unsigned Rd = regNum(MI->getOperand(0).getReg());
      unsigned C = regNum(MI->getOperand(1).getReg());
      unsigned TV = regNum(MI->getOperand(2).getReg());
      unsigned FV = regNum(MI->getOperand(3).getReg());
      unsigned b0s = (EnableIfCvt && canBypass(C, MI->getOperand(1).isKill()))
                         ? bus0SrcForFu(PendResKind)
                         : 0;
      if (b0s != 0) {
        // Direct FU.RES -> B0 fusion (elides intermediate GPR writeback).
        dropPrevForBypass();
        unsigned g0[4] = {}, s0[4] = {b0s, 0, 0, 0}, d0[4] = {23 /*B0*/, 0, 0, 0};
        emitW(mkFmt01(0, 0, 0, g0, s0, d0));
      } else {
        flushPending();
        unsigned g0[4] = {}, s0[4] = {2, 0, 0, 0}, d0[4] = {23 /*B0*/, 0, 0, 0};
        emitW(mkFmt01(C, 0, 0, g0, s0, d0));
      }
      unsigned gT[4] = {3 /*B0*/, 0, 0, 0}, sT[4] = {2, 0, 0, 0}, dT[4] = {1, 0, 0, 0};
      emitW(mkFmt01(TV, 0, Rd, gT, sT, dT));
      unsigned gF[4] = {4 /*NB0*/, 0, 0, 0};
      emitW(mkFmt01(FV, 0, Rd, gF, sT, dT));
      resetTrackers();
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
      flushPending();
      unsigned g[4] = {}, s[4] = {2, 0, 0, 0}, d[4] = {23 /*B0*/, 0, 0, 0};
      emitW(mkFmt01(Scratch0, 0, 0, g, s, d));
      emitWF(mkFmt10(0, 0, Scratch1, 1, 1, 0),
             Mahoraga::fixup_mahoraga_abs_lo32, getSymExpr(MI->getOperand(3)));
      emitW(mkFmt00(Scratch1, 0, 0, 3 /*B0*/, 2 /*RFR0*/, 30 /*JUMP*/, 0, 0, 0, 0));
      resetTrackers();
      return;
    }
    case Mahoraga::P_CALL:
      emitWF(mkFmt10(0, 0, 0, 1, 31 /*CALL*/, 0),
             Mahoraga::fixup_mahoraga_call, getSymExpr(MI->getOperand(0)));
      return;
    case Mahoraga::P_CALL_REG:
      flushPending();
      emitW(mkFmt00(regNum(MI->getOperand(0).getReg()), 0, 0, 0, 2, 31 /*CALL*/, 0, 0, 0, 0));
      resetTrackers();
      return;
    case Mahoraga::P_RET:
      flushPending();
      emitW(mkFmt00(1 /*ra*/, 0, 0, 0, 2, 30 /*JUMP*/, 0, 0, 0, 0));
      resetTrackers();
      return;
    case Mahoraga::P_ATOMIC_SWAP_D:
    case Mahoraga::P_ATOMIC_ADD_D: {
      flushPending();
      resetTrackers();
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
      flushPending();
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
      resetTrackers();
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
