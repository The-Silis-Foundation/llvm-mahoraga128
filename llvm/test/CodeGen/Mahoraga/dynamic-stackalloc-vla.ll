; RUN: llc -mtriple=mahoraga64-unknown-linux-musl < %s | FileCheck %s

; Verify DYNAMIC_STACKALLOC adjusts sp and that emitEpilogue restores sp from
; fp (s0) before popping saved s0/ra so VLA/alloca functions never read garbage
; from the dynamically allocated buffer.

declare void @use_buf(ptr)

define i64 @vla_epilogue(i64 %n) {
; CHECK-LABEL: vla_epilogue:
; CHECK:       GCU0.TRIG_CALL
; CHECK:       IMM(-32) -> t0
; CHECK-NEXT:  s0 -> ALU0.A
; CHECK-NEXT:  t0 -> ALU0.TRIG_ADD
; CHECK-NEXT:  nop
; CHECK-NEXT:  ALU0.RES -> sp
; CHECK:       LSU0.RDATA -> s0
; CHECK:       LSU0.RDATA -> ra
; CHECK:       ra -> GCU0.TRIG_JUMP
entry:
  %buf = alloca i8, i64 %n, align 16
  call void @use_buf(ptr %buf)
  %v = load i8, ptr %buf, align 1
  %z = zext i8 %v to i64
  ret i64 %z
}
