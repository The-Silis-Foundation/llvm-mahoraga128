# LLVM / Clang-24 Backend for Mahoraga64 (`llvm-mahoraga128`)

[![Mahoraga128 RTL](https://img.shields.io/badge/RTL-mahoraga128-1f6feb?style=flat-square&logo=github)](https://github.com/The-Silis-Foundation/mahoraga128)
[![Linux 7.4 Port](https://img.shields.io/badge/Linux-7.4.0--rc7--mahoraga64-238636?style=flat-square&logo=linux)](https://github.com/The-Silis-Foundation/mahoraga128-linux)
[![OpenASIP Bare-Metal](https://img.shields.io/badge/Bare--Metal-mahoraga128--openasip-8957e5?style=flat-square&logo=github)](https://github.com/The-Silis-Foundation/mahoraga128-openasip)
[![Target](https://img.shields.io/badge/Target-mahoraga64--unknown--linux--musl-0969da?style=flat-square)]()
[![ELF](https://img.shields.io/badge/ELF-EM__MAHORAGA%20(0x4D48)-d29922?style=flat-square)]()

Native LLVM 24 (`clang-24`, `llc`, `llvm-mc`, `ld.lld`, `llvm-objdump`, `llvm-objcopy`, `llvm-ar`, `llvm-nm`) backend for the 64-bit **Mahoraga TTA-SWAR** processor.

> **Fork discipline:** Upstream LLVM (`main`) is kept untouched at its base commit (`b8c79beed`). All Mahoraga work lives on **`mahoraga/main`** and short-lived `mahoraga/*` feature branches with DCO sign-offs (`git commit -s`). Upstream `README.md` is intentionally preserved.

---

## Capabilities

- **Target triples:** `mahoraga64-unknown-linux-gnu` (kernel) and `mahoraga64-unknown-linux-musl` (userspace)
- **Object & ELF64 format:** `EM_MAHORAGA` (`0x4D48`), little-endian 64-bit compact TTA bundles (`G_BUNDLE_W=64`, `NUM_BUSES=4`)
- **Code generation:** Full `SelectionDAG` C/C++ lowering, GNU inline assembly, LP64 `va_arg` / `VASTART` save area, `ISD::DYNAMIC_STACKALLOC` / `STACKSAVE` / `STACKRESTORE` (VLAs & `alloca`), callee-saved `s0..s11` ABI (both with and without `-fomit-frame-pointer`), and VLA epilogue restoration (`sp = s0 - StackSize`)
- **Verified real-world workloads:**
  - Compiles upstream **Linux `7.4.0-rc7-mahoraga64`** (`CONFIG_MMU=y` `Sv39`)
  - Compiles static **`musl-1.2.5`** libc + `crt1.o`/`crti.o`/`crtn.o`
  - Compiles static **`BusyBox 1.36.1`** (`ash` + coreutils)

---

## Build (MC + `clang` + `lld`)

```bash
cmake -S llvm -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DLLVM_ENABLE_PROJECTS="clang;lld" \
  -DLLVM_TARGETS_TO_BUILD="" \
  -DLLVM_EXPERIMENTAL_TARGETS_TO_BUILD="Mahoraga"
ninja -C build clang lld llc llvm-mc llvm-objdump llvm-objcopy llvm-ar llvm-nm llvm-size FileCheck
```

---

## Regression Tests

```bash
llvm/utils/lit/lit.py -v build/test/CodeGen/Mahoraga
# Or run directly with llc + FileCheck:
for t in llvm/test/CodeGen/Mahoraga/*.ll; do
  ./build/bin/llc -mtriple=mahoraga64-unknown-linux-musl < "$t" | ./build/bin/FileCheck "$t"
done
```

Includes coverage for `basic.ll`, `varargs.ll`, `call-stack-args.ll`, `dynamic-stackalloc-vla.ll`, and `omit-fp-s0-callee-save.ll`.
