//===-- MahoragaTargetMachine.cpp - Define TargetMachine ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MahoragaTargetMachine.h"
#include "Mahoraga.h"
#include "TargetInfo/MahoragaTargetInfo.h"
#include "llvm/CodeGen/TargetLoweringObjectFileImpl.h"
#include "llvm/CodeGen/TargetPassConfig.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"

using namespace llvm;

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeMahoragaTarget() {
  RegisterTargetMachine<MahoragaTargetMachine> X(getTheMahoraga64Target());
}

MahoragaTargetMachine::MahoragaTargetMachine(
    const Target &T, const Triple &TT, StringRef CPU, StringRef FS,
    const TargetOptions &Options, std::optional<Reloc::Model> RM,
    std::optional<CodeModel::Model> CM, CodeGenOptLevel OL, bool JIT)
    : CodeGenTargetMachineImpl(
          T, TT, CPU, FS, Options,
          RM.value_or(Reloc::Static), CM.value_or(CodeModel::Small), OL),
      TLOF(std::make_unique<TargetLoweringObjectFileELF>()),
      Subtarget(TT, CPU, FS, *this) {
  initAsmInfo();
}

namespace {
class MahoragaPassConfig : public TargetPassConfig {
public:
  MahoragaPassConfig(MahoragaTargetMachine &TM, PassManagerBase &PM)
      : TargetPassConfig(TM, PM) {}

  MahoragaTargetMachine &getMTM() const {
    return getTM<MahoragaTargetMachine>();
  }

  bool addInstSelector() override {
    addPass(createMahoragaISelDag(getMTM(), getOptLevel()));
    return false;
  }
};
} // namespace

TargetPassConfig *MahoragaTargetMachine::createPassConfig(PassManagerBase &PM) {
  return new MahoragaPassConfig(*this, PM);
}
