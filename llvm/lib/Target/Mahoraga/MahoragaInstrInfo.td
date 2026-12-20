//===-- MahoragaInstrInfo.td - Mahoraga Instruction defs ---*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// Phase 5.1 MC bundle instructions.
def imm64_op : Operand<i64>;
def fixup_op : Operand<i32>;
def brtarget : Operand<OtherVT>;
def calltarget : Operand<i64>;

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

// =============================================================================
// Phase 5.2 Virtual Pseudo Instructions (expanded post-RA by MahoragaAsmPrinter
// directly into hazard-safe G_ALU_LATENCY=2 64-bit compact BUS0..3 bundles).
// =============================================================================

class MPseudo<dag outs, dag ins, string asmstr, list<dag> pat = []>
    : Instruction {
  let Namespace = "Mahoraga";
  let OutOperandList = outs;
  let InOperandList = ins;
  let AsmString = asmstr;
  let Pattern = pat;
  let isPseudo = 1;
}

// Callseq markers
def SDT_MahoragaCallSeqStart : SDCallSeqStart<[SDTCisVT<0, i64>, SDTCisVT<1, i64>]>;
def SDT_MahoragaCallSeqEnd   : SDCallSeqEnd<[SDTCisVT<0, i64>, SDTCisVT<1, i64>]>;
def SDT_MahoragaCall         : SDTypeProfile<0, -1, [SDTCisVT<0, i64>]>;
def SDT_MahoragaRet          : SDTypeProfile<0, 0, []>;
def SDT_MahoragaBrCC         : SDTypeProfile<0, 4, [SDTCisVT<0, OtherVT>, SDTCisVT<1, i64>, SDTCisVT<2, i64>, SDTCisVT<3, i64>]>;
def SDT_MahoragaSetCC        : SDTypeProfile<1, 3, [SDTCisVT<0, i64>, SDTCisVT<1, i64>, SDTCisVT<2, i64>, SDTCisVT<3, i64>]>;
def SDT_MahoragaSelectCC     : SDTypeProfile<1, 5, [SDTCisVT<0, i64>, SDTCisVT<1, i64>, SDTCisVT<2, i64>, SDTCisVT<3, i64>, SDTCisVT<4, i64>, SDTCisVT<5, i64>]>;

def MahoragaCallSeqStart : SDNode<"ISD::CALLSEQ_START", SDT_MahoragaCallSeqStart,
                                  [SDNPHasChain, SDNPOutGlue]>;
def MahoragaCallSeqEnd   : SDNode<"ISD::CALLSEQ_END", SDT_MahoragaCallSeqEnd,
                                  [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue]>;
def MahoragaCallNode     : SDNode<"MahoragaISD::CALL", SDT_MahoragaCall,
                                  [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue, SDNPVariadic]>;
def MahoragaRetNode      : SDNode<"MahoragaISD::RET", SDT_MahoragaRet,
                                  [SDNPHasChain, SDNPOptInGlue, SDNPVariadic]>;
def MahoragaGaWrap       : SDNode<"MahoragaISD::GA_WRAP",
                                  SDTypeProfile<1, 1, [SDTCisVT<0, i64>, SDTCisVT<1, i64>]>>;

let Defs = [R2], Uses = [R2] in {
  def ADJCALLSTACKDOWN : MPseudo<(outs), (ins imm64_op:$amt1, imm64_op:$amt2),
                                 "# ADJCALLSTACKDOWN $amt1",
                                 [(MahoragaCallSeqStart timm:$amt1, timm:$amt2)]>;
  def ADJCALLSTACKUP   : MPseudo<(outs), (ins imm64_op:$amt1, imm64_op:$amt2),
                                 "# ADJCALLSTACKUP $amt1",
                                 [(MahoragaCallSeqEnd timm:$amt1, timm:$amt2)]>;
}

// Moves & Immediates
def P_MOV  : MPseudo<(outs GPR:$rd), (ins GPR:$rs), "mov $rd, $rs">;
def P_LI   : MPseudo<(outs GPR:$rd), (ins imm64_op:$imm), "li $rd, $imm",
                     [(set GPR:$rd, imm:$imm)]>;
def P_LGA  : MPseudo<(outs GPR:$rd), (ins calltarget:$sym), "la $rd, $sym",
                     [(set GPR:$rd, (MahoragaGaWrap tglobaladdr:$sym))]>;

// ALU (64-bit register-register)
class PAluRR<string mnem, SDNode node>
    : MPseudo<(outs GPR:$rd), (ins GPR:$rs1, GPR:$rs2),
              mnem # " $rd, $rs1, $rs2",
              [(set GPR:$rd, (node GPR:$rs1, GPR:$rs2))]>;

def P_ADD : PAluRR<"add", add>;
def P_SUB : PAluRR<"sub", sub>;
def P_AND : PAluRR<"and", and>;
def P_OR  : PAluRR<"or",  or>;
def P_XOR : PAluRR<"xor", xor>;
def P_SLL : PAluRR<"sll", shl>;
def P_SRL : PAluRR<"srl", srl>;
def P_SRA : PAluRR<"sra", sra>;
def P_MUL : PAluRR<"mul", mul>;

// ALU immediate (for frame-index arithmetic & fast code)
def P_ADDI : MPseudo<(outs GPR:$rd), (ins GPR:$rs1, imm64_op:$imm),
                     "addi $rd, $rs1, $imm">;

// Loads (offset = imm64 added to base)
let mayLoad = 1 in {
  def P_LD_B  : MPseudo<(outs GPR:$rd), (ins GPR:$base, imm64_op:$off), "ld_b $rd, $off($base)">;
  def P_LD_BU : MPseudo<(outs GPR:$rd), (ins GPR:$base, imm64_op:$off), "ld_bu $rd, $off($base)">;
  def P_LD_H  : MPseudo<(outs GPR:$rd), (ins GPR:$base, imm64_op:$off), "ld_h $rd, $off($base)">;
  def P_LD_HU : MPseudo<(outs GPR:$rd), (ins GPR:$base, imm64_op:$off), "ld_hu $rd, $off($base)">;
  def P_LD_W  : MPseudo<(outs GPR:$rd), (ins GPR:$base, imm64_op:$off), "ld_w $rd, $off($base)">;
  def P_LD_WU : MPseudo<(outs GPR:$rd), (ins GPR:$base, imm64_op:$off), "ld_wu $rd, $off($base)">;
  def P_LD_D  : MPseudo<(outs GPR:$rd), (ins GPR:$base, imm64_op:$off), "ld_d $rd, $off($base)">;
}

// Stores
let mayStore = 1 in {
  def P_ST_B : MPseudo<(outs), (ins GPR:$val, GPR:$base, imm64_op:$off), "st_b $val, $off($base)">;
  def P_ST_H : MPseudo<(outs), (ins GPR:$val, GPR:$base, imm64_op:$off), "st_h $val, $off($base)">;
  def P_ST_W : MPseudo<(outs), (ins GPR:$val, GPR:$base, imm64_op:$off), "st_w $val, $off($base)">;
  def P_ST_D : MPseudo<(outs), (ins GPR:$val, GPR:$base, imm64_op:$off), "st_d $val, $off($base)">;
}

// Atomic LR.D / SC.D (for Linux spinlocks & musl atomics)
let mayLoad = 1, mayStore = 1 in {
  let Constraints = "@earlyclobber $rd" in {
    def P_ATOMIC_SWAP_D : MPseudo<(outs GPR:$rd), (ins GPR:$addr, GPR:$val),
                                  "amoswap.d $rd, $val, ($addr)">;
    def P_ATOMIC_ADD_D  : MPseudo<(outs GPR:$rd), (ins GPR:$addr, GPR:$val),
                                  "amoadd.d $rd, $val, ($addr)">;
    def P_ATOMIC_CAS_D  : MPseudo<(outs GPR:$rd), (ins GPR:$addr, GPR:$cmp, GPR:$swap),
                                  "cas.d $rd, $cmp, $swap, ($addr)">;
  }
}

// Comparisons & Select (cond code encoded as i64 imm: 0=EQ,1=NE,2=LTU,3=LTS,4=GTU,5=GTS,6=LEU,7=LES,8=GEU,9=GES)
def P_CMP : MPseudo<(outs GPR:$rd), (ins GPR:$rs1, GPR:$rs2, imm64_op:$cc),
                    "cmp $rd, $rs1, $rs2, $cc">;
def P_SELECT : MPseudo<(outs GPR:$rd), (ins GPR:$cond, GPR:$tv, GPR:$fv),
                       "sel $rd, $cond, $tv, $fv">;

// Branches, Calls, Returns
let isBranch = 1, isTerminator = 1, isBarrier = 1 in {
  def P_BR : MPseudo<(outs), (ins brtarget:$dst), "j $dst", [(br bb:$dst)]>;
}
let isBranch = 1, isTerminator = 1 in {
  def P_BRCC : MPseudo<(outs), (ins GPR:$rs1, GPR:$rs2, imm64_op:$cc, brtarget:$dst),
                       "bcc $rs1, $rs2, $cc, $dst">;
}
let isCall = 1, Defs = [R1, R5, R6, R7, R10, R11, R12, R13, R14, R15, R16, R17, R28, R29, R30, R31] in {
  def P_CALL : MPseudo<(outs), (ins calltarget:$target), "call $target",
                       [(MahoragaCallNode tglobaladdr:$target)]>;
  def P_CALL_REG : MPseudo<(outs), (ins GPR:$target), "callr $target",
                           [(MahoragaCallNode GPR:$target)]>;
}
let isReturn = 1, isTerminator = 1, isBarrier = 1 in {
  def P_RET : MPseudo<(outs), (ins), "ret", [(MahoragaRetNode)]>;
}

// CSR_LINK save at function entry (for non-leaf functions)
def P_GET_LINK : MPseudo<(outs GPR:$rd), (ins), "csrr $rd, 0x02">;
def P_NOP      : MPseudo<(outs), (ins), "nop">;

// Load/Store DAG patterns
def : Pat<(i64 (load GPR:$addr)), (P_LD_D GPR:$addr, 0)>;
def : Pat<(i64 (sextloadi32 GPR:$addr)), (P_LD_W GPR:$addr, 0)>;
def : Pat<(i64 (zextloadi32 GPR:$addr)), (P_LD_WU GPR:$addr, 0)>;
def : Pat<(i64 (extloadi32 GPR:$addr)), (P_LD_WU GPR:$addr, 0)>;
def : Pat<(i64 (sextloadi16 GPR:$addr)), (P_LD_H GPR:$addr, 0)>;
def : Pat<(i64 (zextloadi16 GPR:$addr)), (P_LD_HU GPR:$addr, 0)>;
def : Pat<(i64 (extloadi16 GPR:$addr)), (P_LD_HU GPR:$addr, 0)>;
def : Pat<(i64 (sextloadi8 GPR:$addr)), (P_LD_B GPR:$addr, 0)>;
def : Pat<(i64 (zextloadi8 GPR:$addr)), (P_LD_BU GPR:$addr, 0)>;
def : Pat<(i64 (extloadi8 GPR:$addr)), (P_LD_BU GPR:$addr, 0)>;
def : Pat<(i64 (zextloadi1 GPR:$addr)), (P_LD_BU GPR:$addr, 0)>;
def : Pat<(i64 (extloadi1 GPR:$addr)), (P_LD_BU GPR:$addr, 0)>;
def : Pat<(i64 (sextloadi1 GPR:$addr)), (P_LD_BU GPR:$addr, 0)>;

def : Pat<(store i64:$val, GPR:$addr), (P_ST_D GPR:$val, GPR:$addr, 0)>;
def : Pat<(truncstorei32 i64:$val, GPR:$addr), (P_ST_W GPR:$val, GPR:$addr, 0)>;
def : Pat<(truncstorei16 i64:$val, GPR:$addr), (P_ST_H GPR:$val, GPR:$addr, 0)>;
def : Pat<(truncstorei8  i64:$val, GPR:$addr), (P_ST_B GPR:$val, GPR:$addr, 0)>;

def : Pat<(MahoragaCallNode texternalsym:$sym), (P_CALL texternalsym:$sym)>;
def : Pat<(MahoragaGaWrap tconstpool:$cp), (P_LGA tconstpool:$cp)>;
def : Pat<(MahoragaGaWrap texternalsym:$sym), (P_LGA texternalsym:$sym)>;
def : Pat<(MahoragaGaWrap tblockaddress:$ba), (P_LGA tblockaddress:$ba)>;
