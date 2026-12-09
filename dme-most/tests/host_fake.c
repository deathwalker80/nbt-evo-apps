/* PC only: a stand-in for libsys_dsi_colibry and for DSYSMOSTServer, to run dme_most.c on the PC.
 * The engine computer answers with the bytes the car gave on 18/11 (readings from the PC).
 * DME_FAKE: up (2482 rpm), engine-off (0 rpm), no-target, refused (7F 31 12), silent (no answers), regen,
 *   and for dme-most 2: engine-off-mid (0 rpm after 40 answers), tester-mid (after 40 answers the engine computer
 *   answers 7F 01 21 busy), tester-start (7F 01 7F wrong session from the first request), silent-mid (no answers
 *   after 40), slow (each answer 400 ms late), no-ambient (7F 01 12 to 01 33), refused-mid (tunnel 7F 31 22 after 40). */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *mode;
static void *cli;
static struct { uint32_t id; uint8_t pl[128]; uint32_t len; } q[32];
static int qn;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static uint32_t cur_id; static uint8_t cur[256]; static uint32_t cur_n;
int fake_sent[0x20];

static void push(uint32_t id, const uint8_t *p, uint32_t n) {
    pthread_mutex_lock(&mu);
    if (qn < 32) { q[qn].id = id; memcpy(q[qn].pl, p, n); q[qn].len = n; qn++; }
    pthread_mutex_unlock(&mu);
}
static void w16(uint8_t *p, unsigned v) { p[0] = v; p[1] = v >> 8; }
static void w32(uint8_t *p, unsigned v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

static int answer(const uint8_t *rq, unsigned n, uint8_t *out) {
    static const struct { uint8_t pid, n, d[11]; } t[] = {
        {0x0C, 2, {0x26,0xC6}}, {0x70, 10, {0x02,0x00,0x00,0x0D,0xA9}}, {0x6D, 11, {0x02,0x00,0x00,0x16,0x60}},
        {0x78, 9, {0x03,0x07,0xFE,0x08,0xE1}}, {0x10, 2, {0x08,0xD7}}, {0x7A, 7, {0x01,0x00,0x64}},
        {0x42, 2, {0x33,0x40}}, {0x8B, 7, {0x1F,0x00,0xFF}}, {0x33, 1, {0x64}} };
    unsigned i;
    if (n == 3 && rq[0] == 0x22 && rq[1] == 0xF1 && rq[2] == 0x50) { memcpy(out, "\x62\xF1\x50\x0F\x1F\x90", 6); return 6; }
    if (n == 2 && rq[0] == 0x01)
        for (i = 0; i < sizeof t / sizeof t[0]; i++) if (t[i].pid == rq[1]) {
            out[0] = 0x41; out[1] = rq[1]; memcpy(out + 2, t[i].d, t[i].n);
            if (rq[1] == 0x0C && !strcmp(mode, "engine-off")) out[2] = out[3] = 0;
            if (rq[1] == 0x0C && !strcmp(mode, "engine-off-mid") && fake_sent[2] > 40) out[2] = out[3] = 0;
            if ((!strcmp(mode, "tester-mid") && fake_sent[2] > 40)) { out[0] = 0x7F; out[1] = 0x01; out[2] = 0x21; return 3; }
            if (!strcmp(mode, "tester-start")) { out[0] = 0x7F; out[1] = 0x01; out[2] = 0x7F; return 3; }
            if (rq[1] == 0x33 && !strcmp(mode, "no-ambient")) { out[0] = 0x7F; out[1] = 0x01; out[2] = 0x12; return 3; }
            if (rq[1] == 0x70) { static int k; int v = 3200 + (k++ % 40) * 100; out[5] = v >> 8; out[6] = v; return 2 + t[i].n; }
            if (rq[1] == 0x8B && !strcmp(mode, "regen")) out[3] = 1;
            return 2 + t[i].n;
        }
    fprintf(stderr, "FAKE: REQUEST NOT IN THE READ-ONLY LIST\n"); abort();
}

static void f_connCtor(void *c) { (void)c; }
static int f_connAdd(void *c, void *cl) { (void)c; cli = cl; return 0; }
static void f_cliCtor(void *c, const char *a, const char *b, int x, int y) { (void)c; (void)x; (void)y; fprintf(stderr, "FAKE client %s / %s\n", a, b); }
static void f_setNotif(void *c, unsigned a) { (void)c; (void)a; }
static void f_streamCtor(void *s, void *a, void *b, int fd, unsigned t, unsigned c, unsigned id, const void *p, const void *r, int z) {
    (void)s; (void)a; (void)b; (void)fd; (void)t; (void)c; (void)p; (void)r; (void)z; cur_id = id; cur_n = 0; }
static void f_streamWrite(void *s, const void *p, unsigned n) { (void)s; memcpy(cur, p, n); cur_n = n; }
static void f_streamDtor(void *s) { (void)s; }
static int f_streamSend(void *s, int t) {
    uint8_t e[128]; (void)s; (void)t;
    if (cur_id < 0x20) fake_sent[cur_id]++;
    if (cur_id == 0xF) { w32(e, 7); w16(e + 4, 0x0101); push(0x80000000u, e, 6); }
    else if (cur_id == 0x1) { if (cur_n != 12 || cur[8] != 0xF0 || cur[9] != 0x06) abort();
        if (strcmp(mode, "no-target")) { w32(e, 1); w16(e + 4, 0x0100); w16(e + 6, 0x06F0); push(0x80000003u, e, 8); } }
    else if (cur_id == 0x2) {
        const uint8_t *d = cur + 36; unsigned n = cur[32], an; uint8_t a[64];
        if (cur[20] != 0x06 || cur[21] != 0xF0 || cur[22] != 0x50 || cur[16] != 0x00 || cur[17] != 0x01) abort();
        if (n < 10 || d[0] != 0x63 || d[1] != 0xF0 || d[2] != 0x31 || d[3] != 0x01 || d[4] != 0x0F || d[5] != 0x0B || d[6] != 0x12 || d[8] != n - 9) abort();
        if (!strcmp(mode, "silent")) return 0;
        if (!strcmp(mode, "silent-mid") && fake_sent[2] > 40) return 0;
        if (!strcmp(mode, "slow")) usleep(400000);
        if (!strcmp(mode, "car70")) usleep(70000);     /* 2.0.1: an answer every 70 ms, as the tunnel measured in the car (61-88 ms) */
        memset(e, 0, sizeof e); w32(e + 4, 2); w16(e + 12, 0x0101); w16(e + 14, 0x0100); e[16] = 0x06; e[17] = 0xF0; w16(e + 18, 0x050); e[20] = 0xC;
        e[32] = 0xF0; e[33] = 0x63;
        if (!strcmp(mode, "refused-mid") && fake_sent[2] > 40) { memset(e, 0, sizeof e); w32(e + 4, 2); w16(e + 12, 0x0101); w16(e + 14, 0x0100); e[16] = 0x06; e[17] = 0xF0; w16(e + 18, 0x050); e[20] = 0xC; e[32] = 0xF0; e[33] = 0x63; e[34] = 0x7F; e[35] = 0x31; e[36] = 0x22; w32(e + 28, 5); push(0x80000001u, e, 37); return 0; }
        if (!strcmp(mode, "refused")) { e[34] = 0x7F; e[35] = 0x31; e[36] = 0x12; w32(e + 28, 5); push(0x80000001u, e, 37); return 0; }
        an = answer(d + 9, n - 9, a);
        memcpy(e + 34, "\x71\x01\x0F\x0B\x12", 5); e[39] = 0; e[40] = an; memcpy(e + 41, a, an); w32(e + 28, 9 + an);
        push(0x80000001u, e, 41 + an);
    }
    return 0;
}
static void f_connStart(void *c) {
    void **vt; char s[0x80]; int idle = 0; (void)c;
    memcpy(&vt, cli, sizeof vt);
    ((void (*)(void *))vt[3])(cli);
    for (;;) {
        uint32_t id = 0xC0000002u, len = 0; static uint8_t pl[128]; int have = 0;
        usleep(6000);                              /* the car: about 165 callbacks a second (19/11) */
        pthread_mutex_lock(&mu);
        if (qn) { id = q[0].id; len = q[0].len; memcpy(pl, q[0].pl, len); memmove(q, q + 1, sizeof q[0] * --qn); have = 1; }
        pthread_mutex_unlock(&mu);
        if (!have && ++idle < 2) continue;       /* other traffic keeps the callbacks coming */
        idle = 0;
        memset(s, 0, sizeof s);
        { const uint8_t *p = pl; memcpy(s + 0x08, &len, 4); memcpy(s + 0x10, &p, sizeof p); memcpy(s + 0x48, &id, 4); }
        ((void (*)(void *, void *))vt[7])(cli, s);
    }
}
static void *f_vtable[48];
static void report(void) { fprintf(stderr, "FAKE exit: register_target=%d messages=%d unregister_target=%d\n", fake_sent[1], fake_sent[2], fake_sent[5]); }
void *host_lib(void) { mode = getenv("DME_FAKE"); if (!mode) mode = "up"; atexit(report); return f_vtable; }
void *host_dlsym(void *h, const char *n) {
    (void)h;
    if (strstr(n, "CDSIConnectionC1")) return f_connCtor;
    if (strstr(n, "3addER")) return f_connAdd;
    if (strstr(n, "5startEv")) return f_connStart;
    if (strstr(n, "CDSIClientC1")) return f_cliCtor;
    if (strstr(n, "setNotification")) return f_setNotif;
    if (strstr(n, "CDSIOStreamC1")) return f_streamCtor;
    if (strstr(n, "5writeEPKvj")) return f_streamWrite;
    if (strstr(n, "4sendEi")) return f_streamSend;
    if (strstr(n, "CDSIOStreamD1")) return f_streamDtor;
    if (strstr(n, "_ZTV10CDSIClient")) return f_vtable;
    return 0;
}
