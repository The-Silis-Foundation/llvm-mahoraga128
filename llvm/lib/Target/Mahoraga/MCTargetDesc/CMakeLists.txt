add_llvm_component_library(LLVMMahoragaDesc
  MahoragaAsmBackend.cpp
  MahoragaELFObjectWriter.cpp
  MahoragaInstPrinter.cpp
  MahoragaMCAsmInfo.cpp
  MahoragaMCCodeEmitter.cpp
  MahoragaMCTargetDesc.cpp

  LINK_COMPONENTS
  BinaryFormat
  MC
  MahoragaInfo
  Support
  TargetParser

  ADD_TO_COMPONENT
  Mahoraga
)
