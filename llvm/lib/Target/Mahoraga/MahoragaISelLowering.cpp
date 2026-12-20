//===-- MahoragaISelLowering.cpp - Mahoraga DAG Lowering Impl -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MahoragaISelLowering.h"
#include "Mahoraga.h"
#include "MahoragaMachineFunctionInfo.h"
#include "MahoragaSubtarget.h"
#include "llvm/CodeGen/CallingConvLower.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/SelectionDAG.h"
#include "llvm/CodeGen/TargetLoweringObjectFileImpl.h"

using namespace llvm;
#define GET_CALLING_CONV_IMPL
#include "MahoragaGenCallingConv.inc"

MahoragaTargetLowering::MahoragaTargetLowering(const TargetMachine &TM,
                                               const MahoragaSubtarget &STI)
    : TargetLowering(TM, STI) {
  addRegisterClass(MVT::i64, &Mahoraga::GPRRegClass);
  computeRegisterProperties(STI.getRegisterInfo());

  setStackPointerRegisterToSaveRestore(Mahoraga::R2);
  setBooleanContents(ZeroOrOneBooleanContent);

  // Hardware has no mandatory DIV/REM in mahoraga64-base -> custom libcall lowering.
  setOperationAction(ISD::SDIV, MVT::i64, Custom);
  setOperationAction(ISD::UDIV, MVT::i64, Custom);
  setOperationAction(ISD::SREM, MVT::i64, Custom);
  setOperationAction(ISD::UREM, MVT::i64, Custom);
  setOperationAction(ISD::SDIVREM, MVT::i64, Expand);
  setOperationAction(ISD::UDIVREM, MVT::i64, Expand);
  setOperationAction(ISD::SDIVREM, MVT::i32, Expand);
  setOperationAction(ISD::UDIVREM, MVT::i32, Expand);

  setOperationAction(ISD::GlobalAddress, MVT::i64, Custom);
  setOperationAction(ISD::BlockAddress, MVT::i64, Custom);
  setOperationAction(ISD::ConstantPool, MVT::i64, Custom);
  setOperationAction(ISD::ExternalSymbol, MVT::i64, Custom);
  setOperationAction(ISD::BR_JT, MVT::Other, Expand);
  setOperationAction(ISD::BRIND, MVT::Other, Expand);
  setOperationAction(ISD::BRCOND, MVT::Other, Expand);
  setOperationAction(ISD::SELECT, MVT::i64, Expand);
  setOperationAction(ISD::SELECT_CC, MVT::i64, Legal);
  setOperationAction(ISD::SETCC, MVT::i64, Legal);
  setOperationAction(ISD::BR_CC, MVT::i64, Legal);
  setOperationAction(ISD::SIGN_EXTEND_INREG, MVT::i1, Expand);
  setOperationAction(ISD::SIGN_EXTEND_INREG, MVT::i8, Expand);
  setOperationAction(ISD::SIGN_EXTEND_INREG, MVT::i16, Expand);
  setOperationAction(ISD::SIGN_EXTEND_INREG, MVT::i32, Expand);
  setOperationAction(ISD::ROTL, MVT::i64, Expand);
  setOperationAction(ISD::ROTR, MVT::i64, Expand);
  setOperationAction(ISD::BSWAP, MVT::i64, Expand);
  setOperationAction(ISD::CTPOP, MVT::i64, Expand);
  setOperationAction(ISD::CTLZ, MVT::i64, Expand);
  setOperationAction(ISD::CTTZ, MVT::i64, Expand);
  setOperationAction(ISD::MULHS, MVT::i64, Expand);
  setOperationAction(ISD::MULHU, MVT::i64, Expand);
  setOperationAction(ISD::SMUL_LOHI, MVT::i64, Expand);
  setOperationAction(ISD::UMUL_LOHI, MVT::i64, Expand);
  setOperationAction(ISD::VASTART, MVT::Other, Custom);
  setOperationAction(ISD::DYNAMIC_STACKALLOC, MVT::i64, Custom);
  setOperationAction(ISD::STACKSAVE, MVT::Other, Custom);
  setOperationAction(ISD::STACKRESTORE, MVT::Other, Custom);
  setOperationAction(ISD::VAARG, MVT::Other, Expand);
  setOperationAction(ISD::VACOPY, MVT::Other, Expand);
  setOperationAction(ISD::VAEND, MVT::Other, Expand);
}

const char *MahoragaTargetLowering::getTargetNodeName(unsigned Opcode) const {
  switch (static_cast<MahoragaISD::NodeType>(Opcode)) {
  case MahoragaISD::FIRST_NUMBER: break;
  case MahoragaISD::RET:     return "MahoragaISD::RET";
  case MahoragaISD::CALL:    return "MahoragaISD::CALL";
  case MahoragaISD::GA_WRAP: return "MahoragaISD::GA_WRAP";
  }
  return nullptr;
}

SDValue MahoragaTargetLowering::LowerOperation(SDValue Op,
                                               SelectionDAG &DAG) const {
  SDLoc DL(Op);
  switch (Op.getOpcode()) {
  case ISD::STACKSAVE: {
    SDValue Chain = Op.getOperand(0);
    return DAG.getCopyFromReg(Chain, DL, Mahoraga::R2, MVT::i64);
  }
  case ISD::STACKRESTORE: {
    SDValue Chain = Op.getOperand(0);
    SDValue Val = Op.getOperand(1);
    return DAG.getCopyToReg(Chain, DL, Mahoraga::R2, Val);
  }
  case ISD::DYNAMIC_STACKALLOC: {
    SDValue Chain = Op.getOperand(0);
    SDValue Size = Op.getOperand(1);
    SDValue SP = DAG.getCopyFromReg(Chain, DL, Mahoraga::R2, MVT::i64);
    Chain = SP.getValue(1);
    SDValue NewSP = DAG.getNode(ISD::SUB, DL, MVT::i64, SP, Size);
    // Keep stack 16-byte aligned.
    NewSP = DAG.getNode(ISD::AND, DL, MVT::i64, NewSP,
                        DAG.getConstant(-16ULL, DL, MVT::i64));
    Chain = DAG.getCopyToReg(Chain, DL, Mahoraga::R2, NewSP);
    return DAG.getMergeValues({NewSP, Chain}, DL);
  }
  case ISD::GlobalAddress: {
    auto *GA = cast<GlobalAddressSDNode>(Op);
    SDValue T = DAG.getTargetGlobalAddress(GA->getGlobal(), DL, MVT::i64,
                                           GA->getOffset());
    return DAG.getNode(MahoragaISD::GA_WRAP, DL, MVT::i64, T);
  }
  case ISD::BlockAddress: {
    auto *BA = cast<BlockAddressSDNode>(Op);
    SDValue T = DAG.getTargetBlockAddress(BA->getBlockAddress(), MVT::i64,
                                          BA->getOffset());
    return DAG.getNode(MahoragaISD::GA_WRAP, DL, MVT::i64, T);
  }
  case ISD::ConstantPool: {
    auto *CP = cast<ConstantPoolSDNode>(Op);
    SDValue T = DAG.getTargetConstantPool(CP->getConstVal(), MVT::i64,
                                          CP->getAlign(), CP->getOffset());
    return DAG.getNode(MahoragaISD::GA_WRAP, DL, MVT::i64, T);
  }
  case ISD::ExternalSymbol: {
    auto *ES = cast<ExternalSymbolSDNode>(Op);
    SDValue T = DAG.getTargetExternalSymbol(ES->getSymbol(), MVT::i64);
    return DAG.getNode(MahoragaISD::GA_WRAP, DL, MVT::i64, T);
  }
  case ISD::SDIV:
  case ISD::UDIV:
  case ISD::SREM:
  case ISD::UREM: {
    const char *Name = (Op.getOpcode() == ISD::SDIV) ? "__divdi3" :
                       (Op.getOpcode() == ISD::UDIV) ? "__udivdi3" :
                       (Op.getOpcode() == ISD::SREM) ? "__moddi3" : "__umoddi3";
    TargetLowering::ArgListTy Args;
    for (unsigned i = 0; i < 2; ++i)
      Args.emplace_back(Op.getOperand(i), Type::getInt64Ty(*DAG.getContext()),
                        Attribute::None);
    SDValue Callee = DAG.getTargetExternalSymbol(Name, MVT::i64);
    TargetLowering::CallLoweringInfo CLI(DAG);
    CLI.setDebugLoc(DL)
        .setChain(DAG.getEntryNode())
        .setLibCallee(CallingConv::C, Type::getInt64Ty(*DAG.getContext()),
                      Callee, std::move(Args));
    return LowerCallTo(CLI).first;
  }
  case ISD::VASTART: {
    MachineFunction &MF = DAG.getMachineFunction();
    auto *MFI = MF.getInfo<MahoragaFunctionInfo>();
    SDValue Base = DAG.getFrameIndex(MFI->getVarArgsFrameIndex(), MVT::i64);
    return DAG.getStore(Op.getOperand(0), DL, Base, Op.getOperand(1),
                        MachinePointerInfo());
  }
  default:
    return SDValue();
  }
}

SDValue MahoragaTargetLowering::LowerFormalArguments(
    SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
    const SmallVectorImpl<ISD::InputArg> &Ins, const SDLoc &DL,
    SelectionDAG &DAG, SmallVectorImpl<SDValue> &InVals) const {
  MachineFunction &MF = DAG.getMachineFunction();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  MachineRegisterInfo &MRI = MF.getRegInfo();

  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, ArgLocs, *DAG.getContext());
  CCInfo.AnalyzeFormalArguments(Ins, CC_Mahoraga64);

  for (unsigned i = 0; i < ArgLocs.size(); ++i) {
    CCValAssign &VA = ArgLocs[i];
    if (VA.isRegLoc()) {
      Register VReg = MRI.createVirtualRegister(&Mahoraga::GPRRegClass);
      MRI.addLiveIn(VA.getLocReg(), VReg);
      SDValue ArgVal = DAG.getCopyFromReg(Chain, DL, VReg, MVT::i64);
      if (VA.getLocInfo() == CCValAssign::SExt)
        ArgVal = DAG.getNode(ISD::AssertSext, DL, MVT::i64, ArgVal,
                             DAG.getValueType(VA.getValVT()));
      else if (VA.getLocInfo() == CCValAssign::ZExt)
        ArgVal = DAG.getNode(ISD::AssertZext, DL, MVT::i64, ArgVal,
                             DAG.getValueType(VA.getValVT()));
      if (VA.getValVT() != MVT::i64)
        ArgVal = DAG.getNode(ISD::TRUNCATE, DL, VA.getValVT(), ArgVal);
      InVals.push_back(ArgVal);
    } else {
      int FI = MFI.CreateFixedObject(8, VA.getLocMemOffset(), true);
      SDValue FIN = DAG.getFrameIndex(FI, MVT::i64);
      SDValue L = DAG.getLoad(MVT::i64, DL, Chain, FIN,
                              MachinePointerInfo::getFixedStack(MF, FI));
      if (VA.getValVT() != MVT::i64)
        L = DAG.getNode(ISD::TRUNCATE, DL, VA.getValVT(), L);
      InVals.push_back(L);
    }
  }
  // If variadic, spill any unallocated arg regs (a0..a7) immediately below the
  // incoming stack arguments (offset 0) so void*-based va_list / va_arg walks
  // register args and stack overflow args as one contiguous 8-byte array.
  if (IsVarArg) {
    static const MCPhysReg ArgRegs[] = {
        Mahoraga::R10, Mahoraga::R11, Mahoraga::R12, Mahoraga::R13,
        Mahoraga::R14, Mahoraga::R15, Mahoraga::R16, Mahoraga::R17};
    auto *MHFI = MF.getInfo<MahoragaFunctionInfo>();
    unsigned FirstUnalloc = CCInfo.getFirstUnallocated(ArgRegs);
    unsigned NumSave = 8 - FirstUnalloc;
    if (NumSave > 0) {
      int64_t SaveSize = static_cast<int64_t>(NumSave * 8);
      int VAFI = MFI.CreateFixedObject(SaveSize, -SaveSize, true);
      MHFI->setVarArgsFrameIndex(VAFI);
      MHFI->setVarArgsSaveSize(static_cast<unsigned>(SaveSize));
      SmallVector<SDValue, 8> Stores;
      for (unsigned i = 0; i < NumSave; ++i) {
        Register VReg = MRI.createVirtualRegister(&Mahoraga::GPRRegClass);
        MRI.addLiveIn(ArgRegs[FirstUnalloc + i], VReg);
        SDValue Val = DAG.getCopyFromReg(Chain, DL, VReg, MVT::i64);
        SDValue Ptr = DAG.getNode(
            ISD::ADD, DL, MVT::i64, DAG.getFrameIndex(VAFI, MVT::i64),
            DAG.getConstant(i * 8, DL, MVT::i64));
        Stores.push_back(DAG.getStore(
            Chain, DL, Val, Ptr,
            MachinePointerInfo::getFixedStack(MF, VAFI, i * 8)));
      }
      Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Stores);
    } else {
      int VAFI = MFI.CreateFixedObject(8, CCInfo.getStackSize(), true);
      MHFI->setVarArgsFrameIndex(VAFI);
      MHFI->setVarArgsSaveSize(0);
    }
  }
  return Chain;
}

SDValue MahoragaTargetLowering::LowerCall(
    TargetLowering::CallLoweringInfo &CLI,
    SmallVectorImpl<SDValue> &InVals) const {
  SelectionDAG &DAG = CLI.DAG;
  SDLoc &DL = CLI.DL;
  SmallVectorImpl<ISD::OutputArg> &Outs = CLI.Outs;
  SmallVectorImpl<SDValue> &OutVals = CLI.OutVals;
  SmallVectorImpl<ISD::InputArg> &Ins = CLI.Ins;
  SDValue Chain = CLI.Chain;
  SDValue Callee = CLI.Callee;
  CallingConv::ID CallConv = CLI.CallConv;
  MachineFunction &MF = DAG.getMachineFunction();
  CLI.IsTailCall = false;

  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CallConv, CLI.IsVarArg, MF, ArgLocs, *DAG.getContext());
  CCInfo.AnalyzeCallOperands(Outs, CC_Mahoraga64);

  unsigned NumBytes = alignTo(CCInfo.getStackSize(), 16);
  Chain = DAG.getCALLSEQ_START(Chain, NumBytes, 0, DL);

  SmallVector<std::pair<unsigned, SDValue>, 8> RegsToPass;
  SmallVector<SDValue, 8> MemOpChains;
  SDValue SP = DAG.getCopyFromReg(Chain, DL, Mahoraga::R2, MVT::i64);

  for (unsigned i = 0; i < ArgLocs.size(); ++i) {
    CCValAssign &VA = ArgLocs[i];
    SDValue Arg = OutVals[i];
    if (VA.getLocInfo() == CCValAssign::SExt)
      Arg = DAG.getNode(ISD::SIGN_EXTEND, DL, MVT::i64, Arg);
    else if (VA.getLocInfo() == CCValAssign::ZExt)
      Arg = DAG.getNode(ISD::ZERO_EXTEND, DL, MVT::i64, Arg);
    else if (VA.getLocInfo() == CCValAssign::AExt)
      Arg = DAG.getNode(ISD::ANY_EXTEND, DL, MVT::i64, Arg);
    if (VA.isRegLoc()) {
      RegsToPass.emplace_back(VA.getLocReg(), Arg);
    } else {
      SDValue Ptr = DAG.getNode(ISD::ADD, DL, MVT::i64, SP,
                                DAG.getConstant(VA.getLocMemOffset(), DL, MVT::i64));
      MemOpChains.push_back(
          DAG.getStore(Chain, DL, Arg, Ptr, MachinePointerInfo()));
    }
  }
  if (!MemOpChains.empty())
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, MemOpChains);

  SDValue InGlue;
  for (auto &R : RegsToPass) {
    Chain = DAG.getCopyToReg(Chain, DL, R.first, R.second, InGlue);
    InGlue = Chain.getValue(1);
  }

  if (auto *G = dyn_cast<GlobalAddressSDNode>(Callee))
    Callee = DAG.getTargetGlobalAddress(G->getGlobal(), DL, MVT::i64, G->getOffset());
  else if (auto *E = dyn_cast<ExternalSymbolSDNode>(Callee))
    Callee = DAG.getTargetExternalSymbol(E->getSymbol(), MVT::i64);

  SmallVector<SDValue, 8> Ops;
  Ops.push_back(Chain);
  Ops.push_back(Callee);
  for (auto &R : RegsToPass)
    Ops.push_back(DAG.getRegister(R.first, MVT::i64));
  const TargetRegisterInfo *TRI = MF.getSubtarget().getRegisterInfo();
  Ops.push_back(DAG.getRegisterMask(TRI->getCallPreservedMask(MF, CallConv)));
  if (InGlue.getNode())
    Ops.push_back(InGlue);

  SDVTList NodeTys = DAG.getVTList(MVT::Other, MVT::Glue);
  Chain = DAG.getNode(MahoragaISD::CALL, DL, NodeTys, Ops);
  InGlue = Chain.getValue(1);

  Chain = DAG.getCALLSEQ_END(Chain, NumBytes, 0, InGlue, DL);
  InGlue = Chain.getValue(1);

  SmallVector<CCValAssign, 16> RVLocs;
  CCState RVInfo(CallConv, CLI.IsVarArg, MF, RVLocs, *DAG.getContext());
  RVInfo.AnalyzeCallResult(Ins, RetCC_Mahoraga64);
  for (auto &VA : RVLocs) {
    SDValue CR = DAG.getCopyFromReg(Chain, DL, VA.getLocReg(), MVT::i64, InGlue);
    SDValue Val = CR.getValue(0);
    Chain = CR.getValue(1);
    InGlue = CR.getValue(2);
    if (VA.getValVT() != MVT::i64)
      Val = DAG.getNode(ISD::TRUNCATE, DL, VA.getValVT(), Val);
    InVals.push_back(Val);
  }
  return Chain;
}

SDValue MahoragaTargetLowering::LowerReturn(
    SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
    const SmallVectorImpl<ISD::OutputArg> &Outs,
    const SmallVectorImpl<SDValue> &OutVals, const SDLoc &DL,
    SelectionDAG &DAG) const {
  SmallVector<CCValAssign, 4> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, DAG.getMachineFunction(), RVLocs,
                 *DAG.getContext());
  CCInfo.AnalyzeReturn(Outs, RetCC_Mahoraga64);

  SDValue Glue;
  SmallVector<SDValue, 4> RetOps(1, Chain);
  for (unsigned i = 0; i < RVLocs.size(); ++i) {
    CCValAssign &VA = RVLocs[i];
    SDValue Val = OutVals[i];
    if (VA.getLocInfo() == CCValAssign::SExt)
      Val = DAG.getNode(ISD::SIGN_EXTEND, DL, MVT::i64, Val);
    else if (VA.getLocInfo() == CCValAssign::ZExt)
      Val = DAG.getNode(ISD::ZERO_EXTEND, DL, MVT::i64, Val);
    else if (VA.getLocInfo() == CCValAssign::AExt)
      Val = DAG.getNode(ISD::ANY_EXTEND, DL, MVT::i64, Val);
    Chain = DAG.getCopyToReg(Chain, DL, VA.getLocReg(), Val, Glue);
    Glue = Chain.getValue(1);
    RetOps.push_back(DAG.getRegister(VA.getLocReg(), MVT::i64));
  }
  RetOps[0] = Chain;
  if (Glue.getNode())
    RetOps.push_back(Glue);
  return DAG.getNode(MahoragaISD::RET, DL, MVT::Other, RetOps);
}

TargetLowering::ConstraintType
MahoragaTargetLowering::getConstraintType(StringRef Constraint) const {
  if (Constraint.size() == 1 && Constraint[0] == 'r')
    return C_RegisterClass;
  return TargetLowering::getConstraintType(Constraint);
}

std::pair<unsigned, const TargetRegisterClass *>
MahoragaTargetLowering::getRegForInlineAsmConstraint(
    const TargetRegisterInfo *TRI, StringRef Constraint, MVT VT) const {
  if (Constraint == "r")
    return {0U, &Mahoraga::GPRRegClass};
  return TargetLowering::getRegForInlineAsmConstraint(TRI, Constraint, VT);
}
