// Convert between a seed and its index in Immolate's seed space, so a long
// search can be split into resumable chunks.
//   seedat -i <index>   -> print the seed at that index
//   seedat -s <seed>    -> print that seed's index
// The space is bijective base-35: ""=0, "1"=1, "Z"=35, "11"=36, ... "ZZZZZZZZ"=2318107019761.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static const char* SC = "123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static const long NC = 35;

static long seed_to_index(const char* s) {
    long v = 0;
    for (const char* p = s; *p; p++) {
        const char* q = strchr(SC, *p);
        if (!q) { fprintf(stderr, "bad seed character '%c' (valid: %s)\n", *p, SC); exit(1); }
        v = v * NC + (long)(q - SC) + 1;
    }
    return v;
}
static void index_to_seed(long v, char* out) {
    char tmp[16]; int L = 0;
    while (v > 0 && L < 8) { v--; tmp[L++] = SC[v % NC]; v /= NC; }
    for (int i = 0; i < L; i++) out[i] = tmp[L - 1 - i];
    out[L] = '\0';
}
int main(int argc, char** argv) {
    if (argc == 3 && !strcmp(argv[1], "-i")) {
        long v = atol(argv[2]);
        long max = 2318107019760L;  // 35+35^2+...+35^8; index 0 is the empty seed
        if (v < 0 || v > max) { fprintf(stderr, "index out of range [0,%ld]\n", max); return 1; }
        char out[16]; index_to_seed(v, out);
        printf("%s\n", out);
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "-s")) {
        printf("%ld\n", seed_to_index(argv[2]));
        return 0;
    }
    fprintf(stderr, "usage: seedat -i <index> | -s <seed>\n");
    return 1;
}
