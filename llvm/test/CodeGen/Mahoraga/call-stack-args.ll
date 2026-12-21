; RUN: llc -mtriple=mahoraga64-unknown-linux-gnu -frame-pointer=all < %s | FileCheck %s

declare i64 @callee10(i64, i64, i64, i64, i64, i64, i64, i64, i64, i64)

; Ensure outgoing stack args for >8-argument calls never overwrite callee-saved
; registers (s3/s4) when frame-pointer=all is enabled.
; CHECK-LABEL: caller_with_fp:
; CHECK: IMM(-{{[0-9]+}}) -> ALU0.TRIG_ADD
; CHECK: GCU0.TRIG_CALL
define i64 @caller_with_fp(i64 %a, i64 %b, i64 %c, i64 %d, i64 %e) {
entry:
  %r1 = call i64 @callee10(i64 %a, i64 %b, i64 %c, i64 %d, i64 %e,
                           i64 1, i64 2, i64 3, i64 %a, i64 %b)
  %r2 = call i64 @callee10(i64 %r1, i64 %c, i64 %d, i64 %e, i64 %a,
                           i64 4, i64 5, i64 6, i64 %c, i64 %d)
  %sum = add i64 %r1, %r2
  %sum2 = add i64 %sum, %e
  ret i64 %sum2
}
