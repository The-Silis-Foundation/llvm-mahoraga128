# REQUIRES: mahoraga
# RUN: llvm-mc -triple=mahoraga64-unknown-elf -filetype=obj %s -o %t.o
# RUN: ld.lld -Ttext=0x10000 %t.o -o %t.elf
# RUN: llvm-readelf -h %t.elf | FileCheck %s

# CHECK: Class:                             ELF64
# CHECK: Machine:                           Mahoraga TTA-SWAR Processor
# CHECK: Flags:                             0x1

	.text
	.globl _start
_start:
	li a0, %lo32(target)
	call target
	halt
target:
	ret
