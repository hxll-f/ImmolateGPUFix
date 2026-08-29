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
