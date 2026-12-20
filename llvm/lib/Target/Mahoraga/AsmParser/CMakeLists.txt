add_llvm_component_library(LLVMMahoragaAsmParser
  MahoragaAsmParser.cpp

  LINK_COMPONENTS
  MC
  MCParser
  MahoragaDesc
  MahoragaInfo
  Support

  ADD_TO_COMPONENT
  Mahoraga
)
