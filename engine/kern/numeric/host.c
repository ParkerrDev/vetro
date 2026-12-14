// Linux x86-64 numeric stream adapter. All slice sizes are bytes.
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>

typedef struct {
    uintptr_t private_words[4];
    const unsigned char *src;
    size_t len, read;
    unsigned char *dst;
    size_t cap, written;
} Stream;

_Static_assert(sizeof(Stream) == 80, "KSM1 stream ABI");
extern long numeric_enter(Stream *);

// An ignored callback error must still reject the entire invocation.
static long reject(Stream *s, long code) {
    s->written = SIZE_MAX;
    return code;
}

static int valid(long len, long pos, long n) { return pos >= 0 && pos <= len && n >= 0 && n <= len - pos; }

long numeric_write(long fd, const unsigned char *base, long len, long pos, long n, Stream *s) {
    if (s->written > s->cap || fd != 1 || !valid(len, pos, n) || (size_t)n > s->cap - s->written)
        return reject(s, -22);
    if (n)
        memcpy(s->dst + s->written, base + pos, n);
    s->written += n;
    return n;
}

static float single(const unsigned char *p) {
    float v;
    memcpy(&v, p, 4);
    return v;
}

long numeric_read(long fd, unsigned char *base, long len, long pos, long n, Stream *s) {
    if (!valid(len, pos, n))
        return reject(s, -22);
    unsigned char *p = base + pos;
    if (fd == 0) {
        if ((size_t)n > s->len - s->read)
            n = s->len - s->read;
        if (n)
            memcpy(p, s->src + s->read, n);
        s->read += n;
        return n;
    }
    static double (*const unary[])(double) = {sin,   cos,  exp,   log,   tan, atan, asin,
                                              floor, ceil, round, trunc, erf, log2, acos};
    if (fd == 18 && n == 24) {
        float v = fmaf(single(p), single(p + 8), single(p + 16));
        memset(p, 0, 8);
        memcpy(p, &v, 4);
        return n;
    }
    if ((fd == 20 || fd == 21) && n == 8) {
        float v = fd == 20 ? sinf(single(p)) : cosf(single(p));
        memset(p, 0, 8);
        memcpy(p, &v, 4);
        return n;
    }
    double x, y;
    if (fd == 19 && n == 24) {
        double z;
        memcpy(&x, p, 8);
        memcpy(&y, p + 8, 8);
        memcpy(&z, p + 16, 8);
        x = fma(x, y, z);
        memcpy(p, &x, 8);
        return n;
    }
    if (fd >= 2 && fd < 16 && n == 8) {
        memcpy(&x, p, 8);
        x = unary[fd - 2](x);
    } else if ((fd == 16 || fd == 17) && n == 16) {
        memcpy(&x, p, 8);
        memcpy(&y, p + 8, 8);
        x = fd == 16 ? pow(x, y) : hypot(x, y);
    } else
        return reject(s, -9);
    memcpy(p, &x, 8);
    return n;
}

// Fresh zeroed storage for every call. Discard the output on any failure.
int numeric_run(const void *src, size_t len, void *dst, size_t size) {
    if (len > PTRDIFF_MAX || size > PTRDIFF_MAX || (len && !src) || (size && !dst))
        return 0;
#if NUMERIC_STORAGE > 65536
    Stream *s = mmap(NULL, NUMERIC_STORAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (s == MAP_FAILED)
        return 0;
#else
    struct {
        Stream header;
        unsigned char data[NUMERIC_STORAGE];
    } arena = {0};
    Stream *s = &arena.header;
#endif
    s->src = src;
    s->len = len;
    s->dst = dst;
    s->cap = size;
    int ok = numeric_enter(s) == 0 && s->read == len && s->written == size;
#if NUMERIC_STORAGE > 65536
    if (munmap(s, NUMERIC_STORAGE) != 0)
        return 0;
#endif
    return ok;
}
