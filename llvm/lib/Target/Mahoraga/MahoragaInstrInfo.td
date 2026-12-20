//===-- MahoragaInstrInfo.td - Mahoraga Instruction defs ---*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// Minimal Phase 5.1 MC instruction carrying a pre-encoded 64-bit compact bundle
// word (and optional relocation fixup kind + expression).
def imm64_op : Operand<i64>;
def fixup_op : Operand<i32>;

def BUNDLE64 : Instruction {
  let Namespace = "Mahoraga";
  let Size = 8;
  let OutOperandList = (outs);
  let InOperandList = (ins imm64_op:$word);
  let AsmString = "bundle64 $word";
}

def BUNDLE64_FIXUP : Instruction {
  let Namespace = "Mahoraga";
  let Size = 8;
  let OutOperandList = (outs);
  let InOperandList = (ins imm64_op:$word, fixup_op:$kind, imm64_op:$expr);
  let AsmString = "bundle64 $word, $kind, $expr";
}
