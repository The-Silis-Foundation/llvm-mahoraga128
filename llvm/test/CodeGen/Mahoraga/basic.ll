; RUN: llc -mtriple=mahoraga64-unknown-elf < %s | FileCheck %s

; CHECK-LABEL: add_mul:
; CHECK: GCU0.TRIG_CSR_RD
define i64 @add_mul(i64 %a, i64 %b, i64 %c) {
  %m = mul i64 %a, %b
  %r = add i64 %m, %c
  ret i64 %r
}

; CHECK-LABEL: amo_add:
; CHECK: LSU0.TRIG_LR_D
; CHECK: LSU0.TRIG_SC_D
define i64 @amo_add(ptr %p, i64 %v) {
  %old = atomicrmw add ptr %p, i64 %v seq_cst
  ret i64 %old
}
