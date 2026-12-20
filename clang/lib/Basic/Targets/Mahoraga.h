//===--- Mahoraga.h - Declare Mahoraga target feature support ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_BASIC_TARGETS_MAHORAGA_H
#define LLVM_CLANG_LIB_BASIC_TARGETS_MAHORAGA_H

#include "clang/Basic/TargetInfo.h"
#include "clang/Basic/TargetOptions.h"
#include "llvm/Support/Compiler.h"
#include "llvm/TargetParser/Triple.h"

namespace clang::targets {

class LLVM_LIBRARY_VISIBILITY Mahoraga64TargetInfo : public TargetInfo {
public:
  Mahoraga64TargetInfo(const llvm::Triple &Triple, const TargetOptions &)
      : TargetInfo(Triple) {
    LongWidth = LongAlign = 64;
    PointerWidth = PointerAlign = 64;
    IntWidth = IntAlign = 32;
    SizeType = UnsignedLong;
    PtrDiffType = SignedLong;
    IntPtrType = SignedLong;
    IntMaxType = SignedLong;
    Int64Type = SignedLong;
    WCharType = SignedInt;
    SuitableAlign = 128;
    MaxAtomicPromoteWidth = 64;
    MaxAtomicInlineWidth = 64;
    resetDataLayout("e-m:e-p:64:64-i64:64-i128:128-n64-S128");
  }

  void getTargetDefines(const LangOptions &Opts,
                        MacroBuilder &Builder) const override;

  ArrayRef<const char *> getGCCRegNames() const override;
  ArrayRef<TargetInfo::GCCRegAlias> getGCCRegAliases() const override;

  bool validateAsmConstraint(const char *&Name,
                             TargetInfo::ConstraintInfo &Info) const override {
    switch (*Name) {
    case 'r':
      Info.setAllowsRegister();
      return true;
    default:
      return false;
    }
  }

  std::string_view getClobbers() const override { return ""; }

  BuiltinVaListKind getBuiltinVaListKind() const override {
    return TargetInfo::VoidPtrBuiltinVaList;
  }

  bool hasFeature(StringRef Feature) const override { return false; }

  SmallVector<Builtin::InfosShard> getTargetBuiltins() const override {
    return {};
  }
};

} // namespace clang::targets

#endif
