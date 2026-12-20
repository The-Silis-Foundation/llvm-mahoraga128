//===-- MahoragaMCCodeEmitter.cpp - Convert Mahoraga MC to machine code ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/MahoragaFixupKinds.h"
#include "MCTargetDesc/MahoragaMCTargetDesc.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCInst.h"
#include "llvm/Support/EndianStream.h"

using namespace llvm;

namespace {
class MahoragaMCCodeEmitter : public MCCodeEmitter {
public:
  MahoragaMCCodeEmitter(const MCInstrInfo &, MCContext &) {}

  void encodeInstruction(const MCInst &MI, SmallVectorImpl<char> &CB,
                         SmallVectorImpl<MCFixup> &Fixups,
                         const MCSubtargetInfo &STI) const override {
    uint64_t Word = static_cast<uint64_t>(MI.getOperand(0).getImm());
    if (MI.getOpcode() == Mahoraga::BUNDLE64_FIXUP && MI.getNumOperands() >= 3) {
      unsigned Kind = static_cast<unsigned>(MI.getOperand(1).getImm());
      const MCExpr *Expr = MI.getOperand(2).getExpr();
      bool IsPCRel = (Kind == Mahoraga::fixup_mahoraga_imm19_pcrel ||
                      Kind == Mahoraga::fixup_mahoraga_pcrel_hi32 ||
                      Kind == Mahoraga::fixup_mahoraga_pcrel_lo32);
      Fixups.push_back(MCFixup::create(0, Expr, static_cast<MCFixupKind>(Kind),
                                       IsPCRel));
    }
    support::endian::write<uint64_t>(CB, Word, llvm::endianness::little);
  }
};
} // namespace

MCCodeEmitter *llvm::createMahoragaMCCodeEmitter(const MCInstrInfo &MCII,
                                                 MCContext &Ctx) {
  return new MahoragaMCCodeEmitter(MCII, Ctx);
}
