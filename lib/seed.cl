// Some important definitions
__constant char SEEDCHARS[] = "123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
__constant int NUM_CHARS = 35;

int s_char_num(char c){
    return c - (49 + (c>57)*7);
}

typedef struct Seed {
    ulong8 data;
    int len;
} seed;
seed s_new_empty() {
    seed seed;
    seed.data = 0; //fills with zeros
    seed.len = 0;
    return seed;
}
seed s_new(__constant char* str_seed, int seed_size) {
    seed seed;
    for (int i = 0; i < seed_size; i++) {
        for (char j = 0; j < NUM_CHARS; j++) {
            if (SEEDCHARS[j] == str_seed[i]) {
                seed.data[i] = j;
            }
        }
    }
    seed.len = seed_size;
    return seed;
}

seed s_new_c8(char8 str_seed) {
    seed seed;
    for (int i = 0; i < 8; i++) {
        if (str_seed[i] == '\0') {
            seed.len = i;
            return seed;
        }
        seed.data[i] = s_char_num(str_seed[i]);
    }
    seed.len = 8;
    return seed;
}

char s_char_at(seed* s, int c) {
    return SEEDCHARS[s->data[c]];
}
// The seed space is bijective base-35: ""=0, "1"=1, ... "Z"=35, "11"=36, "12"=37.
// (Plain base-35 does not work here - there is no zero digit, so every length is
// a fresh range rather than a prefix of the next.)
long s_tell(seed* s) {
    long loc = 0;
    for (int i = 0; i < s->len; i++) {
        loc = loc*NUM_CHARS + (s->data[i] + 1);
    }
    return loc;
}
text s_to_string(seed* s) {
    text str;
    for (int i = 0; i < s->len; i++) {
        str.str[i]=s_char_at(s, i);
    }
    set_text_length(&str, s->len);
    return str;
}

void s_print(seed* s) {
    text s_str = s_to_string(s);
    printf("%s",s_str.str);
}
void s_print_rank(seed* s, long rank) {
    text s_str = s_to_string(s);
    printf("%s (%li)\n",s_str.str,rank);
}
void s_next(seed* s) {
    s->data[s->len-1] = (s->data[s->len-1]+1)%NUM_CHARS;
    int carry = s->data[s->len-1] == 0;
    for (int i = s->len - 2; (i >= 0 && carry); i--) {
        s->data[i] = (s->data[i]+carry)%NUM_CHARS;
        carry = carry & (s->data[i] == 0);
    }
    s->len += carry;
}
void s_skip(seed* s, long n) {
    // Convert to the bijective base-35 index, advance by n, convert back. O(log n),
    // and - unlike the previous branchless digit-wise version - injective: that one
    // mapped every exact multiple of NUM_CHARS onto an already-visited seed, so any
    // seed containing 'Z' was skipped entirely while others were searched twice.
    long v = s_tell(s) + n;
    ulong8 d = 0;
    int L = 0;
    while (v > 0 && L < 8) {   // L < 8 guards the ulong8; 35+35^2+...+35^8 is the whole space
        v--;
        d[L] = v % NUM_CHARS;
        v /= NUM_CHARS;
        L++;
    }
    s->len = L;
    for (int x = 0; x < L; x++) {
        s->data[L-1-x] = d[x];
    }
}
