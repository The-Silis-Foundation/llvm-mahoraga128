//===-- MahoragaISelDAGToDAG.cpp - A dag to dag inst selector -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Mahoraga.h"
#include "MahoragaTargetMachine.h"
#include "llvm/CodeGen/SelectionDAGISel.h"

using namespace llvm;

#define DEBUG_TYPE "mahoraga-isel"

static int64_t encodeCondCode(ISD::CondCode CC) {
  switch (CC) {
  case ISD::SETEQ:  return 0;
  case ISD::SETNE:  return 1;
  case ISD::SETULT: return 2;
  case ISD::SETLT:  return 3;
  case ISD::SETUGT: return 4;
  case ISD::SETGT:  return 5;
  case ISD::SETULE: return 6;
  case ISD::SETLE:  return 7;
  case ISD::SETUGE: return 8;
  case ISD::SETGE:  return 9;
  default:          return 0;
  }
}

namespace {
class MahoragaDAGToDAGISel : public SelectionDAGISel {
public:
  MahoragaDAGToDAGISel(MahoragaTargetMachine &TM, CodeGenOptLevel OptLevel)
      : SelectionDAGISel(TM, OptLevel) {}

  void Select(SDNode *Node) override {
    if (Node->isMachineOpcode()) {
      Node->setNodeId(-1);
      return;
    }
    SDLoc DL(Node);
    switch (Node->getOpcode()) {
    case ISD::FrameIndex: {
      int FI = cast<FrameIndexSDNode>(Node)->getIndex();
      SDValue TFI = CurDAG->getTargetFrameIndex(FI, MVT::i64);
      ReplaceNode(Node, CurDAG->getMachineNode(
                            Mahoraga::P_ADDI, DL, MVT::i64, TFI,
                            CurDAG->getTargetConstant(0, DL, MVT::i64)));
      return;
    }
    case ISD::SETCC: {
      SDValue LHS = Node->getOperand(0);
      SDValue RHS = Node->getOperand(1);
      ISD::CondCode CC = cast<CondCodeSDNode>(Node->getOperand(2))->get();
      SDValue CCOp = CurDAG->getTargetConstant(encodeCondCode(CC), DL, MVT::i64);
      ReplaceNode(Node, CurDAG->getMachineNode(Mahoraga::P_CMP, DL, MVT::i64,
                                               LHS, RHS, CCOp));
      return;
    }
    case ISD::BR_CC: {
      SDValue Chain = Node->getOperand(0);
      ISD::CondCode CC = cast<CondCodeSDNode>(Node->getOperand(1))->get();
      SDValue LHS = Node->getOperand(2);
      SDValue RHS = Node->getOperand(3);
      SDValue Dest = Node->getOperand(4);
      SDValue CCOp = CurDAG->getTargetConstant(encodeCondCode(CC), DL, MVT::i64);
      ReplaceNode(Node, CurDAG->getMachineNode(Mahoraga::P_BRCC, DL, MVT::Other,
                                               {LHS, RHS, CCOp, Dest, Chain}));
      return;
    }
    case ISD::SELECT_CC: {
      SDValue LHS = Node->getOperand(0);
      SDValue RHS = Node->getOperand(1);
      SDValue TV = Node->getOperand(2);
      SDValue FV = Node->getOperand(3);
      ISD::CondCode CC = cast<CondCodeSDNode>(Node->getOperand(4))->get();
      SDValue CCOp = CurDAG->getTargetConstant(encodeCondCode(CC), DL, MVT::i64);
      SDNode *Cmp = CurDAG->getMachineNode(Mahoraga::P_CMP, DL, MVT::i64,
                                           LHS, RHS, CCOp);
      ReplaceNode(Node, CurDAG->getMachineNode(Mahoraga::P_SELECT, DL, MVT::i64,
                                               SDValue(Cmp, 0), TV, FV));
      return;
    }
    case ISD::ATOMIC_SWAP: {
      SDValue Chain = Node->getOperand(0);
      SDValue Ptr = Node->getOperand(1);
      SDValue Val = Node->getOperand(2);
      ReplaceNode(Node, CurDAG->getMachineNode(Mahoraga::P_ATOMIC_SWAP_D, DL,
                                               MVT::i64, MVT::Other, Ptr, Val, Chain));
      return;
    }
    case ISD::ATOMIC_LOAD_ADD: {
      SDValue Chain = Node->getOperand(0);
      SDValue Ptr = Node->getOperand(1);
      SDValue Val = Node->getOperand(2);
      ReplaceNode(Node, CurDAG->getMachineNode(Mahoraga::P_ATOMIC_ADD_D, DL,
                                               MVT::i64, MVT::Other, Ptr, Val, Chain));
      return;
    }
    default:
      break;
    }
    SelectCode(Node);
  }

#include "MahoragaGenDAGISel.inc"
};

class MahoragaDAGToDAGISelLegacy : public SelectionDAGISelLegacy {
public:
  static char ID;
  MahoragaDAGToDAGISelLegacy(MahoragaTargetMachine &TM,
                             CodeGenOptLevel OptLevel)
      : SelectionDAGISelLegacy(
            ID, std::make_unique<MahoragaDAGToDAGISel>(TM, OptLevel)) {}
};
char MahoragaDAGToDAGISelLegacy::ID = 0;
} // namespace

FunctionPass *llvm::createMahoragaISelDag(MahoragaTargetMachine &TM,
                                          CodeGenOptLevel OptLevel) {
  return new MahoragaDAGToDAGISelLegacy(TM, OptLevel);
}
