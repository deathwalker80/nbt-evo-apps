/*
 * dme-most 2.0.1 - reads a few standard OBD values from the engine computer (DME/DDE, diagnostic address 0x12) through
 * the head unit's own diagnostic tunnel on MOST, for the engine page of MINI Sport and for the live tile.
 * For QNX 6.5 ARM (NBT EVO).
 *
 * READ ONLY. The only requests this program can send to the engine computer are OBD service 01 (01 <PID>) and
 * 22 F1 50 (its type). The lists are JOBS_PING and RUN below; nothing else can leave this program. No session
 * change, no writes, never setCommunicationCtrl (0xC) or any other request that changes the MOST setup.
 *
 * Two parts, both seen working in a MINI F60 on 19/11/2026 (dme-most 1: 480 answers out of 480):
 *   - the DSI client is the one of nbt-aa-tile (aa_tile.c): same library (libsys_dsi_colibry), same server
 *     (DSYSMOSTServer / MOSTSubSystem), same calls, messages only sent from the DSI callback thread.
 *     Derived from nbt-aad (dsi_client.cpp):
 *       Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
 *       PolyForm Noncommercial 1.0.0. Noncommercial use only.
 *   - the tunnel (key 0x06F0 = FBlock 0x06 instance 0xF0, function 0x050, routine 0x0F0B, requests 0x01 / 0x05
 *     to register / unregister the target) is the one documented by ID6 Apps / BoostDeck (docs/MOST.md, MIT).
 *
 * Usage:  dme-most ping            opens the tunnel, asks 22 F1 50 and 01 0C once, closes. At most 20 s.
 *         dme-most run <seconds>   reads for <seconds> (10..3600), one request at a time:
 *                                    boost (01 70) as often as the tunnel allows, at most every 80 ms
 *                                    (2.0.1: was every 200 ms); two requests out of three when others are due;
 *                                    filter (01 7A) and regeneration (01 8B) once a second each;
 *                                    rail, exhaust, air, volts (01 6D 78 10 42) in turn, one a second;
 *                                    revs (01 0C) every 2 s, ambient pressure (01 33) every 10 s.
 *         dme-most demo <seconds>  FAKE VALUES for the bench: loads no MOST library, opens nothing, sends nothing
 *                                  to any control unit; only writes the file below with a fixed script, at the
 *                                  same pace as "run".
 * File /dev/shmem/MiniSport.dme, one line, 13 numbers, -9999 = not read (or older than 6 s):
 *    (ambient pressure: older than 30 s)
 *    1 count (grows at every write)   2 boost bar x100 absolute   3 rail bar   4 exhaust C   5 air g/s x10
 *    6 filter hPa   7 volts x10   8 regeneration 0/1   9 timing (not read)   10 lambda x100 (not read)
 *   11 ambient pressure kPa   12 reader state: 0 reading, 1 stopped: diagnosis suspected, 2 stopped: engine off,
 *      3 stopped: tunnel refused or not there, 4 ended (time is up or stopped by hand)
 *   13 boost readings so far (grows at every boost answer)
 * The first ten are the ones of dme-most 1, in the same order. Written to a temporary file and renamed.
 *
 * Diagnosis has priority. The head unit gives no signal we know that says "a tester is connected", so the reader
 * stops at the first doubtful sign: the tunnel refuses, the engine computer answers with a refusal (busy, wrong
 * session, anything but "PID not supported"), or two requests in a row get no answer. It then closes the tunnel
 * at once, writes state 1 (or 3) and leaves /dev/shmem/dme-most.stop: while that file is there "ping" and "run"
 * do not start. The file goes away when the head unit restarts (or by hand: rm /dev/shmem/dme-most.stop).
 *
 * Nothing starts this program by itself; it always ends by itself.
 */
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
typedef unsigned long long u64;
#ifdef HOST
typedef unsigned long usize;     /* PC test build */
#else
typedef unsigned usize;
#endif

int printf(const char*, ...); int fflush(void*); void* dlopen(const char*, int); void* dlsym(void*, const char*);
char* dlerror(void); void* calloc(usize, usize); void* memset(void*, int, usize);
void* memcpy(void*, const void*, usize); usize strlen(const char*); int strcmp(const char*, const char*);
int usleep(unsigned); void exit(int); unsigned long strtoul(const char*, char**, int);
int open(const char*, int, ...); int close(int); long write(int, const void*, usize); void _exit(int);
long read(int, void*, usize); int rename(const char*, const char*); int unlink(const char*); long time(long*);
typedef void (*sighandler_t)(int); sighandler_t signal(int, sighandler_t);
#ifdef HOST
void* host_dlsym(void*, const char*);
#define dlsym host_dlsym
typedef unsigned long pthread_t; typedef union { char b[64]; long a; } pthread_attr_t;
#define O_FLAGS (1 | 0100 | 01000)
#define FILE_DME "/tmp/MiniSport.dme"
#define FILE_TMP "/tmp/MiniSport.dme.tmp"
#define FILE_STOP "/tmp/dme-most.stop"
#else
typedef struct { int dummy[16]; } pthread_attr_t; typedef int pthread_t;
#define O_FLAGS (1 | 0x100 | 0x200)        /* QNX: O_WRONLY | O_CREAT | O_TRUNC */
#define FILE_DME "/dev/shmem/MiniSport.dme"
#define FILE_TMP "/dev/shmem/MiniSport.dme.tmp"
#define FILE_STOP "/dev/shmem/dme-most.stop"
#endif
int pthread_create(pthread_t*, const pthread_attr_t*, void* (*)(void*), void*);

#define DME_MOST_VERSION "2.0.1"
#define RTLD_NOW 0x0002
#define RTLD_GLOBAL 0x0100
#define SIGINT 2
#define SIGTERM 15

#define TUN_KEY    0x06F0
#define TUN_FB     0x06
#define TUN_INST   0xF0
#define TUN_FKT    0x050
#define TUN_SRC    0x63          /* diagnostic address of the head unit */
#define ECU_DME    0x12
#define NOT_READ   (-9999)

#define REQ_REGISTER_TARGET    0x1
#define REQ_PROCESS_MESSAGE    0x2
#define REQ_UNREGISTER_TARGET  0x5
#define REQ_REGISTER_CLIENT    0xF

typedef void (*FnConnCtor)(void*);
typedef int  (*FnConnAdd)(void*, void*);
typedef void (*FnConnStart)(void*);
typedef void (*FnCliCtor)(void*, const char*, const char*, int, int);
typedef void (*FnSetNotif)(void*, unsigned);
typedef void (*FnStreamCtor)(void*, void*, void*, int, unsigned, unsigned, unsigned, const void*, const void*, int);
typedef void (*FnStreamWrite)(void*, const void*, unsigned);
typedef int  (*FnStreamSend)(void*, int);
typedef void (*FnStreamDtor)(void*);

static FnConnCtor connCtor; static FnConnAdd connAdd; static FnConnStart connStart; static FnCliCtor cliCtor;
static FnSetNotif setNotif; static FnStreamCtor streamCtor; static FnStreamWrite streamWrite;
static FnStreamSend streamSend; static FnStreamDtor streamDtor; static void* vtable;

/* the whole list of what can be sent to the engine computer */
typedef struct { u8 n; u8 b[3]; } Job;
static const Job JOBS_PING[] = { {3, {0x22, 0xF1, 0x50}}, {2, {0x01, 0x0C}} };
#define N_PING 2

/* "run": each reading with its period and its first time, in ms. One request in flight at a time; among the ones
 * that are due the most overdue for its period goes first. */
typedef struct { Job j; int period, first; } Reading;
static const Reading RUN[] = {
    { {2, {0x01, 0x0C}},  2000,    0 },     /* revs: also tells when the engine stops */
    { {2, {0x01, 0x70}},    80,   40 },     /* boost: at most every 80 ms (12.5 a second) and as often as the tunnel
                                               allows (2.0.1; was 200 ms, 5 a second: on 08/12 in the F60 4-5 a second,
                                               8.5 requests a second, all answered) */
    { {2, {0x01, 0x8B}},  1000,  100 },     /* regeneration */
    { {2, {0x01, 0x7A}},  1000,  600 },     /* particulate filter */
    { {2, {0x01, 0x6D}},  4000,  300 },     /* rail, exhaust, air, volts: one a second in turn */
    { {2, {0x01, 0x78}},  4000, 1300 },
    { {2, {0x01, 0x10}},  4000, 2300 },
    { {2, {0x01, 0x42}},  4000, 3300 },
    { {2, {0x01, 0x33}}, 10000,  800 },     /* ambient pressure */
};
#define N_RUN 9
#define R_REVS 0
#define R_BOOST 1

#define TICK_MS   20                      /* main counts these; all the timing below is in ms */
#define NOW       (g_ticks * TICK_MS)
#define ANSWER_MS 2000                    /* an answer is waited this long (5000 after "pending") */
#define OLD_MS    6000                    /* a value older than this is written as not read */
#define OLD_AMBIENT_MS 30000              /* ambient pressure is read every 10 s and moves slowly */
#define N_VAL     13
enum { V_COUNT = 0, V_BOOST, V_RAIL, V_EXHAUST, V_AIR, V_FILTER, V_VOLTS, V_REGEN, V_TIMING, V_LAMBDA, V_AMBIENT, V_STATE, V_BOOSTS };
enum { ST_READING = 0, ST_DIAGNOSIS, ST_ENGINE_OFF, ST_TUNNEL, ST_ENDED };

static void* g_conn; static char* g_cli;
static volatile int g_attached, g_stop, g_done, g_callbacks, g_ticks;      /* g_ticks: TICK_MS, counted by main */
static u32 g_client = 0xffffffffu; static u16 g_dev, g_tgt;
static int g_regDone, g_targetAsked, g_targetUp, g_refused;
static int g_run;                         /* 0 ping, 1 run */
static int g_job, g_waiting, g_sentMs, g_limit, g_answers, g_asked;
static int g_v[N_VAL], g_at[N_VAL];       /* values of the file and when each was read (ms; -1 = never) */
static int g_due[N_RUN], g_off[N_RUN], g_seen[N_RUN];
static int g_miss, g_state = ST_ENDED, g_latch, g_lastLine = -1, g_boostsAtLine, g_renameBad, g_writes;
static const char* g_why = "";

static void* need(void* lib, const char* name) {
    void* p = dlsym(lib, name);
    printf("[dsi] dlsym %-60.60s %s\n", name, p ? "ok" : "MISSING");
    return p;
}

/* DSI stream encoding: scalars aligned to their size from the start of the payload */
typedef struct { u8 b[256]; unsigned n; } Buf;
static void pad(Buf* v, unsigned a) { while (v->n % a) v->b[v->n++] = 0; }
static void p32(Buf* v, u32 x) { pad(v, 4); v->b[v->n++] = x; v->b[v->n++] = x >> 8; v->b[v->n++] = x >> 16; v->b[v->n++] = x >> 24; }
static void p16(Buf* v, u16 x) { pad(v, 2); v->b[v->n++] = x; v->b[v->n++] = x >> 8; }
static void p8(Buf* v, u8 x) { v->b[v->n++] = x; }
static void pstr(Buf* v, const char* s) { u32 n = strlen(s) + 1; p32(v, n); memcpy(v->b + v->n, s, n); v->n += n; pad(v, 4); }
static u32 r32(const u8* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24); }
static u16 r16(const u8* p) { return p[0] | (p[1] << 8); }
static int be16(const u8* p) { return (p[0] << 8) | p[1]; }

static void hex(const char* tag, const u8* p, u32 n) {
    u32 i; printf("%s", tag);
    for (i = 0; i < n && i < 64; ++i) printf(" %02X", p[i]);
    printf("\n"); fflush(0);
}

static int sendRequest(u32 id, const Buf* v) {
    u64 st[(0xBC + 64) / 8 + 1];
    char* s = (char*)st;
    int fd, rc;
    if (!g_attached) return -1;
    memset(st, 0, sizeof(st));
    memcpy(&fd, g_cli + 0x140, sizeof fd);
    streamCtor(s, g_cli + 0x130, g_cli + 0x138, fd, 0x100u, 7u, id, g_cli + 0x110, g_cli + 0x118, 0);
    if (v && v->n) streamWrite(s, v->b, v->n);
    rc = streamSend(s, -1);
    streamDtor(s);
    if (rc != 0 || !g_run || NOW < 5000) { printf("[tx] request 0x%x -> rc=%d\n", id, rc); fflush(0); }
    return rc;
}

/* register / unregister the tunnel target: u32 client, u32 count, u16 key */
static void sendTarget(u32 req) {
    Buf v; v.n = 0;
    p32(&v, g_client); p32(&v, 1); p16(&v, TUN_KEY); pad(&v, 4);
    sendRequest(req, &v);
}

/* one request to the engine computer inside the tunnel: 63 F0 31 01 0F 0B <ecu> <len:2> <request> */
static void sendJob(const Job* j) {
    Buf v; u32 i; u8 f[16]; u32 n = 0;
    f[n++] = TUN_SRC; f[n++] = TUN_INST; f[n++] = 0x31; f[n++] = 0x01; f[n++] = 0x0F; f[n++] = 0x0B;
    f[n++] = ECU_DME; f[n++] = 0; f[n++] = j->n;
    for (i = 0; i < j->n; ++i) f[n++] = j->b[i];
    v.n = 0;
    p32(&v, g_client);
    p32(&v, 0); p32(&v, 1); p32(&v, 0);                 /* control channel, message, flags 0 */
    p16(&v, g_tgt); p16(&v, g_dev); p8(&v, TUN_FB); p8(&v, TUN_INST); p16(&v, TUN_FKT); p8(&v, 0);
    p32(&v, g_client);                                   /* tag */
    p32(&v, n);
    for (i = 0; i < n; ++i) p8(&v, f[i]);
    g_asked++;
    if (!g_run || NOW < 5000) hex("[ask]", j->b, j->n);
    sendRequest(REQ_PROCESS_MESSAGE, &v);
}

/* division by a value that is not a constant, without the compiler's helper (__aeabi_idiv is not in libc.so.3) */
static unsigned udiv(unsigned a, unsigned b) {
    unsigned q = 0, bit = 1;
    if (!b) return 0;
    while (b < a && !(b & 0x80000000u)) { b <<= 1; bit <<= 1; }
    while (bit) { if (a >= b) { a -= b; q |= bit; } b >>= 1; bit >>= 1; }
    return q;
}
static int sdiv(int a, int b) {
    unsigned q = udiv(a < 0 ? (unsigned)(-a) : (unsigned)a, b < 0 ? (unsigned)(-b) : (unsigned)b);
    return ((a < 0) != (b < 0)) ? -(int)q : (int)q;
}
static int smod(int a, int b) { return a - sdiv(a, b) * b; }

static void putNum(char* b, int* n, int x) {
    char t[12]; int k = 0; unsigned u = x < 0 ? (unsigned)(-x) : (unsigned)x;
    if (x < 0) b[(*n)++] = '-';
    do { t[k++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (k) b[(*n)++] = t[--k];
}

static int fileWrite(const char* path, const char* b, int n) {
    int fd = open(path, O_FLAGS, 0644), ok;
    if (fd < 0) return 0;
    ok = write(fd, b, (unsigned)n) == n;
    close(fd);
    return ok;
}

/* One line of 13 numbers, written to a temporary file and renamed: a reader never finds half a line. Where
 * rename is refused the line is written in place with one write (as dme-most 1 did), and the log says so once. */
static void writeValues(void) {
    char b[200]; int n = 0, i;
    g_v[V_COUNT]++; g_v[V_STATE] = g_state;
    for (i = 0; i < N_VAL; ++i) {
        int x = g_v[i];
        if (i >= V_BOOST && i <= V_AMBIENT && (g_at[i] < 0 || NOW - g_at[i] > (i == V_AMBIENT ? OLD_AMBIENT_MS : OLD_MS))) x = NOT_READ;
        putNum(b, &n, x); b[n++] = i < N_VAL - 1 ? ' ' : '\n';
    }
    g_writes++;
    if (!g_renameBad) {
        if (fileWrite(FILE_TMP, b, n) && rename(FILE_TMP, FILE_DME) == 0) return;
        g_renameBad = 1; unlink(FILE_TMP);
        printf("[file] temporary file + rename refused here: writing %s in place from now on\n", FILE_DME); fflush(0);
    }
    if (!fileWrite(FILE_DME, b, n)) { printf("[file] can not write %s\n", FILE_DME); fflush(0); }
}

static void setValue(int i, int x) { g_v[i] = x; g_at[i] = NOW; }

/* the data bytes d[0..n) after 41 <pid>; 1 = understood */
static int decode(u8 pid, const u8* d, u32 n) {
    if (pid == 0x70 && n >= 5 && (d[0] & 2)) { setValue(V_BOOST, (be16(d + 3) + 16) / 32); return 1; }    /* 0.03125 kPa -> bar x100 */
    if (pid == 0x6D && n >= 5 && (d[0] & 2)) { setValue(V_RAIL, (be16(d + 3) + 5) / 10); return 1; }     /* 10 kPa -> bar */
    if (pid == 0x78 && n >= 5 && (d[0] & 3)) {                                                            /* 0.1 C - 40: the hotter of 1 and 2 */
        int a = (d[0] & 1) ? be16(d + 1) : 0, b = (d[0] & 2) ? be16(d + 3) : 0;
        setValue(V_EXHAUST, ((a > b ? a : b) + 5) / 10 - 40); return 1;
    }
    if (pid == 0x10 && n >= 2) { setValue(V_AIR, (be16(d) + 5) / 10); return 1; }                         /* 0.01 g/s -> g/s x10 */
    if (pid == 0x7A && n >= 3 && (d[0] & 1)) {                                                            /* 0.01 kPa signed -> hPa */
        int p = be16(d + 1); if (p > 32767) p -= 65536;
        setValue(V_FILTER, (p + (p >= 0 ? 5 : -5)) / 10); return 1;
    }
    if (pid == 0x42 && n >= 2) { setValue(V_VOLTS, (be16(d) + 50) / 100); return 1; }                     /* mV -> V x10 */
    if (pid == 0x8B && n >= 2 && (d[0] & 1)) { setValue(V_REGEN, d[1] & 1); return 1; }                   /* regeneration running */
    if (pid == 0x33 && n >= 1) { setValue(V_AMBIENT, d[0]); return 1; }                                   /* kPa */
    return 0;
}

static void finish(const char* why, int state) { if (!g_stop) { g_why = why; g_state = state; g_stop = 1; } }

/* a doubtful sign: stop now and do not start again until the head unit restarts */
static void doubt(const char* why, int state) { if (!g_stop) g_latch = 1; finish(why, state); }

/* the answer (or no answer: p = 0) to the request in flight */
static void answered(const u8* p, u32 n) {
    const Job* j = g_run ? &RUN[g_job].j : &JOBS_PING[g_job];
    g_waiting = 0;
    if (p) g_answers++;
    if (!g_run || NOW < 5000 || !p || p[0] == 0x7F) { if (p) hex("[answer]", p, n); else hex("[no answer to]", j->b, j->n); }
    if (!g_run) { if (++g_job >= N_PING) finish("done", ST_ENDED); return; }
    if (g_stop) return;                                              /* already stopping: this answer changes nothing */
    g_due[g_job] = g_sentMs + RUN[g_job].period;                     /* the period runs from when it was asked */
    if (!p) { if (++g_miss >= 2) doubt("two requests in a row without an answer", ST_DIAGNOSIS); return; }
    g_miss = 0;
    if (p[0] == 0x7F) {                                              /* the engine computer refuses this request */
        u8 nrc = n >= 3 ? p[2] : 0;
        if ((nrc == 0x12 || nrc == 0x31) && !g_seen[g_job] && g_job != R_REVS && g_job != R_BOOST) {
            g_off[g_job] = 1;
            printf("[pid %02X] not supported by this engine computer (NRC %02X): not asked again\n", j->b[1], nrc); fflush(0);
        } else {
            printf("[pid %02X] REFUSED with NRC %02X\n", j->b[1], nrc); fflush(0);
            doubt("the engine computer refuses a reading (busy or another session: diagnosis?)", ST_DIAGNOSIS);
        }
        return;
    }
    if (n < 2 || p[0] != 0x41 || p[1] != j->b[1]) return;
    g_seen[g_job] = 1;
    if (g_job == R_REVS) { if (n >= 4 && be16(p + 2) / 4 == 0) finish("engine off", ST_ENGINE_OFF); return; }
    if (decode(j->b[1], p + 2, n - 2) && g_job == R_BOOST) { g_v[V_BOOSTS]++; g_state = ST_READING; writeValues(); }
}

/* "run": the reading to ask now, -1 = nothing is due. On a slow tunnel boost keeps two requests out of three. */
static int nextReading(void) {
    static int others;                                               /* requests since the last one that was not boost */
    int i, best = -1, late, bestLate = -1;
    if (!g_off[R_BOOST] && NOW >= g_due[R_BOOST] && others < 2) { others++; return R_BOOST; }
    others = 0;
    for (i = 0; i < N_RUN; ++i) {
        if (i == R_BOOST || g_off[i] || NOW < g_due[i]) continue;      /* 2.0.1: the third request goes to the others */
        late = sdiv((NOW - g_due[i]) * 100, RUN[i].period);
        if (late > bestLate) { bestLate = late; best = i; }
    }
    if (best < 0 && !g_off[R_BOOST] && NOW >= g_due[R_BOOST]) best = R_BOOST;   /* nothing else due: boost again */
    return best;
}

/* periodic work, always from the callback thread */
static void poll(void) {
    if (g_done || !g_regDone) return;
    if (g_stop) {
        if (g_targetAsked) sendTarget(REQ_UNREGISTER_TARGET);
        g_done = 1;
        printf("[tunnel] target unregistered\n"); fflush(0);
        return;
    }
    if (!g_targetAsked) { sendTarget(REQ_REGISTER_TARGET); g_targetAsked = 1; g_sentMs = NOW; return; }
    if (!g_targetUp) { if (NOW - g_sentMs > 5000) finish("NO TARGET: the tunnel was not announced in 5 s", ST_TUNNEL); return; }
    if (g_run && NOW / 1000 != g_lastLine) {                         /* one line a second */
        g_lastLine = NOW / 1000;
        printf("[t %4d] boost %d (%d/s) rail %d exhaust %d air %d filter %d volts %d regeneration %d ambient %d asked %d answered %d\n",
               g_lastLine, g_v[V_BOOST], g_v[V_BOOSTS] - g_boostsAtLine, g_v[V_RAIL], g_v[V_EXHAUST], g_v[V_AIR], g_v[V_FILTER],
               g_v[V_VOLTS], g_v[V_REGEN], g_v[V_AMBIENT], g_asked, g_answers);
        fflush(0);
        g_boostsAtLine = g_v[V_BOOSTS];
    }
    if (g_waiting) { if (NOW - g_sentMs > g_limit) answered(0, 0); return; }
    if (g_run) { int k = nextReading(); if (k < 0) return; g_job = k; }
    g_waiting = 1; g_sentMs = NOW; g_limit = ANSWER_MS;
    sendJob(g_run ? &RUN[g_job].j : &JOBS_PING[g_job]);
}

static void onAttached(void* self) {
    static const u32 attrs[] = { 0xC0000002u, 0xC0000003u, 0xC0000001u, 0x80000001u, 0x80000002u,
                                 0x80000003u, 0x80000004u, 0x80000005u, 0x80000006u, 0x80000007u };
    Buf v; unsigned i;
    g_attached = 1;
    printf("[dsi] attached: registering MOST client 'MINISPORT'\n"); fflush(0);
    v.n = 0; pstr(&v, "MINISPORT");
    sendRequest(REQ_REGISTER_CLIENT, &v);
    for (i = 0; i < sizeof(attrs) / sizeof(attrs[0]); ++i) setNotif(g_cli, attrs[i]);
}

static void onDetached(void* self) { g_attached = 0; printf("[dsi] detached\n"); fflush(0); }

/* a report of the tunnel: <src> <tgt>, then 71 01 0F 0B <ecu> <len:2> <answer> or 7F 31 <nrc> (tunnel refused) */
static void onMessage(const u8* pl, u32 len) {
    u32 kind, flags, n, m; const u8* d; const Job* j; u8 fb, inst; u16 fkt;
    if (!pl || len < 32) return;
    kind = r32(pl + 4); flags = r32(pl + 8);
    if (kind != 1 && kind != 2) return;                              /* other records have another layout */
    fb = pl[16]; inst = pl[17]; fkt = r16(pl + 18);
    n = r32(pl + 28); d = pl + 32;
    if (n > len - 32) return;                                        /* never read past the buffer */
    if (fb != TUN_FB || inst != TUN_INST) return;
    if (kind == 2 && ((flags >= 4 && flags <= 9) || (flags >= 0x13 && flags <= 0x15))) {
        printf("[rx] transmission status 0x%x\n", flags); fflush(0); return;
    }
    if (fkt != TUN_FKT || !g_waiting || n < 4) return;
    if (d[2] == 0x7F && d[3] == 0x31) {
        if (n >= 5 && d[4] == 0x78) { g_limit = 5000; return; }      /* pending: up to 5 s in all */
        hex("[rx] TUNNEL REFUSED:", d, n > 8 ? 8 : n);
        g_refused = 1; g_waiting = 0; doubt("tunnel refused", ST_TUNNEL);
        return;
    }
    if (n < 9 || d[2] != 0x71 || d[3] != 0x01 || d[4] != 0x0F || d[5] != 0x0B) return;
    m = ((u32)d[7] << 8) | d[8];
    if (m > n - 9 || m < 1 || m > 255) return;
    d += 9; j = g_run ? &RUN[g_job].j : &JOBS_PING[g_job];
    if (d[0] == 0x7F) {
        if (m < 3 || d[1] != j->b[0]) return;                        /* an answer to something else */
        if (d[2] == 0x78) { g_limit = 5000; return; }                /* pending */
    } else {
        if (d[0] != (u8)(j->b[0] + 0x40) || m < 2 || d[1] != j->b[1]) return;
        if (j->n == 3 && (m < 3 || d[2] != j->b[2])) return;
    }
    answered(d, m);
}

static void onData(void* self, void* is) {
    const char* s = (const char*)is;
    u32 id, len, i, n; const u8* pl;
    g_callbacks++;
    if (!g_attached) return;
    if (s) {
        memcpy(&id, s + 0x48, 4); memcpy(&len, s + 0x08, 4); memcpy(&pl, s + 0x10, sizeof pl);
        if (pl) {
            if (id == 0x80000000u && len >= 6) {
                g_client = r32(pl); g_dev = r16(pl + 4);
                printf("[rx] registered: client=%u device=0x%04X%s\n", g_client, g_dev,
                       g_client == 0xffffffffu ? " (REFUSED)" : ""); fflush(0);
                if (g_client != 0xffffffffu) { setNotif(g_cli, 0xC0000000u); g_regDone = 1; }
                else finish("MOST client refused", ST_TUNNEL);
            } else if (id == 0x80000003u && len >= 4) {              /* connect: count, then (device, key) pairs */
                n = r32(pl);
                for (i = 0; i < n && i < 16 && 8 + i * 4 <= len; ++i)
                    if (r16(pl + 4 + i * 4 + 2) == TUN_KEY) {
                        g_tgt = r16(pl + 4 + i * 4); g_targetUp = 1;
                        printf("[tunnel] UP, device 0x%04X\n", g_tgt); fflush(0);
                    }
            } else if (id == 0x80000001u) {
                onMessage(pl, len);
            }
        }
    }
    poll();
}

static void* thr(void* a) { connStart(g_conn); printf("[dsi] start() returned\n"); fflush(0); return 0; }
static void onSignal(int sig) { g_stop = 1; }

/* the time of day of the head unit clock (UTC), for the log */
static void clockText(char* b) {
    long t = time(0) % 86400; int h = (int)(t / 3600), m = (int)(t / 60 % 60), x = (int)(t % 60);
    b[0] = (char)('0' + h / 10); b[1] = (char)('0' + h % 10); b[2] = ':'; b[3] = (char)('0' + m / 10); b[4] = (char)('0' + m % 10);
    b[5] = ':'; b[6] = (char)('0' + x / 10); b[7] = (char)('0' + x % 10); b[8] = 0;
}

/* ---- demo: fake values for the bench. Nothing here touches MOST: no library, no socket, only the file. ---------- */
static int ramp(int from, int to, int t, int span) { return from + sdiv((to - from) * (t < 0 ? 0 : t > span ? span : t), span); }
static int wave(int t, int period, int low, int high) {              /* triangle */
    int x = smod(t, period), half = period / 2;
    return low + sdiv((high - low) * (x < half ? x : period - x), half);
}

typedef struct { const char* name; int ms; } Phase;
static const Phase DEMO[] = {
    { "idle: boost 1.00-1.05 bar absolute, filter 3-6 hPa, no regeneration", 8000 },
    { "acceleration: boost 1.0 -> 2.3 bar absolute in 4 s, back down in 2 s; rail and air follow", 6000 },
    { "release: boost 0.90 bar absolute (below ambient: -0.1 relative)", 4000 },
    { "regeneration: field 8 = 1 for 60 s, filter up to 30-40 hPa and down again, hotter exhaust", 60000 },
    { "diagnosis: state 1 (field 12) for 20 s, counters stopped", 20000 },
    { "reader stopped: the file is not written for 10 s (values must turn to -- after 6 s)", 10000 },
};
#define N_DEMO 6

static int demo(int secs) {
    int ph = -1, phStart = 0, lastWrite = -1000, lastSec = -1, k, t;
    char c[12];
    clockText(c);
    printf("DEMO: fake values, no MOST, nothing sent to the car\n");
    printf("[demo] %s UTC: writing %s for %d s, boost 10 times a second, script of %d phases that repeats\n", c, FILE_DME, secs, N_DEMO);
    fflush(0);
    for (k = 0; k < N_VAL; ++k) { g_v[k] = NOT_READ; g_at[k] = -1; }
    g_v[V_COUNT] = 0; g_v[V_BOOSTS] = 0;
    while (!g_stop && NOW < secs * 1000) {
        if (ph < 0 || NOW - phStart >= DEMO[ph].ms) {
            ph = ph + 1 < N_DEMO ? ph + 1 : 0; phStart = NOW;
            clockText(c);
            printf("[demo] %s UTC, t %d s: phase %d/%d %s\n", c, NOW / 1000, ph + 1, N_DEMO, DEMO[ph].name); fflush(0);
            if (ph == 4) { g_state = ST_DIAGNOSIS; writeValues(); }      /* one line with state 1, then nothing moves */
        }
        t = NOW - phStart;
        if (ph <= 3 && NOW - lastWrite >= 100) {                         /* 2.0.1: 10 a second, as "run" in the car */
            int boost = wave(NOW, 3000, 100, 105), rail = wave(NOW, 5000, 310, 330), air = wave(NOW, 4000, 70, 90);
            int exhaust = wave(NOW, 20000, 125, 140), filter = wave(NOW, 9000, 3, 6), regen = 0;
            if (ph == 1) {
                boost = t < 4000 ? ramp(100, 230, t, 4000) : ramp(230, 100, t - 4000, 2000);
                rail = 320 + (boost - 100) * 10; air = 80 + (boost - 100) * 6; exhaust = 130 + (boost - 100);
            } else if (ph == 2) {
                boost = 90; rail = 250; air = 60;
            } else if (ph == 3) {
                regen = 1;
                filter = t < 20000 ? ramp(5, 38, t, 20000) : t < 40000 ? wave(t, 4000, 30, 40) : ramp(34, 6, t - 40000, 20000);
                exhaust = t < 15000 ? ramp(140, 580, t, 15000) : t < 50000 ? wave(t, 6000, 560, 620) : ramp(600, 300, t - 50000, 10000);
            }
            lastWrite = NOW;
            g_v[V_BOOSTS]++; setValue(V_BOOST, boost);                               /* boost: every write */
            if (g_v[V_BOOSTS] % 10 == 1) { setValue(V_FILTER, filter); setValue(V_REGEN, regen); }    /* once a second */
            if (g_v[V_BOOSTS] % 40 == 2) setValue(V_RAIL, rail);                     /* one of the four a second, in turn */
            if (g_v[V_BOOSTS] % 40 == 12) setValue(V_EXHAUST, exhaust);
            if (g_v[V_BOOSTS] % 40 == 22) setValue(V_AIR, air);
            if (g_v[V_BOOSTS] % 40 == 32) setValue(V_VOLTS, 138);
            if (g_v[V_BOOSTS] % 100 == 1) setValue(V_AMBIENT, 101);                  /* every 10 s */
            g_state = ST_READING; writeValues();
        }
        if (NOW / 1000 != lastSec) {
            lastSec = NOW / 1000;
            printf("[t %4d] phase %d boost %d rail %d exhaust %d air %d filter %d volts %d regeneration %d ambient %d state %d writes %d\n",
                   lastSec, ph + 1, g_v[V_BOOST], g_v[V_RAIL], g_v[V_EXHAUST], g_v[V_AIR], g_v[V_FILTER], g_v[V_VOLTS], g_v[V_REGEN],
                   g_v[V_AMBIENT], ph == 4 ? 1 : ph == 5 ? -1 : 0, g_writes);
            fflush(0);
        }
        usleep(TICK_MS * 1000);
        g_ticks++;
    }
    g_state = ST_ENDED; writeValues();
    clockText(c);
    printf("[end] %s UTC: %s\n", c, g_stop ? "stopped" : "time is up");
    printf("RESULT: demo=1 writes=%d boosts=%d rename=%d (DEMO: fake values, no MOST, nothing sent to the car)\n",
           g_writes, g_v[V_BOOSTS], !g_renameBad);
    fflush(0);
    return 0;
}

/* 1 = the stop file of an earlier doubtful sign is there: its first character is the state to show */
static int stoppedBefore(void) {
    char b[80]; long n; int fd = open(FILE_STOP, 0);
    if (fd < 0) return 0;
    n = read(fd, b, sizeof b - 1); close(fd);
    if (n < 0) n = 0;
    b[n] = 0;
    while (n > 0 && (b[n - 1] == '\n' || b[n - 1] == '\r')) b[--n] = 0;
    printf("NOT STARTED: %s is there (%s). An earlier run stopped on a doubtful sign.\n", FILE_STOP, b);
    printf("It starts again after the head unit restarts, or after: rm %s\n", FILE_STOP);
    fflush(0);
    return (b[0] == '3') ? ST_TUNNEL : ST_DIAGNOSIS;
}
/* a crash ends the program at once, without a core dump (async-signal-safe) */
static void onFatal(int sig) { write(1, "dme-most crash\n", 15); _exit(9); }

#ifdef HOST
void* host_lib(void);
#endif

int main(int argc, char** argv) {
    void* lib = 0; void** vt; pthread_t t; int i, secs = 20, last = 0, lastMs = 0, demoMode = 0;
    static const char* names[] = { "/opt/sys/lib/libsys_dsi_colibry.cpp-ne.so.8",
        "/fs/sda0/opt/sys/lib/libsys_dsi_colibry.cpp-ne.so.8", "libsys_dsi_colibry.cpp-ne.so.8", 0 };
    if (argc == 2 && !strcmp(argv[1], "ping")) { }
    else if (argc == 3 && (!strcmp(argv[1], "run") || !strcmp(argv[1], "demo")) && (secs = (int)strtoul(argv[2], 0, 10)) >= 10 && secs <= 3600) {
        if (argv[1][0] == 'd') demoMode = 1; else g_run = 1;
    } else { printf("Usage: dme-most ping  |  dme-most run <seconds 10..3600>  |  dme-most demo <seconds 10..3600>\n"); return 2; }
    signal(SIGINT, onSignal); signal(SIGTERM, onSignal);
    signal(4, onFatal); signal(6, onFatal); signal(7, onFatal);
    signal(8, onFatal); signal(10, onFatal); signal(11, onFatal);
    if (demoMode) {
        printf("dme-most " DME_MOST_VERSION " (demo, at most %d s)\n", secs);
        return demo(secs);
    }
    printf("dme-most " DME_MOST_VERSION " (%s, read only: 01 <PID> and 22 F1 50, at most %d s)\n", g_run ? "run" : "ping", secs);
    fflush(0);
    for (i = 0; i < N_VAL; ++i) { g_v[i] = NOT_READ; g_at[i] = -1; }
    g_v[V_COUNT] = 0; g_v[V_BOOSTS] = 0;
    for (i = 0; i < N_RUN; ++i) g_due[i] = RUN[i].first;
    if ((i = stoppedBefore()) != 0) {
        if (g_run) { g_state = i; writeValues(); }
        return 5;
    }
#ifdef HOST
    lib = host_lib();
#else
    for (i = 0; names[i] && !lib; ++i) { lib = dlopen(names[i], RTLD_NOW | RTLD_GLOBAL); printf("[dsi] dlopen %s -> %s\n", names[i], lib ? "OK" : dlerror()); }
#endif
    if (!lib) return 1;
    connCtor = (FnConnCtor)need(lib, "_ZN14CDSIConnectionC1Ev");
    connAdd = (FnConnAdd)need(lib, "_ZN14CDSIConnection3addER10CDSIClient");
    connStart = (FnConnStart)need(lib, "_ZN14CDSIConnection5startEv");
    cliCtor = (FnCliCtor)need(lib, "_ZN10CDSIClientC1EPKcS1_ii");
    setNotif = (FnSetNotif)need(lib, "_ZN10CDSIClient15setNotificationEj");
    streamCtor = (FnStreamCtor)need(lib, "_ZN11CDSIOStreamC1ER11CDSIChannelP13CDSITCPSocketiN3DSI11RequestTypeENS4_7CommandEjRK8SPartyIDS9_i");
    streamWrite = (FnStreamWrite)need(lib, "_ZN11CDSIOStream5writeEPKvj");
    streamSend = (FnStreamSend)need(lib, "_ZN11CDSIOStream4sendEi");
    streamDtor = (FnStreamDtor)need(lib, "_ZN11CDSIOStreamD1Ev");
    vtable = need(lib, "_ZTV10CDSIClient");
    if (!connCtor || !connAdd || !connStart || !cliCtor || !setNotif || !streamCtor || !streamWrite || !streamSend || !streamDtor || !vtable) return 1;
    g_conn = calloc(1, 0x8c + 64); g_cli = (char*)calloc(1, 0x14c + 64);
    if (!g_conn || !g_cli) return 1;
    connCtor(g_conn);
    cliCtor(g_cli, "DSYSMOSTServer", "MOSTSubSystem", 4, 5);
    vt = (void**)calloc(32, sizeof(void*));
    if (!vt) return 1;
    memcpy(vt, (char*)vtable + 2 * sizeof(void*), 32 * sizeof(void*));
    vt[3] = (void*)onAttached; vt[4] = (void*)onDetached; vt[7] = (void*)onData;
    memcpy(g_cli, &vt, sizeof vt);
    printf("[dsi] add -> %d\n", connAdd(g_conn, g_cli)); fflush(0);
    if (pthread_create(&t, 0, thr, 0) != 0) { printf("[dsi] thread FAILED\n"); return 1; }
    while (!g_stop) {                                /* TICK_MS ticks; the work is done in the callbacks */
        usleep(TICK_MS * 1000);
        g_ticks++;
        if (NOW >= secs * 1000) finish(g_run ? "time is up" : "time is up (20 s)", ST_ENDED);
        if (g_callbacks != last) { last = g_callbacks; lastMs = NOW; }
        if (NOW - lastMs > 10000) finish("no callback from the library for 10 s", ST_ENDED);
    }
    if (!g_why[0]) g_state = ST_ENDED;               /* stopped by a signal */
    printf("[end] %s\n", g_why[0] ? g_why : "stopped"); fflush(0);
    if (g_latch) {
        static const char* text[] = { "", "1 diagnosis suspected: ", "", "3 tunnel refused: " };
        char b[120]; int n = 0; const char* p;
        for (p = text[g_state == ST_TUNNEL ? 3 : 1]; *p; ++p) b[n++] = *p;
        for (p = g_why; *p && n < 110; ++p) b[n++] = *p;
        b[n++] = '\n';
        printf("[stop] doubtful sign: %s written, no new start until the head unit restarts\n", FILE_STOP); fflush(0);
        if (!fileWrite(FILE_STOP, b, n)) { printf("[stop] can not write %s\n", FILE_STOP); fflush(0); }
    }
    for (i = 0; i < 150 && !g_done && g_attached && g_regDone; ++i) usleep(TICK_MS * 1000);
    if (g_run) writeValues();                        /* the last line: the state says why it stopped */
    printf("RESULT: attached=%d client=%d tunnel=%d refused=%d asked=%d answers=%d boosts=%d boosts_per_10s=%d state=%d stopfile=%d rename=%d callbacks=%d clean=%d\n",
           g_attached, g_regDone, g_targetUp, g_refused, g_asked, g_answers, g_v[V_BOOSTS],
           NOW >= 1000 ? sdiv(g_v[V_BOOSTS] * 10, NOW / 1000) : 0, g_state, g_latch, !g_renameBad, g_callbacks, g_done);
    fflush(0);
    exit(g_latch ? 6 : g_answers ? 0 : (g_targetUp ? 3 : 4));
    return 0;
}
