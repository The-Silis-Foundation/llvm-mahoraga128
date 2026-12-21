; RUN: llc -mtriple=mahoraga64-unknown-linux-musl -mahoraga-enable-packetizer=true < %s | FileCheck %s --check-prefix=PACKED
; RUN: llc -mtriple=mahoraga64-unknown-linux-musl -mahoraga-enable-packetizer=false < %s | FileCheck %s --check-prefix=UNPACKED

; Verify:
; 1. Packetizer explicitly reloads ALU0.A on every op (trap/IRQ-safe because
;    ALU0.A is not saved/restored across traps or interrupts).
; 2. Packetizer uses LSU0's native Base+Offset AGU (eff = base + trig_off)
;    and fills the preceding ALU0 latency NOP in-place with IMM(Off) -> t0.
; 3. -mahoraga-enable-packetizer=false restores unpacked 1-move bundles.

declare void @ext_fn()

define void @store_pair_same_base(ptr %p, i64 %a, i64 %b) {
; PACKED-LABEL: store_pair_same_base:
; PACKED:       a0 -> ALU0.A
; PACKED:       ALU0.TRIG_ADD
; PACKED:       a0 -> ALU0.A
; PACKED:       ALU0.TRIG_ADD
;
; UNPACKED-LABEL: store_pair_same_base:
; UNPACKED:       a0 -> ALU0.A
; UNPACKED:       ALU0.TRIG_ADD
; UNPACKED:       a0 -> ALU0.A
; UNPACKED:       ALU0.TRIG_ADD
entry:
  %p1 = getelementptr i8, ptr %p, i64 8
  store i64 %a, ptr %p1, align 8
  %p2 = getelementptr i8, ptr %p, i64 16
  store i64 %b, ptr %p2, align 8
  ret void
}

define void @prologue_packed_store() {
; PACKED-LABEL: prologue_packed_store:
; PACKED:       sp -> ALU0.A
; PACKED-NEXT:  IMM(-16) -> ALU0.TRIG_ADD
; PACKED-NEXT:  IMM({{[0-9]+}}) -> t0
; PACKED-NEXT:  ALU0.RES -> sp
; PACKED-NEXT:  sp -> LSU0.ADDR ; ra -> LSU0.WDATA
; PACKED-NEXT:  t0 -> LSU0.TRIG_ST_D
; PACKED-NEXT:  IMM(0) -> GCU0.TRIG_CALL
; PACKED-NEXT:  IMM({{[0-9]+}}) -> t0
; PACKED-NEXT:  sp -> LSU0.ADDR
; PACKED-NEXT:  t0 -> LSU0.TRIG_LD_D
;
; UNPACKED-LABEL: prologue_packed_store:
; UNPACKED:       t0 -> ALU0.TRIG_ADD
; UNPACKED:       ALU0.RES -> t0
; UNPACKED:       t0 -> LSU0.ADDR ; ra -> LSU0.WDATA
; UNPACKED:       zero -> LSU0.TRIG_ST_D
entry:
  call void @ext_fn()
  ret void
}
