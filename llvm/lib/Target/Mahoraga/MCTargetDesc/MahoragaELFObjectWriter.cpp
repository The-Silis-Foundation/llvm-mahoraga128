//===-- MahoragaELFObjectWriter.cpp - Mahoraga ELF Writer -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/MahoragaFixupKinds.h"
#include "MCTargetDesc/MahoragaMCTargetDesc.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/ErrorHandling.h"

using namespace llvm;

namespace {
class MahoragaELFObjectWriter : public MCELFObjectTargetWriter {
public:
  MahoragaELFObjectWriter(uint8_t OSABI, bool Is64Bit)
      : MCELFObjectTargetWriter(Is64Bit, OSABI, ELF::EM_MAHORAGA,
                                /*HasRelocationAddend*/ true) {}

  bool needsRelocateWithSymbol(const MCValue &, unsigned Type) const override {
    return true;
  }

protected:
  unsigned getRelocType(const MCFixup &Fixup, const MCValue &Target,
                        bool IsPCRel) const override {
    switch (Fixup.getKind()) {
    case FK_Data_4: return ELF::R_MAHORAGA_32;
    case FK_Data_8: return ELF::R_MAHORAGA_64;
    case Mahoraga::fixup_mahoraga_imm19_s:     return ELF::R_MAHORAGA_IMM19_S;
    case Mahoraga::fixup_mahoraga_imm19_pcrel: return ELF::R_MAHORAGA_IMM19_PCREL;
    case Mahoraga::fixup_mahoraga_imm32_s:     return ELF::R_MAHORAGA_IMM32_S;
    case Mahoraga::fixup_mahoraga_abs_lo32:    return ELF::R_MAHORAGA_ABS_LO32;
    case Mahoraga::fixup_mahoraga_abs_hi32:    return ELF::R_MAHORAGA_ABS_HI32;
    case Mahoraga::fixup_mahoraga_call:        return ELF::R_MAHORAGA_CALL;
    case Mahoraga::fixup_mahoraga_jump:        return ELF::R_MAHORAGA_JUMP;
    case Mahoraga::fixup_mahoraga_pcrel_hi32:  return ELF::R_MAHORAGA_PCREL_HI32;
    case Mahoraga::fixup_mahoraga_pcrel_lo32:  return ELF::R_MAHORAGA_PCREL_LO32;
    default: return ELF::R_MAHORAGA_NONE;
    }
  }
};
} // namespace

std::unique_ptr<MCObjectTargetWriter>
llvm::createMahoragaELFObjectWriter(uint8_t OSABI, bool Is64Bit) {
  return std::make_unique<MahoragaELFObjectWriter>(OSABI, Is64Bit);
}
