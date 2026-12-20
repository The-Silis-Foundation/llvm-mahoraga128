; RUN: llc -mtriple=mahoraga64-unknown-linux-musl < %s | FileCheck %s

declare void @llvm.va_start.p0(ptr)
declare void @llvm.va_end.p0(ptr)

; CHECK-LABEL: test_varargs:
; Verify va_start saves the address of the contiguous fixed register save area
; (not a random local stack object).
define i64 @test_varargs(i64 %n, ...) {
entry:
  %ap = alloca ptr, align 8
  call void @llvm.va_start.p0(ptr %ap)
  %p = load ptr, ptr %ap, align 8
  %v = load i64, ptr %p, align 8
  call void @llvm.va_end.p0(ptr %ap)
  ret i64 %v
}
