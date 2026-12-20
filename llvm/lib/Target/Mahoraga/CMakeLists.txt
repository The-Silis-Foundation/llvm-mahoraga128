add_llvm_component_group(Mahoraga)

set(LLVM_TARGET_DEFINITIONS Mahoraga.td)

llvm_tablegen(MahoragaGenRegisterInfo.inc -gen-register-info)
llvm_tablegen(MahoragaGenInstrInfo.inc -gen-instr-info)
llvm_tablegen(MahoragaGenSubtargetInfo.inc -gen-subtarget)

add_public_tablegen_target(MahoragaCommonTableGen)

add_llvm_target(MahoragaCodeGen
  MahoragaTargetMachine.cpp

  LINK_COMPONENTS
  Core
  MC
  MahoragaDesc
  MahoragaInfo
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
