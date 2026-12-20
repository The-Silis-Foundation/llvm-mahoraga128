//===-- MahoragaAsmParser.cpp - Parse Mahoraga assembly to MCInst ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/MahoragaFixupKinds.h"
#include "MCTargetDesc/MahoragaMCTargetDesc.h"
#include "TargetInfo/MahoragaTargetInfo.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCParser/MCAsmParser.h"
#include "llvm/MC/MCParser/MCTargetAsmParser.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"

using namespace llvm;

namespace {

int parseRegNum(StringRef S) {
  std::string L = S.lower();
  if (L.size() >= 2 && L[0] == 'r') {
    unsigned V = 0;
    if (!StringRef(L).drop_front(1).getAsInteger(10, V) && V < 32)
      return static_cast<int>(V);
  }
  return StringSwitch<int>(L)
      .Case("zero", 0).Case("ra", 1).Case("sp", 2).Case("gp", 3).Case("tp", 4)
      .Case("t0", 5).Case("t1", 6).Case("t2", 7)
      .Case("s0", 8).Case("fp", 8).Case("s1", 9)
      .Case("a0", 10).Case("a1", 11).Case("a2", 12).Case("a3", 13)
      .Case("a4", 14).Case("a5", 15).Case("a6", 16).Case("a7", 17)
      .Case("s2", 18).Case("s3", 19).Case("s4", 20).Case("s5", 21)
      .Case("s6", 22).Case("s7", 23).Case("s8", 24).Case("s9", 25)
      .Case("s10", 26).Case("s11", 27)
      .Case("t3", 28).Case("t4", 29).Case("t5", 30).Case("t6", 31)
      .Default(-1);
}

static unsigned encodeG2(unsigned g3) {
  switch (g3) {
  case 0: return 0; // ALWAYS
  case 3: return 1; // B0
  case 4: return 2; // NB0
  case 7: return 3; // B1
  default: return 0;
  }
}

static uint64_t mkFmt00(unsigned r0, unsigned r1, unsigned w0,
                        unsigned g0, unsigned s0, unsigned d0,
                        unsigned g1, unsigned s1, unsigned d1,
                        uint64_t imm19, unsigned halt = 0) {
  uint64_t w = (0ULL << 62) | ((uint64_t)halt << 55) |
               ((uint64_t)(r0 & 31) << 50) | ((uint64_t)(r1 & 31) << 45) |
               ((uint64_t)(w0 & 31) << 40);
  w |= ((uint64_t)(g0 & 7) << 37) | ((uint64_t)(s0 & 7) << 34) | ((uint64_t)(d0 & 31) << 29);
  w |= ((uint64_t)(encodeG2(g1) & 3) << 27) | ((uint64_t)(s1 & 7) << 24) | ((uint64_t)(d1 & 31) << 19);
  w |= (imm19 & 0x7FFFFULL);
  return w;
}

static uint64_t mkFmt01(unsigned r0, unsigned r1, unsigned w0,
                        const unsigned g[4], const unsigned s[4], const unsigned d[4],
                        unsigned halt = 0) {
  uint64_t w = (1ULL << 62) | ((uint64_t)halt << 55) |
               ((uint64_t)(r0 & 31) << 50) | ((uint64_t)(r1 & 31) << 45) |
               ((uint64_t)(w0 & 31) << 40);
  for (int b = 0; b < 4; ++b) {
    unsigned sh = (3 - b) * 10;
    w |= ((uint64_t)(encodeG2(g[b]) & 3) << (sh + 8)) |
         ((uint64_t)(s[b] & 7) << (sh + 5)) |
         ((uint64_t)(d[b] & 31) << sh);
  }
  return w;
}

static uint64_t mkFmt10(unsigned r0, unsigned r1, unsigned w0,
                        unsigned s0, unsigned d0, uint64_t imm32,
                        unsigned halt = 0) {
  uint64_t w = (2ULL << 62) | ((uint64_t)halt << 55) |
               ((uint64_t)(r0 & 31) << 50) | ((uint64_t)(r1 & 31) << 45) |
               ((uint64_t)(w0 & 31) << 40);
  w |= ((uint64_t)(s0 & 7) << 37) | ((uint64_t)(d0 & 31) << 32) | (imm32 & 0xFFFFFFFFULL);
  return w;
}

class MahoragaAsmParser : public MCTargetAsmParser {
  MCAsmParser &Parser;

  bool parseImmOrExpr(int64_t &ImmVal, const MCExpr *&ExprVal,
                      unsigned &FixupKind, unsigned DefaultKind) {
    FixupKind = DefaultKind;
    ExprVal = nullptr;
    ImmVal = 0;
    AsmToken Tok = getTok();
    if (Tok.is(AsmToken::Percent)) {
      Lex();
      if (!getTok().is(AsmToken::Identifier))
        return Error(getTok().getLoc(), "expected relocation modifier");
      StringRef Mod = getTok().getIdentifier();
      Lex();
      if (Mod.equals_insensitive("lo32"))
        FixupKind = Mahoraga::fixup_mahoraga_abs_lo32;
      else if (Mod.equals_insensitive("hi32"))
        FixupKind = Mahoraga::fixup_mahoraga_abs_hi32;
      else if (Mod.equals_insensitive("pcrel19"))
        FixupKind = Mahoraga::fixup_mahoraga_imm19_pcrel;
      else if (Mod.equals_insensitive("imm32"))
        FixupKind = Mahoraga::fixup_mahoraga_imm32_s;
      else if (Mod.equals_insensitive("imm19"))
        FixupKind = Mahoraga::fixup_mahoraga_imm19_s;
      else
        return Error(Tok.getLoc(), "unknown relocation modifier");
      if (parseToken(AsmToken::LParen, "expected '('"))
        return true;
      if (Parser.parseExpression(ExprVal))
        return true;
      if (parseToken(AsmToken::RParen, "expected ')'"))
        return true;
      return false;
    }
    const MCExpr *E = nullptr;
    if (Parser.parseExpression(E))
      return true;
    if (E->evaluateAsAbsolute(ImmVal))
      return false;
    ExprVal = E;
    return false;
  }

  struct EmitItem {
    uint64_t Word;
    unsigned FixupKind;
    const MCExpr *Expr;
  };
  SmallVector<EmitItem, 8> Pending;

  void queueBundle(uint64_t Word, unsigned FixupKind = 0,
                   const MCExpr *Expr = nullptr) {
    Pending.push_back({Word, FixupKind, Expr});
  }

  void emitBundle(uint64_t Word, unsigned FixupKind, const MCExpr *Expr,
                  MCStreamer &Out, SMLoc Loc) {
    MCInst Inst;
    if (Expr) {
      Inst.setOpcode(Mahoraga::BUNDLE64_FIXUP);
      Inst.addOperand(MCOperand::createImm(static_cast<int64_t>(Word)));
      Inst.addOperand(MCOperand::createImm(FixupKind));
      Inst.addOperand(MCOperand::createExpr(Expr));
    } else {
      Inst.setOpcode(Mahoraga::BUNDLE64);
      Inst.addOperand(MCOperand::createImm(static_cast<int64_t>(Word)));
    }
    Inst.setLoc(Loc);
    Out.emitInstruction(Inst, getSTI());
  }

public:
  MahoragaAsmParser(const MCSubtargetInfo &STI, MCAsmParser &P,
                    const MCInstrInfo &MII, const MCTargetOptions & = MCTargetOptions())
      : MCTargetAsmParser(STI, MII), Parser(P) {
    setAvailableFeatures(FeatureBitset());
  }

  bool parseRegister(MCRegister &Reg, SMLoc &StartLoc, SMLoc &EndLoc) override {
    StartLoc = getTok().getLoc();
    int R = parseRegNum(getTok().getString());
    if (R < 0)
      return true;
    Lex();
    EndLoc = getTok().getLoc();
    Reg = Mahoraga::R0 + R;
    return false;
  }

  ParseStatus tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                               SMLoc &EndLoc) override {
    if (parseRegNum(getTok().getString()) < 0)
      return ParseStatus::NoMatch;
    if (parseRegister(Reg, StartLoc, EndLoc))
      return ParseStatus::Failure;
    return ParseStatus::Success;
  }

  bool parseInstruction(ParseInstructionInfo &Info, StringRef Name,
                        SMLoc NameLoc, OperandVector &Operands) override {
    Pending.clear();
    Operands.push_back(std::make_unique<DummyOp>(Name, NameLoc));
    return parseAndQueue(Name, NameLoc);
  }

  // Override parseStatement via parseInstruction? Better: parse whole line directly in
  // matchAndEmitInstruction by keeping a minimal Operand wrapper.
  struct DummyOp : public MCParsedAsmOperand {
    StringRef Name;
    SMLoc Loc;
    int64_t Word = 0;
    unsigned FixupKind = 0;
    const MCExpr *Expr = nullptr;
    DummyOp(StringRef N, SMLoc L) : Name(N), Loc(L) {}
    bool isToken() const override { return true; }
    bool isImm() const override { return false; }
    bool isReg() const override { return false; }
    MCRegister getReg() const override { return MCRegister(); }
    bool isMem() const override { return false; }
    SMLoc getStartLoc() const override { return Loc; }
    SMLoc getEndLoc() const override { return Loc; }
    void print(raw_ostream &OS, const MCAsmInfo &) const override { OS << Name; }
  };

  bool parseAndQueue(StringRef Mnemonic, SMLoc Loc) {
    std::string M = Mnemonic.lower();
    auto eatEnd = [&]() {
      while (!getTok().is(AsmToken::EndOfStatement))
        Lex();
      return false;
    };

    if (M == "nop") {
      unsigned g[4] = {}, s[4] = {}, d[4] = {};
      queueBundle(mkFmt01(0, 0, 0, g, s, d));
      return eatEnd();
    }
    if (M == "halt") {
      unsigned g[4] = {}, s[4] = {}, d[4] = {};
      queueBundle(mkFmt01(0, 0, 0, g, s, d, 1));
      return eatEnd();
    }
    if (M == "bundle64") {
      int64_t V = 0;
      if (Parser.parseAbsoluteExpression(V)) return true;
      queueBundle(static_cast<uint64_t>(V));
      return eatEnd();
    }
    if (M == "ecall" || M == "ebreak" || M == "mret" || M == "sret" ||
        M == "sfence.vma" || M == "fence.i") {
      uint64_t Op = (M == "ecall") ? 0 : (M == "ebreak") ? 1 : (M == "mret") ? 2 :
                    (M == "sret") ? 3 : (M == "sfence.vma") ? 4 : 5;
      queueBundle(mkFmt00(0, 0, 0, 0, 1, 29, 0, 0, 0, Op));
      return eatEnd();
    }
    if (M == "ret") {
      queueBundle(mkFmt00(1 /*ra*/, 0, 0, 0, 2 /*RFR0*/, 30 /*JUMP*/, 0, 0, 0, 0));
      return eatEnd();
    }
    if (M == "mov") {
      int Rd = parseRegNum(getTok().getString());
      if (Rd < 0) return Error(getTok().getLoc(), "expected dst reg");
      Lex();
      parseOptionalToken(AsmToken::Comma);
      int Rs = parseRegNum(getTok().getString());
      if (Rs < 0) return Error(getTok().getLoc(), "expected src reg");
      Lex();
      unsigned g[4] = {}, s[4] = {2, 0, 0, 0}, d[4] = {1, 0, 0, 0};
      queueBundle(mkFmt01(Rs, 0, Rd, g, s, d));
      return eatEnd();
    }
    if (M == "li") {
      int Rd = parseRegNum(getTok().getString());
      if (Rd < 0) return Error(getTok().getLoc(), "expected dst reg");
      Lex();
      parseOptionalToken(AsmToken::Comma);
      int64_t Imm = 0; const MCExpr *Expr = nullptr; unsigned FK = 0;
      if (parseImmOrExpr(Imm, Expr, FK, Mahoraga::fixup_mahoraga_imm32_s)) return true;
      if (!Expr && isInt<19>(Imm))
        queueBundle(mkFmt00(0, 0, Rd, 0, 1, 1, 0, 0, 0, Imm));
      else
        queueBundle(mkFmt10(0, 0, Rd, 1, 1, Imm), FK, Expr);
      return eatEnd();
    }
    if (M == "call" || M == "jump" || M == "b0_jump" || M == "nb0_jump" || M == "b1_jump") {
      unsigned DefFK = (M == "call") ? Mahoraga::fixup_mahoraga_call :
                       (M == "jump") ? Mahoraga::fixup_mahoraga_jump :
                                       Mahoraga::fixup_mahoraga_imm19_pcrel;
      unsigned Dst = (M == "call") ? 31 : 30;
      unsigned Grd = (M == "b0_jump") ? 3 : (M == "nb0_jump") ? 4 : (M == "b1_jump") ? 7 : 0;
      int64_t Imm = 0; const MCExpr *Expr = nullptr; unsigned FK = 0;
      if (parseImmOrExpr(Imm, Expr, FK, DefFK)) return true;
      if (Grd == 0)
        queueBundle(mkFmt10(0, 0, 0, 1, Dst, Imm), FK, Expr);
      else
        queueBundle(mkFmt00(0, 0, 0, Grd, 1, Dst, 0, 0, 0, Imm), FK, Expr);
      return eatEnd();
    }
    if (M == "csrr") {
      int Rd = parseRegNum(getTok().getString());
      if (Rd < 0) return Error(getTok().getLoc(), "expected dst reg");
      Lex();
      parseOptionalToken(AsmToken::Comma);
      int64_t Csr = 0;
      if (Parser.parseAbsoluteExpression(Csr)) return true;
      queueBundle(mkFmt00(0, 0, 0, 0, 1, 27 /*CSR_RD*/, 0, 0, 0, Csr));
      unsigned g[4] = {}, s[4] = {7 /*GCU0.CSR*/, 0, 0, 0}, d[4] = {1 /*RFW0*/, 0, 0, 0};
      queueBundle(mkFmt01(0, 0, Rd, g, s, d));
      return eatEnd();
    }
    if (M == "csrw") {
      int64_t Csr = 0;
      if (Parser.parseAbsoluteExpression(Csr)) return true;
      parseOptionalToken(AsmToken::Comma);
      int Rs = parseRegNum(getTok().getString());
      if (Rs < 0) return Error(getTok().getLoc(), "expected src reg");
      Lex();
      queueBundle(mkFmt00(Rs, 0, 0, 0, 2 /*RFR0*/, 21 /*GCU0.A*/, 0, 0, 0, 0));
      queueBundle(mkFmt00(0, 0, 0, 0, 1 /*IMM*/, 28 /*CSR_WR*/, 0, 0, 0, Csr));
      return eatEnd();
    }
    if (M == "csrw_imm") {
      int64_t Csr = 0, Val = 0;
      if (Parser.parseAbsoluteExpression(Csr)) return true;
      parseOptionalToken(AsmToken::Comma);
      if (Parser.parseAbsoluteExpression(Val)) return true;
      queueBundle(mkFmt00(0, 0, 0, 0, 1 /*IMM*/, 21 /*GCU0.A*/, 0, 0, 0, Val));
      queueBundle(mkFmt00(0, 0, 0, 0, 1 /*IMM*/, 28 /*CSR_WR*/, 0, 0, 0, Csr));
      return eatEnd();
    }
    unsigned AluDst = StringSwitch<unsigned>(M)
        .Case("add", 5).Case("sub", 6).Case("and", 11).Case("or", 12).Case("xor", 13)
        .Case("cmp_eq", 15).Case("cmp_ltu", 16).Case("cmp_lts", 17)
        .Case("cmp_gtu", 25).Case("cmp_gts", 26).Default(0);
    if (AluDst) {
      int Rd = parseRegNum(getTok().getString());
      if (Rd < 0) return Error(getTok().getLoc(), "expected rd");
      Lex(); parseOptionalToken(AsmToken::Comma);
      int Rs1 = parseRegNum(getTok().getString());
      if (Rs1 < 0) return Error(getTok().getLoc(), "expected rs1");
      Lex(); parseOptionalToken(AsmToken::Comma);
      int Rs2 = parseRegNum(getTok().getString());
      if (Rs2 < 0) return Error(getTok().getLoc(), "expected rs2");
      Lex();
      unsigned g[4] = {}, sA[4] = {2, 0, 0, 0}, dA[4] = {3 /*ALU0.A*/, 0, 0, 0};
      unsigned sT[4] = {2, 0, 0, 0}, dT[4] = {AluDst, 0, 0, 0};
      unsigned sN[4] = {}, dN[4] = {};
      unsigned sR[4] = {4 /*ALU0.RES*/, 0, 0, 0}, dR[4] = {1 /*RFW0*/, 0, 0, 0};
      queueBundle(mkFmt01(Rs1, 0, 0, g, sA, dA));
      queueBundle(mkFmt01(Rs2, 0, 0, g, sT, dT));
      queueBundle(mkFmt01(0,   0, 0, g, sN, dN));
      queueBundle(mkFmt01(0,   0, Rd, g, sR, dR));
      return eatEnd();
    }
    if (M == "ld_bu" || M == "ld_b" || M == "ld_h" || M == "ld_hu" || M == "ld_w" || M == "ld_d") {
      unsigned LsuDst = StringSwitch<unsigned>(M)
          .Case("ld_b", 15).Case("ld_bu", 16).Case("ld_h", 17)
          .Case("ld_hu", 18).Case("ld_w", 19).Case("ld_d", 23).Default(23);
      int Rd = parseRegNum(getTok().getString());
      if (Rd < 0) return Error(getTok().getLoc(), "expected rd");
      Lex(); parseOptionalToken(AsmToken::Comma);
      int Rs1 = parseRegNum(getTok().getString());
      if (Rs1 < 0) return Error(getTok().getLoc(), "expected base reg");
      Lex();
      unsigned g[4] = {}, sA[4] = {2, 0, 0, 0}, dA[4] = {20 /*LSU0.ADDR*/, 0, 0, 0};
      unsigned sT[4] = {0, 0, 0, 2 /*RFR0=zero*/}, dT[4] = {0, 0, 0, LsuDst};
      unsigned sN[4] = {}, dN[4] = {};
      unsigned sR[4] = {6 /*LSU0.RDATA*/, 0, 0, 0}, dR[4] = {1 /*RFW0*/, 0, 0, 0};
      queueBundle(mkFmt01(Rs1, 0, 0, g, sA, dA));
      queueBundle(mkFmt01(0,   0, 0, g, sT, dT));
      queueBundle(mkFmt01(0,   0, 0, g, sN, dN));
      queueBundle(mkFmt01(0,   0, 0, g, sN, dN));
      queueBundle(mkFmt01(0,   0, Rd, g, sR, dR));
      return eatEnd();
    }
    if (M == "st_b" || M == "st_h" || M == "st_w" || M == "st_d") {
      unsigned LsuDst = StringSwitch<unsigned>(M)
          .Case("st_b", 20).Case("st_h", 21).Case("st_w", 22).Case("st_d", 24).Default(24);
      int RsAddr = parseRegNum(getTok().getString());
      if (RsAddr < 0) return Error(getTok().getLoc(), "expected addr reg");
      Lex(); parseOptionalToken(AsmToken::Comma);
      int RsData = parseRegNum(getTok().getString());
      if (RsData < 0) return Error(getTok().getLoc(), "expected data reg");
      Lex();
      unsigned g[4] = {};
      unsigned sA[4] = {2 /*RFR0*/, 2 /*RFR1*/, 0, 0};
      unsigned dA[4] = {20 /*LSU0.ADDR*/, 27 /*LSU0.WDATA*/, 0, 0};
      unsigned sT[4] = {0, 0, 0, 2 /*RFR0=zero*/}, dT[4] = {0, 0, 0, LsuDst};
      queueBundle(mkFmt01(RsAddr, RsData, 0, g, sA, dA));
      queueBundle(mkFmt01(0,      0,      0, g, sT, dT));
      return eatEnd();
    }
    if (M == "cmp_eq_b0") {
      int Rs1 = parseRegNum(getTok().getString());
      if (Rs1 < 0) return Error(getTok().getLoc(), "expected rs1");
      Lex(); parseOptionalToken(AsmToken::Comma);
      int Rs2 = parseRegNum(getTok().getString());
      if (Rs2 < 0) return Error(getTok().getLoc(), "expected rs2");
      Lex();
      unsigned g[4] = {};
      unsigned sA[4] = {2, 0, 0, 0}, dA[4] = {3, 0, 0, 0};
      unsigned sT[4] = {2, 0, 0, 0}, dT[4] = {15 /*CMP_EQ*/, 0, 0, 0};
      unsigned sN[4] = {}, dN[4] = {};
      unsigned sB[4] = {4 /*ALU0.RES*/, 0, 0, 0}, dB[4] = {23 /*B0*/, 0, 0, 0};
      queueBundle(mkFmt01(Rs1, 0, 0, g, sA, dA));
      queueBundle(mkFmt01(Rs2, 0, 0, g, sT, dT));
      queueBundle(mkFmt01(0,   0, 0, g, sN, dN));
      queueBundle(mkFmt01(0,   0, 0, g, sB, dB));
      return eatEnd();
    }
    if (M == "b0_jmp_reg") {
      int Rs = parseRegNum(getTok().getString());
      if (Rs < 0) return Error(getTok().getLoc(), "expected target reg");
      Lex();
      queueBundle(mkFmt00(Rs, 0, 0, 3 /*B0*/, 2 /*RFR0*/, 30 /*JUMP*/, 0, 0, 0, 0));
      return eatEnd();
    }
    if (M == "nb0_jmp_reg") {
      int Rs = parseRegNum(getTok().getString());
      if (Rs < 0) return Error(getTok().getLoc(), "expected target reg");
      Lex();
      queueBundle(mkFmt00(Rs, 0, 0, 4 /*NB0*/, 2 /*RFR0*/, 30 /*JUMP*/, 0, 0, 0, 0));
      return eatEnd();
    }
    return Error(Loc, "unknown Mahoraga mnemonic: " + Mnemonic);
  }

  bool matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                               OperandVector &Operands, MCStreamer &Out,
                               uint64_t &ErrorInfo,
                               bool MatchingInlineAsm) override {
    for (const auto &Item : Pending)
      emitBundle(Item.Word, Item.FixupKind, Item.Expr, Out, IDLoc);
    Pending.clear();
    return false;
  }

  void convertToMapAndConstraints(unsigned Kind,
                                  const OperandVector &Operands) override {}
};
} // namespace

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeMahoragaAsmParser() {
  RegisterMCAsmParser<MahoragaAsmParser> X(getTheMahoraga64Target());
}
