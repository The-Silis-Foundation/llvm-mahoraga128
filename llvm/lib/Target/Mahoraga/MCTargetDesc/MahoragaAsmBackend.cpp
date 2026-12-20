//===-- MahoragaAsmBackend.cpp - Mahoraga Assembler Backend ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/MahoragaFixupKinds.h"
#include "MCTargetDesc/MahoragaMCTargetDesc.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCELFStreamer.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/Endian.h"

using namespace llvm;

namespace {
class MahoragaAsmBackend : public MCAsmBackend {
  uint8_t OSABI;
public:
  MahoragaAsmBackend(uint8_t OSABI)
      : MCAsmBackend(llvm::endianness::little), OSABI(OSABI) {}

  std::unique_ptr<MCObjectTargetWriter>
  createObjectTargetWriter() const override {
    return createMahoragaELFObjectWriter(OSABI, true);
  }

  MCFixupKindInfo getFixupKindInfo(MCFixupKind Kind) const override {
    if (Kind < FirstTargetFixupKind)
      return MCAsmBackend::getFixupKindInfo(Kind);
    static const MCFixupKindInfo Infos[] = {
        {"fixup_mahoraga_imm19_s",     0, 19, 0},
        {"fixup_mahoraga_imm19_pcrel", 0, 19, 0},
        {"fixup_mahoraga_imm32_s",     0, 32, 0},
        {"fixup_mahoraga_abs_lo32",    0, 32, 0},
        {"fixup_mahoraga_abs_hi32",    0, 32, 0},
        {"fixup_mahoraga_call",        0, 32, 0},
        {"fixup_mahoraga_jump",        0, 32, 0},
        {"fixup_mahoraga_pcrel_hi32",  0, 32, 0},
        {"fixup_mahoraga_pcrel_lo32",  0, 32, 0},
    };
    return Infos[Kind - FirstTargetFixupKind];
  }

  void applyFixup(const MCFragment &F, const MCFixup &Fixup,
                  const MCValue &Target, uint8_t *Data, uint64_t Value,
                  bool IsResolved) override {
    if (!IsResolved || Fixup.getKind() >= FirstTargetFixupKind)
      Asm->getWriter().recordRelocation(F, Fixup, Target, Value);
    if (Fixup.getKind() == FK_Data_4) {
      support::endian::write32le(Data, static_cast<uint32_t>(Value));
    } else if (Fixup.getKind() == FK_Data_8) {
      support::endian::write64le(Data, Value);
    } else if (IsResolved) {
      uint64_t Inst = support::endian::read64le(Data);
      if (Fixup.getKind() == Mahoraga::fixup_mahoraga_imm19_s ||
          Fixup.getKind() == Mahoraga::fixup_mahoraga_imm19_pcrel) {
        Inst = (Inst & ~0x7FFFFULL) | (Value & 0x7FFFFULL);
      } else if (Fixup.getKind() == Mahoraga::fixup_mahoraga_abs_hi32 ||
                 Fixup.getKind() == Mahoraga::fixup_mahoraga_pcrel_hi32) {
        Inst = (Inst & ~0xFFFFFFFFULL) | ((Value >> 32) & 0xFFFFFFFFULL);
      } else {
        Inst = (Inst & ~0xFFFFFFFFULL) | (Value & 0xFFFFFFFFULL);
      }
      support::endian::write64le(Data, Inst);
    }
  }

  bool writeNopData(raw_ostream &OS, uint64_t Count,
                    const MCSubtargetInfo *STI) const override {
    // FMT=01 all-zero 8-byte NOP bundle
    while (Count >= 8) {
      uint64_t Nop = (1ULL << 62);
      OS.write(reinterpret_cast<const char *>(&Nop), 8);
      Count -= 8;
    }
    OS.write_zeros(Count);
    return true;
  }
};
} // namespace

MCAsmBackend *llvm::createMahoragaAsmBackend(const Target &,
                                             const MCSubtargetInfo &STI,
                                             const MCRegisterInfo &,
                                             const MCTargetOptions &) {
  uint8_t OSABI = MCELFObjectTargetWriter::getOSABI(STI.getTargetTriple().getOS());
  return new MahoragaAsmBackend(OSABI);
}
