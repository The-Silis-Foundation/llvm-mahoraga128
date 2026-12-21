; RUN: llc -mtriple=mahoraga64-unknown-linux-musl < %s | FileCheck %s

; Verify callee-saved s0 (r8) is spilled and restored when frame pointer is
; omitted (hasFP == false), preventing silent clobbering across calls.

declare i64 @ext_call(i64)

define i64 @omit_fp_saves_s0(i64 %x, i64 %y) {
; CHECK-LABEL: omit_fp_saves_s0:
; CHECK:       s0 -> LSU0.WDATA
; CHECK:       LSU0.RDATA -> s0
entry:
  %a = call i64 @ext_call(i64 %x)
  %b = call i64 @ext_call(i64 %y)
  %sum = add i64 %a, %b
  %out = add i64 %sum, %x
  ret i64 %out
}
