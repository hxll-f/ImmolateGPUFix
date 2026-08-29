// Standalone clBuildProgram timing harness.
// Replicates immolate.c's exact source assembly, then times ONLY the build.
#define CL_TARGET_OPENCL_VERSION 100
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <CL/cl.h>

#define MAX_CODE_SIZE (4000000)

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

int main(int argc, char** argv) {
    unsigned platformID = 0, deviceID = 0;
    const char* filter = "joe_run";
    const char* extra = "";
    const char* searchfile = "search.cl";
    int dumpbin = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-p")) platformID = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-d")) deviceID = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-f")) filter = argv[++i];
        else if (!strcmp(argv[i], "-o")) extra = argv[++i];
        else if (!strcmp(argv[i], "-k")) searchfile = argv[++i];
        else if (!strcmp(argv[i], "-b")) dumpbin = 1;
    }

    char* code = malloc(MAX_CODE_SIZE);
    char* buf  = malloc(MAX_CODE_SIZE);
    snprintf(code, MAX_CODE_SIZE, "#include \"filters/%s.cl\"\n\n", filter);
    FILE* fp = fopen(searchfile, "r");
    if (!fp) { fprintf(stderr, "no %s\n", searchfile); return 1; }
    size_t n = fread(buf, 1, MAX_CODE_SIZE - 1, fp);
    buf[n] = '\0';
    fclose(fp);
    strcat(code, buf);
    size_t codeSize = strlen(code);

    cl_int err;
    cl_platform_id plats[8];
    cl_uint np;
    clGetPlatformIDs(8, plats, &np);
    if (platformID >= np) { fprintf(stderr, "bad platform\n"); return 1; }
    cl_device_id devs[8];
    cl_uint nd;
    clGetDeviceIDs(plats[platformID], CL_DEVICE_TYPE_ALL, 8, devs, &nd);
    if (deviceID >= nd) { fprintf(stderr, "bad device\n"); return 1; }
    cl_device_id dev = devs[deviceID];

    char dname[256] = {0};
    clGetDeviceInfo(dev, CL_DEVICE_NAME, sizeof dname, dname, NULL);

    cl_context ctx = clCreateContext(NULL, 1, &dev, NULL, NULL, &err);
    if (err != CL_SUCCESS) { fprintf(stderr, "ctx err %d\n", err); return 1; }

    cl_program prog = clCreateProgramWithSource(ctx, 1, (const char**)&code, &codeSize, &err);
    if (err != CL_SUCCESS) { fprintf(stderr, "prog err %d\n", err); return 1; }

    char opts[2048];
    snprintf(opts, sizeof opts, "-I \".\" %s", extra);

    fprintf(stderr, "[device] %s\n[filter] %s\n[opts]   %s\n[src]    %zu bytes\n",
            dname, filter, opts, codeSize);
    fflush(stderr);

    double t0 = now();
    err = clBuildProgram(prog, 1, &dev, opts, NULL, NULL);
    double t1 = now();

    size_t logLen = 0;
    clGetProgramBuildInfo(prog, dev, CL_PROGRAM_BUILD_LOG, 0, NULL, &logLen);
    if (logLen > 2) {
        char* log = calloc(logLen + 1, 1);
        clGetProgramBuildInfo(prog, dev, CL_PROGRAM_BUILD_LOG, logLen, log, NULL);
        fprintf(stderr, "[log] %s\n", log);
    }
    if (err != CL_SUCCESS) {
        printf("BUILD_FAILED err=%d time=%.3f\n", err, t1 - t0);
        return 2;
    }

    if (dumpbin) {
        size_t binSize = 0;
        clGetProgramInfo(prog, CL_PROGRAM_BINARY_SIZES, sizeof binSize, &binSize, NULL);
        fprintf(stderr, "[binary] %zu bytes\n", binSize);
        char* bin = malloc(binSize);
        clGetProgramInfo(prog, CL_PROGRAM_BINARIES, sizeof(char*), &bin, NULL);
        FILE* bf = fopen("/tmp/cl_binary.out", "wb");
        if (bf) { fwrite(bin, 1, binSize, bf); fclose(bf); }
    }

    printf("BUILD_OK time=%.3f\n", t1 - t0);
    return 0;
}
