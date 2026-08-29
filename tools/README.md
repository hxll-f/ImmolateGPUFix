# clbuild - OpenCL build-time measurement harness

Times `clBuildProgram` in isolation, using the exact same source assembly as
`immolate.c` (prepends `#include "filters/<name>.cl"` to `search.cl`). Used to
produce the measurements in the top-level README.

```sh
gcc -O2 -o clbuild tools/clbuild.c -lOpenCL

# from the repo root, so kernel #includes resolve
CUDA_CACHE_DISABLE=1 ./clbuild -p <platform> -d <device> -f <filter> [-o "<build opts>"]
```

`CUDA_CACHE_DISABLE=1` forces a cold compile on NVIDIA; without it the driver
serves a cached binary and reports ~0.015s on the second run.
