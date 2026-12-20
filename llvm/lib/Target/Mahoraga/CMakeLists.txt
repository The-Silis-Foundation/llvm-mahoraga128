add_llvm_component_group(Mahoraga)

set(LLVM_TARGET_DEFINITIONS Mahoraga.td)

llvm_tablegen(MahoragaGenRegisterInfo.inc -gen-register-info)
llvm_tablegen(MahoragaGenInstrInfo.inc -gen-instr-info)
llvm_tablegen(MahoragaGenSubtargetInfo.inc -gen-subtarget)
llvm_tablegen(MahoragaGenCallingConv.inc -gen-callingconv)
llvm_tablegen(MahoragaGenDAGISel.inc -gen-dag-isel)

add_public_tablegen_target(MahoragaCommonTableGen)

add_llvm_target(MahoragaCodeGen
  MahoragaAsmPrinter.cpp
  MahoragaFrameLowering.cpp
  MahoragaISelDAGToDAG.cpp
  MahoragaISelLowering.cpp
  MahoragaInstrInfo.cpp
  MahoragaRegisterInfo.cpp
  MahoragaSubtarget.cpp
  MahoragaTargetMachine.cpp

  LINK_COMPONENTS
  AsmPrinter
  CodeGen
  CodeGenTypes
  Core
  MC
  MahoragaDesc
  MahoragaInfo
  SelectionDAG
  Support
  Target
  TargetParser

  ADD_TO_COMPONENT
  Mahoraga
)

add_subdirectory(AsmParser)
add_subdirectory(Disassembler)
add_subdirectory(MCTargetDesc)
add_subdirectory(TargetInfo)
