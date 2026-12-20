//===-- MahoragaDisassembler.cpp - Disassembler for Mahoraga --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/MahoragaMCTargetDesc.h"
#include "TargetInfo/MahoragaTargetInfo.h"
#include "llvm/MC/MCDisassembler/MCDisassembler.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Endian.h"

using namespace llvm;

#define DEBUG_TYPE "mahoraga-disassembler"

namespace {
class MahoragaDisassembler : public MCDisassembler {
public:
  MahoragaDisassembler(const MCSubtargetInfo &STI, MCContext &Ctx)
      : MCDisassembler(STI, Ctx) {}

  DecodeStatus getInstruction(MCInst &MI, uint64_t &Size,
                              ArrayRef<uint8_t> Bytes, uint64_t Address,
                              raw_ostream &CS) const override {
    if (Bytes.size() < 8) {
      Size = 0;
      return MCDisassembler::Fail;
    }
    uint64_t Word = support::endian::read64le(Bytes.data());
    MI.setOpcode(Mahoraga::BUNDLE64);
    MI.addOperand(MCOperand::createImm(static_cast<int64_t>(Word)));
    Size = 8;
    return MCDisassembler::Success;
  }
};
} // namespace

static MCDisassembler *createMahoragaDisassembler(const Target &,
                                                  const MCSubtargetInfo &STI,
                                                  MCContext &Ctx) {
  return new MahoragaDisassembler(STI, Ctx);
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeMahoragaDisassembler() {
  TargetRegistry::RegisterMCDisassembler(getTheMahoraga64Target(),
                                         createMahoragaDisassembler);
}
