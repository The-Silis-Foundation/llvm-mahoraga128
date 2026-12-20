# RUN: llvm-mc -triple=mahoraga64-unknown-elf -filetype=obj %s -o %t.o
# RUN: llvm-readelf -h -r %t.o | FileCheck %s --check-prefix=OBJ
# RUN: llvm-objdump -d %t.o | FileCheck %s --check-prefix=DIS

# OBJ: Class:                             ELF64
# OBJ: Data:                              2's complement, little endian
# OBJ: Machine:                           Mahoraga TTA-SWAR Processor
# OBJ: Flags:                             0x1
# OBJ: R_MAHORAGA_ABS_LO32
# OBJ: R_MAHORAGA_CALL

# DIS: nop
# DIS: halt

	.text
	.globl _start
_start:
	nop
	csrw_imm 0x03, 0x40
	li a0, %lo32(msg)
	call ext_fn
	halt

	.section .rodata
msg:
	.asciz "OK"
