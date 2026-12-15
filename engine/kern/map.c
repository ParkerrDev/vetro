// Private host for the generated pane task. No shared state between frames.
#include <fenv.h>
#include <setjmp.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>

typedef long long i64;
typedef unsigned long long u64;
typedef unsigned char byte;
typedef double f64;
typedef _Bool boolean;

typedef struct {
    jmp_buf *fault;
    const byte *src;
    byte *dst;
    size_t remaining, available;
} Header;

static inline f64 from_bits64(u64 bits) {
    f64 value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static inline u64 bits64(f64 value) {
    u64 bits;
    memcpy(&bits, &value, sizeof(bits));
    return __builtin_isnan(value) ? 0x7ff8000000000000ULL : bits;
}

// Each read and write of this task requires the full requested length.
static inline i64 transfer(Header *io, byte *data, u64 n, int output) {
    if (n > (output ? io->available : io->remaining))
        longjmp(*io->fault, 1);
    if (output) {
        memcpy(io->dst, data, n);
        io->dst += n;
        io->available -= n;
    } else {
        memcpy(data, io->src, n);
        io->src += n;
        io->remaining -= n;
    }
    return (i64)n;
}

#define require(ok) do { if (__builtin_expect(!(ok), 0)) longjmp(*s->io.fault, 1); } while (0)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#include "map.inc"
#pragma GCC diagnostic pop
#undef require

static int invoke(Arena *arena) {
    jmp_buf fault;
    if (setjmp(fault))
        return 0;
    return slop_run(arena, &fault) == 0;
}

int map_aot_run(const void *src, size_t len, void *dst, size_t size) {
    fenv_t saved;
    if (!src || !dst || len > PTRDIFF_MAX || size > PTRDIFF_MAX || fegetenv(&saved))
        return 0;
    Arena *arena = mmap(NULL, sizeof(Arena), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (arena == MAP_FAILED)
        return 0;
    Header *io = &arena->state.io;
    *io = (Header){.src = src, .dst = dst, .remaining = len, .available = size};
    int ok = fesetenv(FE_DFL_ENV) == 0 && invoke(arena) && !io->remaining && !io->available;
    if (fesetenv(&saved))
        ok = 0;
    if (munmap(arena, sizeof(Arena)))
        return 0;
    return ok;
}
