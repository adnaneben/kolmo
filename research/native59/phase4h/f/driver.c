/* F4JP v1, research-only. No stock codec or on-disk Kolmo identifier.
   Each build links exactly one private codec. Run checks with assertions on. */
#ifdef NDEBUG
#error "F4JP test requires assertions"
#endif
#include <assert.h>
#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

#define KB 1024u
#define MB (1024u * KB)
#define HEADER 20u
#define RAW UINT32_C(0x80000000)
enum { BLOCK = 8192, MAX_N = 16 * BLOCK, THREADS = 10, JOBS = 16 };
enum { STACK = 2*MB, CUSHION = 64*KB, HEAP = 16*MB };
#define STR_(s) #s
#define STR(s) STR_(s)
#define CODE_(a,m) h4##a##_##m
#define CODE(a,m) CODE_(a,m)
size_t CODE(ARM,enc)(const unsigned char *, size_t, unsigned char *, size_t);
int CODE(ARM,dec)(const unsigned char *, size_t, unsigned char *, size_t);

static void background(void) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0));
    assert(qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
}

typedef unsigned char Byte;
typedef struct {
    size_t live, peak, requested, cleared, calls, fail_at, limit;
    int failed;
} Meter;
static _Thread_local Meter *meter;
typedef union { max_align_t align; size_t charge; } Prefix;

void *f4_malloc(size_t n) {
    Meter *m = meter;
    assert(m && m->live <= m->limit);
    if (++m->calls == m->fail_at || n > SIZE_MAX - sizeof(Prefix) ||
        n + sizeof(Prefix) > m->limit - m->live) {
        m->failed = 1;
        return NULL;
    }
    Prefix *p = malloc(sizeof(*p) + n);
    if (!p) { m->failed = 1; return NULL; }
    p->charge = sizeof(*p) + n;
    m->requested += n;
    m->live += p->charge;
    if (m->live > m->peak) m->peak = m->live;
    return p+1;
}
void *f4_calloc(size_t n, size_t w) {
    if (w && n > SIZE_MAX/w) { meter->failed = 1; return NULL; }
    void *p = f4_malloc(n*w);
    if (p) {
        memset(p, 0, n*w);
        meter->cleared += n*w;
    }
    return p;
}
void f4_free(void *p) {
    if (!p) return;
    Prefix *q = (Prefix *)p - 1;
    assert(meter && q->charge <= meter->live);
    meter->live -= q->charge;
    free(q);
}

static uint32_t get32(const Byte *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 |
           (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static void put32(Byte *p, size_t x) {
    assert(x <= UINT32_MAX);
    for (unsigned k=0; k<4; ++k) p[k] = (Byte)(x >> (8*k));
}
static uint32_t crc(uint32_t prior, const Byte *p, size_t n) {
    uint32_t x = ~prior;
    while (n--) {
        x ^= *p++;
        for (int k=0; k<8; ++k) x = (x>>1) ^ ((x & 1) ? UINT32_C(0xedb88320) : 0);
    }
    return ~x;
}
static uint32_t checksum(const Byte *p, size_t n) {
    assert(n >= HEADER);
    return crc(crc(0,p,16), p+HEADER, n-HEADER);
}

/* Immutable source and destination ranges. Only the owning worker writes
   its Meter, result size, raw flag, owner and private output slice. */
typedef struct {
    const Byte *input;
    Byte *out;
    size_t n, z;
    unsigned owner;
    int raw;
    Meter m;
} Job;
typedef struct {
    Job block[JOBS];
    unsigned count;
    int read, cancel;
    atomic_uint next;
    atomic_int error;
} Plan;
typedef struct { Plan *plan; unsigned id; pthread_t thread; } Arg;
enum { OK, BAD, CAP, SPACE, OOM, CANCEL, START };
static void *worker(void *arg) {
    Arg *a = arg;
    Plan *p = a->plan;
    background();
    for (unsigned i=a->id; i<p->count; i=atomic_fetch_add(&p->next, 1)) {
        if (atomic_load(&p->error)) break;
        Job *b = &p->block[i];
        b->owner = a->id;
        int err = OK;
        meter = &b->m;
        if (!p->read) {
            b->z = CODE(ARM,enc)(b->input, b->n, b->out, 2*b->n + 4096);
            assert(b->z <= 2*b->n + 4096);
            if (!b->z || b->z >= b->n) {
                b->raw = 1;
                b->z = b->n;
                memcpy(b->out, b->input, b->n);
            }
        } else if (b->raw) {
            memcpy(b->out, b->input, b->n);
        } else if (CODE(ARM,dec)(b->input, b->z, b->out, b->n)) {
            err = BAD;
        }
        assert(!meter->live);
        if (meter->failed) err = OOM;  /* never translate OOM to fallback */
        meter = NULL;
        if (!i && p->cancel) err = CANCEL;
        if (err) { atomic_store(&p->error, err); break; }
    }
    return NULL;
}

typedef struct {
    unsigned threads;
    size_t cap, pool, heap;
    int cancel, fail;
} Options;
typedef struct {
    size_t fixed, need, len, peak;
    unsigned workers;
    Job log[JOBS]; /* harness-only copy */
} Result;
static int run(const Byte *src, size_t inlen, Byte *out, int read,
               int split, Options opt, Result *r) {
    *r = (Result){0};
    if (read && inlen < HEADER) return BAD;
    const size_t n = read ? get32(src+8) : inlen;
    if (n > MAX_N) return BAD;
    unsigned unit = split ? BLOCK : MAX_N;
    unsigned count = (unsigned)((n+unit-1)/unit);
    size_t base = HEADER + 4*count;
    unsigned workers = count < opt.threads ? count : opt.threads;
    if (read && (inlen < base || inlen > base+n || memcmp(src,"F4JP",4) ||
                 src[4] != STR(ARM)[0] || src[5] != 1 || src[6] != split || src[7] ||
                 get32(src+16) != checksum(src, inlen))) return BAD;
    if (opt.cap < (read ? n : base)) return CAP;
    /* Fixed-size metadata, caller input and output, output staging, trace
       and coordinator allowance. Workers charged in full before scheduling. */
    assert(opt.threads && opt.threads <= THREADS && opt.heap <= HEAP);
    size_t staging = read ? n : 2*n + 4096*count;
    assert(opt.cap <= HEADER + 4*JOBS + MAX_N);
    r->fixed = inlen + opt.cap + staging + sizeof(Plan) + THREADS*sizeof(Arg)
               + CUSHION + !staging;
    r->need = r->fixed + workers*(STACK + CUSHION + opt.heap);
    if (opt.pool < r->need) return SPACE;
    Plan p = {.count=count, .read=read, .cancel=opt.cancel};
    atomic_init(&p.next, workers);
    atomic_init(&p.error, 0);
    size_t cursor = base;
    for (unsigned i=0; i<count; i++) {
        Job *b = &p.block[i];
        size_t offset = (size_t)i*unit;
        b->n = n-offset < unit ? n-offset : unit;
        b->m.limit = opt.heap;
        if (read) {
            uint32_t t = get32(src+HEADER+4*i);
            b->z = t & ~RAW;
            b->raw = !!(t & RAW);
            if (b->z > inlen-cursor || !b->z ||
                (b->raw ? b->z != b->n : b->z >= b->n)) return BAD;
            b->input = src+cursor;
            cursor += b->z;
        } else b->input = src+offset;
    }
    if (read && cursor != inlen) return BAD;
    if (opt.fail) { assert(count); p.block[0].m.fail_at = 1; }
    Byte *tmp = malloc(staging ? staging : 1);
    if (!tmp) return OOM;
    for (unsigned i=0; i<count; i++)
        p.block[i].out = tmp + i*(read ? unit : 2*unit + 4096);
    Arg crew[THREADS];
    pthread_attr_t attr;
    assert(!pthread_attr_init(&attr));
    assert(!pthread_attr_setstacksize(&attr, STACK));
    unsigned made = 0;
    for (; made<workers; ++made) {
        crew[made].plan = &p;
        crew[made].id = made;
        if (pthread_create(&crew[made].thread, &attr, worker, &crew[made])) {
            atomic_store(&p.error, START);
            break;
        }
    }
    assert(!pthread_attr_destroy(&attr));
    for (unsigned i=0; i<made; i++) assert(!pthread_join(crew[i].thread, NULL));
    int err = made == workers ? atomic_load(&p.error) : START;
    r->workers = made;
    for (unsigned i=0; i<count; ++i) {
        Job *b = &p.block[i];
        if (!read) cursor += b->z;
        if (b->m.peak > r->peak) r->peak = b->m.peak;
        r->log[i] = *b;
        r->log[i].input = r->log[i].out = NULL;
    }
    if (!err && read && crc(0, tmp, n) != get32(src+12)) err = BAD;
    if (!err && !read && cursor > opt.cap) err = CAP;
    if (!err && read) {
        memcpy(out, tmp, n);
        r->len = n;
    }
    if (!err && !read) {
        memcpy(out, "F4JP", 4);
        out[4] = STR(ARM)[0]; out[5] = 1; out[6] = (Byte)split; out[7] = 0;
        put32(out+8,n);
        put32(out+12,crc(0,src,n));
        size_t k = base;
        for (unsigned i=0; i<count; ++i) {
            Job *b = &p.block[i];
            put32(out+HEADER+4*i, (b->raw ? RAW : 0) | b->z);
            memcpy(out+k, b->out, b->z);
            k += b->z;
        }
        assert(k == cursor);
        put32(out+16,checksum(out,k));
        r->len = k;
    }
    free(tmp);
    return err;
}

#define BOUND (HEADER+4*JOBS+MAX_N)
static Byte original[MAX_N], packed[BOUND], again[BOUND], invalid[BOUND+1];
static Byte restored[MAX_N], failed[BOUND+1];
static const unsigned teams[] = {1,4,10};
static void reject(const Byte *src, size_t z, int read, int split, Options o, int why) {
    memset(failed, 0xa5, sizeof(failed));
    Result r;
    int status = run(src, z, failed, read, split, o, &r);
    assert(status == why && !r.len);
    for (size_t i=0; i<sizeof(failed); i++) assert(failed[i] == 0xa5);
}

static void corrupt(size_t z, int split, Options o) {
    reject(packed, z-1, 1, split, o, BAD);
    memcpy(invalid, packed, z);
    invalid[z] = 0;
    put32(invalid+16, checksum(invalid, z+1));
    reject(invalid, z+1, 1, split, o, BAD);
    for (int i=0; i<9; ++i) {
        memcpy(invalid, packed, z);
        switch (i) {
            case 0: invalid[0] ^= 1; break;
            case 1: invalid[4] ^= 1; break;
            case 2: invalid[5]++; break;
            case 3: invalid[6] ^= 1; break;
            case 4: invalid[7]++; break;
            case 5: put32(invalid+8, UINT32_MAX); break;
            case 6: invalid[12] ^= 1; break; /* late original CRC mismatch */
            case 7: invalid[z-1] ^= 1; break; /* stale outer CRC */
            case 8: if (z == HEADER) return;
                    put32(invalid+HEADER, RAW|0); break;
        }
        if (i != 7) put32(invalid+16,checksum(invalid,z));
        reject(invalid, z, 1, split, o, BAD);
    }
    if (z != HEADER) {
        put32(invalid+HEADER,UINT32_MAX);
        put32(invalid+16,checksum(invalid,z));
        reject(invalid, z, 1, split, o, BAD);
    }
}

static void emit(const char *file, int split, int read, unsigned t, const Result *r) {
    /* Owner IDs may vary on stealable work. All other counters are invariants. */
    printf("%s %d %d %u %u %zu %zu %zu %zu", file,split,read,t,r->workers,
           r->fixed,r->need,r->len,r->peak);
    for (int i=0; i<JOBS; i++) {
        const Job *j = &r->log[i];
        if (!j->n) break;
        printf(" %u,%zu,%zu,%d,%zu,%zu,%zu,%zu", j->owner,j->n,j->z,j->raw,
               j->m.calls,j->m.requested,j->m.cleared,j->m.peak);
    }
    puts("");
}
static void writefile(const char *file, int split, int read, const Byte *data, size_t n) {
    char name[128];
    int used = snprintf(name,sizeof(name),"%s.%d.%d", file,split,read);
    assert(used > 0 && (size_t)used < sizeof(name));
    FILE *f = fopen(name,"wb");
    assert(f && fwrite(data,1,n,f) == n && !fclose(f));
}

static void exercise(const char *file, size_t n, int split) {
    Result e, d, r;
    Options wide = {.threads=1, .cap=BOUND, .pool=SIZE_MAX, .heap=HEAP};
    assert(!run(original, n, packed, 0, split, wide, &e));
    size_t z = e.len;
    wide.cap = n;
    assert(!run(packed, z, restored, 1, split, wide, &d));
    assert(d.len == n && !memcmp(original, restored, n));
    writefile(file, split, 0, packed, z);
    writefile(file, split, 1, restored, n);
    corrupt(z, split, wide);
    for (int read=0; read<=1; ++read) {
        const Byte *src = read ? packed : original;
        const Byte *ref = read ? original : packed;
        size_t inlen = read ? z : n, len = read ? n : z;
        const Result *probe = read ? &d : &e;
        size_t fixed = probe->fixed - (read ? 0 : BOUND - z);
        unsigned count = (unsigned)((n+BLOCK-1)/BLOCK);
        for (unsigned k=0; k<(split && count >= THREADS ? 3u : 1u); ++k) {
            unsigned t = teams[k];
            Options o = {.threads=t, .cap=len, .heap=probe->peak,
                         .pool=fixed + (n ? t : 0)*(STACK+CUSHION+probe->peak)};
            Options small = o;
            small.pool--;
            reject(src, inlen, read, split, small, SPACE);
            if (len) {
                small = o;
                small.cap--;
                reject(src, inlen, read, split, small, CAP);
            }
            /* Exercise in-worker failure paths on the four-worker wave. */
            if (t == 4) {
                small = o;
                small.cancel = 1;
                reject(src, inlen, read, split, small, CANCEL);
                if (probe->log[0].m.calls) {
                    small = o;
                    small.fail = 1;
                    reject(src, inlen, read, split, small, OOM);
                }
                if (o.heap) {
                    small = o;
                    small.heap--;
                    reject(src, inlen, read, split, small, OOM);
                }
            }
            memset(again, 0xcf, sizeof(again));
            assert(run(src,inlen,again,read,split,o,&r) == OK);
            assert(r.len == len && r.need == o.pool && r.fixed == fixed);
            assert(r.peak == probe->peak && !memcmp(again,ref,len));
            for (size_t i=len; i<sizeof(again); ++i) assert(again[i] == 0xcf);
            emit(file,split,read,t,&r);
        }
    }
}

int main(int argc, char **argv) {
    assert(argc >= 2);
    background();
    printf("layout %zu %zu %zu %u %u\n", sizeof(Plan),sizeof(Arg),sizeof(Prefix),
           STACK,CUSHION);
    for (int i=1; i<argc; ++i) {
        FILE *f = fopen(argv[i],"rb");
        assert(f);
        size_t n = fread(original,1,sizeof(original),f);
        assert(fgetc(f) == EOF && !ferror(f) && !fclose(f));
        if (n > BLOCK) exercise(argv[i],n,0);
        exercise(argv[i],n,1);
    }
    assert(!fflush(stdout));
    return 0;
}
