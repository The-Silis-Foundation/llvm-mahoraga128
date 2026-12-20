//===-- MahoragaRegisterInfo.td - Mahoraga Register defs ---*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

class MahoragaReg<bits<5> Enc, string n, list<string> alt = []>
    : Register<n, alt> {
  let HWEncoding{4-0} = Enc;
  let Namespace = "Mahoraga";
}

def R0  : MahoragaReg<0,  "r0",  ["zero"]>;
def R1  : MahoragaReg<1,  "r1",  ["ra"]>;
def R2  : MahoragaReg<2,  "r2",  ["sp"]>;
def R3  : MahoragaReg<3,  "r3",  ["gp"]>;
def R4  : MahoragaReg<4,  "r4",  ["tp"]>;
def R5  : MahoragaReg<5,  "r5",  ["t0"]>;
def R6  : MahoragaReg<6,  "r6",  ["t1"]>;
def R7  : MahoragaReg<7,  "r7",  ["t2"]>;
def R8  : MahoragaReg<8,  "r8",  ["s0", "fp"]>;
def R9  : MahoragaReg<9,  "r9",  ["s1"]>;
def R10 : MahoragaReg<10, "r10", ["a0"]>;
def R11 : MahoragaReg<11, "r11", ["a1"]>;
def R12 : MahoragaReg<12, "r12", ["a2"]>;
def R13 : MahoragaReg<13, "r13", ["a3"]>;
def R14 : MahoragaReg<14, "r14", ["a4"]>;
def R15 : MahoragaReg<15, "r15", ["a5"]>;
def R16 : MahoragaReg<16, "r16", ["a6"]>;
def R17 : MahoragaReg<17, "r17", ["a7"]>;
def R18 : MahoragaReg<18, "r18", ["s2"]>;
def R19 : MahoragaReg<19, "r19", ["s3"]>;
def R20 : MahoragaReg<20, "r20", ["s4"]>;
def R21 : MahoragaReg<21, "r21", ["s5"]>;
def R22 : MahoragaReg<22, "r22", ["s6"]>;
def R23 : MahoragaReg<23, "r23", ["s7"]>;
def R24 : MahoragaReg<24, "r24", ["s8"]>;
def R25 : MahoragaReg<25, "r25", ["s9"]>;
def R26 : MahoragaReg<26, "r26", ["s10"]>;
def R27 : MahoragaReg<27, "r27", ["s11"]>;
def R28 : MahoragaReg<28, "r28", ["t3"]>;
def R29 : MahoragaReg<29, "r29", ["t4"]>;
def R30 : MahoragaReg<30, "r30", ["t5"]>;
def R31 : MahoragaReg<31, "r31", ["t6"]>;

def B0 : Register<"b0"> { let HWEncoding{0} = 0; let Namespace = "Mahoraga"; }
def B1 : Register<"b1"> { let HWEncoding{0} = 1; let Namespace = "Mahoraga"; }

def GPR : RegisterClass<"Mahoraga", [i64], 64, (add
  R10, R11, R12, R13, R14, R15, R16, R17,
  R5, R6, R7, R28, R29, R30, R31,
  R8, R9, R18, R19, R20, R21, R22, R23, R24, R25, R26, R27,
  R1, R2, R3, R4, R0
)>;

def BOOLRC : RegisterClass<"Mahoraga", [i1], 8, (add B0, B1)>;
