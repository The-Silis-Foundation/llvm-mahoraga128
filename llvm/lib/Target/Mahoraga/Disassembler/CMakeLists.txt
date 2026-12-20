add_llvm_component_library(LLVMMahoragaDisassembler
  MahoragaDisassembler.cpp

  LINK_COMPONENTS
  MC
  MCDisassembler
  MahoragaDesc
  MahoragaInfo
  Support

  ADD_TO_COMPONENT
  Mahoraga
)
