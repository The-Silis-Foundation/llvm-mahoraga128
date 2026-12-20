//===- Mahoraga.cpp -------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "RelocScan.h"
#include "Symbols.h"
#include "Target.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/Support/Endian.h"

using namespace llvm;
using namespace llvm::object;
using namespace llvm::support::endian;
using namespace llvm::ELF;
using namespace lld;
using namespace lld::elf;

namespace {
class Mahoraga final : public TargetInfo {
public:
  Mahoraga(Ctx &);
  uint32_t calcEFlags() const override { return EF_MAHORAGA_B64; }
  RelExpr getRelExpr(RelType type, const Symbol &s,
                     const uint8_t *loc) const override;
  void scanSectionImpl(InputSection &sec, ArrayRef<Elf_Rela> rels,
                       unsigned shard) override;
  void relocate(uint8_t *loc, const Relocation &rel,
                uint64_t val) const override;
};
} // namespace

Mahoraga::Mahoraga(Ctx &ctx) : TargetInfo(ctx) {
  defaultImageBase = 0x10000;
}

RelExpr Mahoraga::getRelExpr(RelType type, const Symbol &s,
                             const uint8_t *loc) const {
  switch (type) {
  case R_MAHORAGA_NONE:
    return R_NONE;
  case R_MAHORAGA_IMM19_PCREL:
  case R_MAHORAGA_PCREL_HI32:
  case R_MAHORAGA_PCREL_LO32:
    return R_PC;
  default:
    return R_ABS;
  }
}

void Mahoraga::scanSectionImpl(InputSection &sec, ArrayRef<Elf_Rela> rels,
                               unsigned shard) {
  RelocScan rs(ctx, &sec, shard);
  sec.relocations.reserve(rels.size());
  for (const Elf_Rela &rel : rels) {
    uint32_t symIdx = rel.getSymbol(false);
    Symbol &sym = sec.file->getSymbol(symIdx);
    uint64_t offset = rel.r_offset;
    RelType type = rel.getType(false);
    if (sym.isUndefined() && symIdx != 0 &&
        rs.maybeReportUndefined(cast<Undefined>(sym), offset))
      continue;
    int64_t addend = rel.r_addend;
    switch (type) {
    case R_MAHORAGA_NONE:
      continue;

    case R_MAHORAGA_64:
    case R_MAHORAGA_32:
    case R_MAHORAGA_IMM19_S:
    case R_MAHORAGA_IMM32_S:
    case R_MAHORAGA_ABS_LO32:
    case R_MAHORAGA_ABS_HI32:
    case R_MAHORAGA_CALL:
    case R_MAHORAGA_JUMP:
      rs.process(R_ABS, type, offset, sym, addend);
      continue;

    case R_MAHORAGA_IMM19_PCREL:
    case R_MAHORAGA_PCREL_HI32:
    case R_MAHORAGA_PCREL_LO32:
      rs.processR_PC(type, offset, addend, sym);
      continue;

    default:
      Err(ctx) << getErrorLoc(ctx, sec.content().data() + offset)
               << "unknown relocation (" << type.v << ") against symbol "
               << &sym;
      continue;
    }
  }
}

void Mahoraga::relocate(uint8_t *loc, const Relocation &rel,
                        uint64_t val) const {
  switch (rel.type) {
  case R_MAHORAGA_64:
    write64le(loc, val);
    break;
  case R_MAHORAGA_32:
    checkIntUInt(ctx, loc, val, 32, rel);
    write32le(loc, static_cast<uint32_t>(val));
    break;
  case R_MAHORAGA_IMM19_S:
  case R_MAHORAGA_IMM19_PCREL: {
    checkInt(ctx, loc, val, 19, rel);
    uint64_t inst = read64le(loc);
    inst = (inst & ~0x7FFFFULL) | (val & 0x7FFFFULL);
    write64le(loc, inst);
    break;
  }
  case R_MAHORAGA_IMM32_S:
  case R_MAHORAGA_CALL:
  case R_MAHORAGA_JUMP: {
    checkInt(ctx, loc, val, 32, rel);
    uint64_t inst = read64le(loc);
    inst = (inst & ~0xFFFFFFFFULL) | (val & 0xFFFFFFFFULL);
    write64le(loc, inst);
    break;
  }
  case R_MAHORAGA_ABS_LO32:
  case R_MAHORAGA_PCREL_LO32: {
    uint64_t inst = read64le(loc);
    inst = (inst & ~0xFFFFFFFFULL) | (val & 0xFFFFFFFFULL);
    write64le(loc, inst);
    break;
  }
  case R_MAHORAGA_ABS_HI32:
  case R_MAHORAGA_PCREL_HI32: {
    uint64_t inst = read64le(loc);
    inst = (inst & ~0xFFFFFFFFULL) | ((val >> 32) & 0xFFFFFFFFULL);
    write64le(loc, inst);
    break;
  }
  default:
    llvm_unreachable("unexpected relocation type");
  }
}

void elf::setMahoragaTargetInfo(Ctx &ctx) {
  ctx.target = std::make_unique<Mahoraga>(ctx);
}
