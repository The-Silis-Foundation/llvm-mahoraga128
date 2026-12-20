//===-- MahoragaCallingConv.td - Calling Conventions -------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// LP64 calling convention matching docs/abi_mahoraga64.md.
def RetCC_Mahoraga64 : CallingConv<[
  CCIfType<[i1, i8, i16, i32], CCPromoteToType<i64>>,
  CCIfType<[i64], CCAssignToReg<[R10, R11]>>
]>;

def CC_Mahoraga64 : CallingConv<[
  CCIfType<[i1, i8, i16, i32], CCPromoteToType<i64>>,
  CCIfType<[i64], CCAssignToReg<[R10, R11, R12, R13, R14, R15, R16, R17]>>,
  CCAssignToStack<8, 8>
]>;

// Callee-saved registers: sp (r2), s0/fp (r8), s1 (r9), s2..s11 (r18..r27).
def CSR_Mahoraga64 : CalleeSavedRegs<(add
  R8, R9, R18, R19, R20, R21, R22, R23, R24, R25, R26, R27
)>;
