//===-- MahoragaInstPrinter.cpp - Convert Mahoraga MCInst to asm ----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MahoragaInstPrinter.h"
#include "MahoragaMCTargetDesc.h"
#include "llvm/MC/MCInst.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

static const char *const kRegNames[32] = {
    "zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2",
    "s0",   "s1", "a0", "a1", "a2", "a3", "a4", "a5",
    "a6",   "a7", "s2", "s3", "s4", "s5", "s6", "s7",
    "s8",   "s9", "s10","s11","t3", "t4", "t5", "t6",
};

static const char *const kBusSrc[4][8] = {
    {"NONE", "IMM", "RFR0", "RFR2", "ALU0.RES", "ALU1.RES",   "LSU0.RDATA", "GCU0.CSR"},
    {"NONE", "IMM", "RFR1", "RFR2", "ALU0.RES", "SHIFT0.RES", "LSU1.RDATA", "GCU0.PC"},
    {"NONE", "IMM", "RFR0", "RFR2", "ALU1.RES", "SHIFT0.RES", "MUL0.RES",   "LSU0.RDATA"},
    {"NONE", "IMM", "RFR0", "RFR3", "ALU0.RES", "MUL0.RES",   "LSU1.RDATA", "B0"},
};

static const char *g3Name(unsigned g) {
  switch (g & 7) {
  case 1: return "Z?";
  case 2: return "NZ?";
  case 3: return "B0?";
  case 4: return "NB0?";
  case 5: return "ANY?";
  case 6: return "NB1?";
  case 7: return "B1?";
  default: return "";
  }
}

static const char *g2Name(unsigned g) {
  switch (g & 3) {
  case 1: return "B0?";
  case 2: return "NB0?";
  case 3: return "B1?";
  default: return "";
  }
}

static std::string dstName(unsigned b, unsigned d) {
  if (d == 1) return "RFW0";
  if (d == 2) return "RF_IND";
  if (b == 0) {
    if (d == 3) return "ALU0.A";
    if (d == 4) return "ALU0.M";
    if (d >= 5 && d <= 18) {
      static const char *ops[] = {"ADD","SUB","ADD_SAT","SUB_SAT","MIN","MAX",
                                  "AND","OR","XOR","NOT","CMP_EQ","CMP_LTU",
                                  "CMP_LTS","SELECT_MASK"};
      return std::string("ALU0.TRIG_") + ops[d - 5];
    }
    if (d == 19) return "ALU1.A";
    if (d == 20) return "LSU0.ADDR";
    if (d == 21) return "GCU0.A";
    if (d == 23) return "B0";
    if (d == 24) return "B1";
    if (d == 25) return "ALU0.TRIG_CMP_GTU";
    if (d == 26) return "ALU0.TRIG_CMP_GTS";
    if (d == 27) return "GCU0.TRIG_CSR_RD";
    if (d == 28) return "GCU0.TRIG_CSR_WR";
    if (d == 29) return "GCU0.TRIG_SYS";
    if (d == 30) return "GCU0.TRIG_JUMP";
    if (d == 31) return "GCU0.TRIG_CALL";
  } else if (b == 1) {
    if (d == 3) return "ALU1.A";
    if (d == 20) return "SHIFT0.A";
    if (d == 27) return "LSU0.WDATA";
  } else if (b == 2) {
    if (d == 3) return "SHIFT0.A";
    if (d == 4) return "SHIFT0.C";
    if (d >= 5 && d <= 7) {
      static const char *ops[] = {"SLL","SRL","SRA"};
      return std::string("SHIFT0.TRIG_") + ops[d - 5];
    }
  } else if (b == 3) {
    if (d == 3) return "MUL0.A";
    if (d >= 15 && d <= 28) {
      static const char *ops[] = {"LD_B","LD_BU","LD_H","LD_HU","LD_W",
                                  "ST_B","ST_H","ST_W","LD_D","ST_D",
                                  "LR_W","SC_W","LR_D","SC_D"};
      return std::string("LSU0.TRIG_") + ops[d - 15];
    }
  }
  return "DST" + std::to_string(d);
}

std::pair<const char *, uint64_t>
MahoragaInstPrinter::getMnemonic(const MCInst &MI) const {
  return {"bundle64", 0};
}

void MahoragaInstPrinter::printInst(const MCInst *MI, uint64_t Address,
                                    StringRef Annot,
                                    const MCSubtargetInfo &STI,
                                    raw_ostream &O) {
  if (MI->getNumOperands() == 0 || !MI->getOperand(0).isImm()) {
    O << "\tnop";
    return;
  }
  uint64_t W = static_cast<uint64_t>(MI->getOperand(0).getImm());
  unsigned Fmt = (W >> 62) & 3;
  unsigned Halt = (W >> 55) & 1;
  unsigned R0 = (W >> 50) & 31;
  unsigned R1 = (W >> 45) & 31;
  unsigned W0 = (W >> 40) & 31;

  auto fmtSrc = [&](unsigned b, unsigned s, int64_t imm) -> std::string {
    if (s == 1) return "IMM(" + std::to_string(imm) + ")";
    if (s == 2 && b != 1) return kRegNames[R0];
    if (s == 2 && b == 1) return kRegNames[R1];
    return kBusSrc[b][s];
  };
  auto fmtDst = [&](unsigned b, unsigned d) -> std::string {
    if (d == 1) return kRegNames[W0];
    return dstName(b, d);
  };

  SmallVector<std::string, 4> Parts;
  if (Fmt == 0) {
    int64_t Imm = SignExtend64<19>(W & 0x7FFFFULL);
    unsigned G0 = (W >> 37) & 7, S0 = (W >> 34) & 7, D0 = (W >> 29) & 31;
    unsigned G1 = (W >> 27) & 3, S1 = (W >> 24) & 7, D1 = (W >> 19) & 31;
    if (S0 && D0) Parts.push_back(std::string(g3Name(G0)) + fmtSrc(0, S0, Imm) + " -> " + fmtDst(0, D0));
    if (S1 && D1) Parts.push_back(std::string(g2Name(G1)) + fmtSrc(1, S1, Imm) + " -> " + fmtDst(1, D1));
  } else if (Fmt == 1) {
    for (unsigned b = 0; b < 4; ++b) {
      unsigned sh = (3 - b) * 10;
      unsigned G = (W >> (sh + 8)) & 3, S = (W >> (sh + 5)) & 7, D = (W >> sh) & 31;
      if (S && D) Parts.push_back(std::string(g2Name(G)) + fmtSrc(b, S, 0) + " -> " + fmtDst(b, D));
    }
  } else if (Fmt == 2) {
    int64_t Imm = SignExtend64<32>(W & 0xFFFFFFFFULL);
    unsigned S0 = (W >> 37) & 7, D0 = (W >> 32) & 31;
    if (S0 && D0) Parts.push_back(fmtSrc(0, S0, Imm) + " -> " + fmtDst(0, D0));
  }

  O << "\t";
  if (Parts.empty()) {
    O << (Halt ? "halt" : "nop");
  } else {
    for (size_t i = 0; i < Parts.size(); ++i) {
      if (i) O << " ; ";
      O << Parts[i];
    }
    if (Halt) O << " ; halt";
  }
}
