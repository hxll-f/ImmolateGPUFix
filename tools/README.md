# tools

Two small host programs used to produce the measurements in the top-level
README. Both are standalone — compile directly, no cmake needed.

Run both **from the repository root**, so kernel `#include`s resolve.

---

## `kinfo` — how large can `-g` be?

**Run this first on any new GPU.** Immolate sets `localSize = -g`, so `-g` is a
*work-group* size, not just a thread count. The maximum is a property of the
compiled kernel, not the device: this kernel needs tens of KB of private memory
per work-item, so its limit is far below what the device advertises. Exceeding
it fails at `clEnqueueNDRangeKernel` with `CL_OUT_OF_RESOURCES` (-5).

```sh
gcc -O2 -o kinfo tools/kinfo.c -lOpenCL
./kinfo -p <platform> -d <device> -f <filter>
```

Example (RTX 3060):

```
device                : NVIDIA GeForce RTX 3060
device max work group : 1024
KERNEL max work group : 256   <-- largest safe -g
preferred multiple    : 32
private mem / item    : 37168 bytes
```

The device claims 1024, but `-g 512` fails. Use the KERNEL number, and prefer a
multiple of the reported preferred multiple.

---

## `clbuild` — kernel build-time measurement

Times `clBuildProgram` in isolation, using the same source assembly as
`immolate.c` (prepends `#include "filters/<name>.cl"` to `search.cl`).

```sh
gcc -O2 -o clbuild tools/clbuild.c -lOpenCL
CUDA_CACHE_DISABLE=1 ./clbuild -p <platform> -d <device> -f <filter> [-o "<build opts>"]
```

`CUDA_CACHE_DISABLE=1` forces a cold compile on NVIDIA. Without it the driver
serves a cached binary and reports ~0.015s on the second run — useful in normal
operation, misleading when measuring.

---

## `seedat` — convert between a seed and its index

The seed space is bijective base-35, so every seed has an index in
`[0, 2318107019760]` (index 0 is the empty seed). Used to start a search at an
arbitrary offset.

```sh
gcc -O2 -o tools/seedat tools/seedat.c
./tools/seedat -i 5000        # -> 42U
./tools/seedat -s 42U         # -> 5000
```

## `search.sh` — chunked, resumable search

The searcher runs its whole `-n` range in **one kernel launch**, and OpenCL
`printf` only flushes when that launch completes. A single multi-hour run
therefore produces no output until it finishes, and loses everything if it is
interrupted. This splits the range into chunks, appending hits after each and
recording progress so it can resume.

```sh
tools/search.sh                                        # defaults
FILTER=joe_run CUTOFF=90 CHUNK=50000000 tools/search.sh
nohup tools/search.sh > run.log 2>&1 &                 # survives logout
```

Re-running resumes from `.search_state`; delete that file to start over.
Verified to produce output identical to a single run over the same range.
