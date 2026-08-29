# ImmolateGPUFix

A fork of [**SpectralPack/Immolate**](https://github.com/SpectralPack/Immolate) — an OpenCL seed searcher for Balatro — that fixes a pathological kernel compile time on NVIDIA's OpenCL driver, plus a floating-point correctness bug that made GPU results disagree with CPU results.

On an RTX 3060, a moderately complex filter went from **never finishing its build** (aborted at 4.5 min / 4.7 GB RSS) to **11.2 seconds**, with search results verified bit-identical.

> Upstream documentation is preserved at [`docs/upstream_readme.md`](docs/upstream_readme.md).
> Licensed **CC BY-NC-SA 4.0**, same as upstream. See [Attribution](#attribution).

---

## The problem

Filters that compile in milliseconds under POCL (CPU) would take many minutes — or never finish — under NVIDIA's OpenCL JIT. Reproduced identically on an RTX 3060 and a rented A100 PCIe, ruling out host contention.

This was never specific to one filter. Stock upstream filters break too: `cavendish` was killed at 5.5 GB, `most_jokers` took 125.6 s, `analyzer` was killed at 6 GB.

## Root cause

`get_node_child()` in `lib/instance.cl` was being **inlined at every RNG call site**. Its body carries the `text` struct machinery, and `text` was `char str[256]` — a 260-byte struct passed and returned **by value** through `text_concat` chains. NVIDIA's in-driver LLVM scalarizes the resulting alloca/memcpy explosion superlinearly.

The engine alone compiles in **0.23 s**. A *single* `random_simple()` call costs **3.97 s**. A *single* `next_shop_item()` costs **54.7 s / 2.2 GB**. Cost scales with the number of inlined RNG call sites, not with filter logic.

Two things that were **not** the cause, both measured and ruled out:

- **Loop unrolling.** `#pragma unroll 1` on every top-level loop changed build time by less than 0.3 % (95.6 s → 95.3 s). Data-driven loop restructuring neither caused nor fixed this.
- **`-cl-opt-disable`.** It first fails to build at all (`ptxas fatal: Unresolved extern function 'set_text_length'` — a C99 `inline`-linkage bug, fixed here via `static inline`). Once building, it is a bad trade: 51 s build, and runtime **>17× slower**.

## The fix

Four changes, all in `lib/`:

| File | Change | Why |
| --- | --- | --- |
| `lib/instance.cl` | `IMMOLATE_NOINLINE` on `get_node_child` | Stops the inline explosion. The main win. |
| `lib/util.cl` | `TEXT_MAX` 256 → 64; `inline` → `static inline` | Real maximum is 58 chars + NUL. Shrinks `text` 260 → 68 bytes, improving both build time and GPU occupancy. |
| `lib/immolate.cl` | `#pragma OPENCL FP_CONTRACT OFF` + the macro | Correctness — see below. |
| `lib/debug.cl` | `IMMOLATE_NOINLINE` on `print_item` | A ~490-line switch inlined at every call site; rescues `analyzer`. |

No build flags required. `nvidia-compile-fix.patch` applies the same changes to an upstream checkout.

## Also fixed: GPU results were silently wrong

Independent of compile time, NVIDIA and POCL **disagreed on scores** — e.g. one seed scored 13 on NVIDIA and 12 on POCL.

The cause is FMA contraction collapsing `a*b + c` inside `pseudohash()`, which defeats the deliberate `int_part` / `fract_part` rounding decomposition the algorithm depends on to match Balatro's RNG. `#pragma OPENCL FP_CONTRACT OFF` fixes it.

This bug is present in upstream and affects **any** NVIDIA GPU search, not just large filters. Verified not to be caused by the other changes here: the divergence is identical at `TEXT_MAX=256` and `TEXT_MAX=64`, and `pow`/`round`/`sqrt` are bit-identical between the two backends.

## Also fixed: seeds containing `Z` were never searched

`s_skip()` — how each thread jumps to its starting seed — was **not injective**. The branchless version introduced upstream in `d6dafdb` (PR #30, "branchless-seeding") maps every exact multiple of 35 onto an already-visited seed, so the searcher visited some seeds twice and **never visited others at all**. Any seed containing `Z` was unreachable.

Against the `s_next` loop it replaced, from seed `"1"` over 65536 skips:

| Implementation | Distinct | Duplicates |
| --- | --- | --- |
| old `s_next` loop | 65536 | **0** |
| branchless (`d6dafdb`) | 62491 | **3045** (`"Z1"` collapses to `"1"`) |

The loss scales with thread count, since thread *i* starts at `s_skip(base, i)` and global size is `g²`:

| `-g` | 8 | 16 | 32 | 64 | 128 | 256 |
| --- | --- | --- | --- | --- | --- | --- |
| duplicate thread starts | 1 | 7 | 29 | 219 | 910 | **4830** (7.4 %) |

On an RTX 3060 at `-g 256` this silently dropped a real hit from a 200,000-seed range; at `-g 128` a 5,000-seed sweep covered only 4,722 distinct seeds.

The seed space is **bijective** base-35 (`""`=0, `"1"`=1, `"Z"`=35, `"11"`=36) — plain base-35 does not apply, because there is no zero digit. The fix converts to that index, adds *n*, and converts back: still O(log n), and injective.

Verified to reproduce the `s_next` reference exactly (0 mismatches over 20,000 skips from each of `"1"`, `"Z"`, `"19"`, `"ZZ"`, `"ABC"`) and to be fully injective over 200,000 seeds. On GPU a 5,000-seed sweep now covers **5000/5000** distinct seeds at `-g` 16, 128 and 256, surfacing 278 `Z` seeds that were previously unreachable. Per-seed scoring is unchanged.

## Measurements

RTX 3060, cold builds (`CUDA_CACHE_DISABLE=1`). The test filter lives on the [`Testing`](../../tree/Testing) branch.

| Config | Build | 2 M seeds | seeds/sec |
| --- | --- | --- | --- |
| Upstream baseline | **>4.5 min, aborted at 4.7 GB** | — | — |
| `#pragma unroll 1` | 95.3 s (no effect) | — | — |
| `-cl-opt-disable` | 51.3 s | **>20 min, aborted** | <1.7 k |
| `noinline` only | 14.0 s | 73.1 s | 27.4 k |
| `TEXT_MAX=64` only | 134.7 s | 61.6 s | 32.5 k |
| **Both (this repo)** | **11.2 s** | 50–61 s | **33–40 k** |
| POCL (12-core CPU) | 0.83 s | 267.2 s | 7.5 k |

Stock upstream filters, before → after:

| Filter | Before | After |
| --- | --- | --- |
| `cavendish` | killed at 5.5 GB | **6.9 s** |
| `most_jokers` | 125.6 s | **2.3 s** |
| `analyzer` | killed at 6 GB | **13.9 s** |
| `perkeo_observatory` | — | 1.7 s |

Throughput spread reflects the GPU also driving a desktop; a dedicated card will be cleaner.

## Correctness verification

Search semantics are unchanged. Over a 200,000-seed range, hits are **byte-identical** across:

- NVIDIA with the fix
- POCL with the fix
- POCL **before** the fix (the pre-existing reference)

Equivalence was also checked with a wide-range checksum filter accumulating boss, voucher, tag, shop-item and pack draws across multiple antes, so a divergence in any RNG stream would surface as a different score. `noinline` was confirmed semantics-neutral by a direct NVIDIA before/after comparison on a filter that builds both ways (identical results, 135 s → 8.5 s).

## Building and running

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake git ocl-icd-opencl-dev opencl-headers clinfo

ls /etc/OpenCL/vendors/          # must show nvidia.icd
clinfo -l

cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
./build/Immolate --list_devices  # note the NVIDIA platform id
```

**Run from the repository root** — the `-I` include path points at `build/`, so kernel `#include`s only resolve relative to the working directory.

```sh
./build/Immolate -f <filter> -p <platform> -d 0 -n 100000000 -c 90 -g 256
```

Do **not** set `CUDA_CACHE_DISABLE` in normal use; that is for cold-build measurement only. With NVIDIA's compute cache enabled, rebuilding an unchanged kernel takes ~0.015 s.

### Choosing `-g`

`-g` sets the OpenCL **work-group size** (`localSize = g`, `globalSize = g*g`), so it is bounded by the *kernel's* maximum work-group size — not the device's. This kernel uses tens of KB of private memory per work-item, so its limit is much lower than the device advertises: on an RTX 3060 the device reports 1024, but the kernel maximum is **256**, and `-g 512` fails with `CL_OUT_OF_RESOURCES` (-5).

Check before choosing a value on any new GPU:

```sh
gcc -O2 -o kinfo tools/kinfo.c -lOpenCL
./kinfo -p <platform> -d <device> -f <filter>
```

Use the reported *kernel* maximum, preferably a multiple of the reported preferred multiple (typically 32).

## Branches

- **`main`** — the engine fork with the fix. No personal filters.
- **`Testing`** — adds `filters/IRLRoze.cl`, a hand-transcribed run reconstruction used as the heavy real-world test case.

```sh
git clone -b Testing https://github.com/hxll-f/ImmolateGPUFix.git
cd ImmolateGPUFix
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
./build/Immolate -f IRLRoze -p <platform> -d 0 -n 100000000 -c 90 -g 256
```

## Known issue: `CACHE_SIZE` has no bounds check

`init_node()` in `lib/cache.cl` writes to `c->nodes[c->nextFreeNode]` with **no bounds check**. Exceeding a filter's `CACHE_SIZE` silently corrupts the `instance` struct rather than failing.

Measured on the test filter with `CACHE_SIZE 200`: typical usage 101–128 nodes, 4 seeds in 50,000 exceeded 150, maximum observed 150–160. That is real but thin headroom for a trillion-seed search. Raising to 256 measured free (7.3 s build, unchanged throughput, identical results). This is inherited from upstream and left unchanged here.

## Attribution

Derived from [SpectralPack/Immolate](https://github.com/SpectralPack/Immolate), based on the original C++ program by 00001H and MathIsFun_.

Licensed under [Creative Commons Attribution-NonCommercial-ShareAlike 4.0 International](LICENSE) (CC BY-NC-SA 4.0), the same license as upstream. You may share and adapt this work for non-commercial purposes with attribution, distributing derivatives under the same license.
