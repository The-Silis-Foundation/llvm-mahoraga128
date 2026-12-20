add_llvm_component_library(LLVMMahoragaInfo
  MahoragaTargetInfo.cpp

  LINK_COMPONENTS
  MC
  Support

  ADD_TO_COMPONENT
  Mahoraga
)
