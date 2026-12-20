// RUN: %clang_cc1 -triple mahoraga64-unknown-elf -emit-llvm -O2 -o - %s | FileCheck %s

// CHECK: target datalayout = "e-m:e-p:64:64-i64:64-i128:128-n64-S128"
// CHECK: target triple = "mahoraga64-unknown-unknown-elf"

#ifndef __mahoraga64__
#error "__mahoraga64__ not defined"
#endif
#ifndef __LP64__
#error "__LP64__ not defined"
#endif

long lp64_check(long a, long b) { return a + b; }

unsigned long read_cfg0(void) {
  unsigned long v;
  __asm__ volatile("csrr %0, 0x4a" : "=r"(v));
  return v;
}
