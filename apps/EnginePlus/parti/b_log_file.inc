// ---- time and log --------------------------------------------------------------------------------------------
u32 adessoMs() {
    long ts[2] = {0, 0};
    if (clock_gettime(CLOCK_MONOTONIC_Q, ts) == 0) return (u32)ts[0] * 1000u + (u32)(ts[1] / 1000000);
    return (u32)time(0) * 1000u;
}

const char* nomeDirent(void* ent) {
    const char* p = (const char*)ent;
    short len20 = *(const short*)(p + 18);
    if (len20 > 0 && len20 < 64 && strlen(p + 20) == (u32)len20) return p + 20;
    short len12 = *(const short*)(p + 10);
    if (len12 > 0 && len12 < 64 && strlen(p + 12) == (u32)len12) return p + 12;
    return 0;
}

char g_logChiavetta[192] = "";

const char* strrchr_q(const char* s, char c) {        // last c in s (no strrchr declared in bmw_plugin.h)
    const char* r = 0;
    for (; *s; ++s) if (*s == c) r = s;
    return r;
}
time_t_q g_ultimaRicerca = 0;

void cercaChiavetta() {
    time_t_q ora = time(0);
    if (g_logChiavetta[0] || (g_ultimaRicerca && ora - g_ultimaRicerca < 20)) return;
    g_ultimaRicerca = ora;
    void* d = opendir("/mnt");
    if (!d) return;
    void* e;
    while ((e = readdir(d)) != 0) {
        const char* n = nomeDirent(e);
        if (!n || strncmp(n, "umass", 5) != 0) continue;
        char cartella[96];
        snprintf(cartella, sizeof(cartella), "/mnt/%s/nbt-evo-apps", n);
        if (access(cartella, F_OK_Q) == 0) snprintf(g_logChiavetta, sizeof(g_logChiavetta), "%s/%s.log", cartella, NOME_PLUGIN);
        else snprintf(g_logChiavetta, sizeof(g_logChiavetta), "/mnt/%s/%s.log", n, NOME_PLUGIN);
        break;
    }
    closedir(d);
}

// the start count on the stick: <stick>/nbt-evo-apps/EnginePlus.avvii, only if that folder exists (false: no stick)
bool avviiSuChiavetta(char* out, u32 n) {
    cercaChiavetta();
    const char* fine = g_logChiavetta[0] ? strrchr_q(g_logChiavetta, '/') : 0;
    if (!fine) return false;
    u32 lc = (u32)(fine - g_logChiavetta);
    if (lc < 14 || strncmp(fine - 13, "/nbt-evo-apps", 13) != 0 || lc + 1 + strlen(NOME_PLUGIN) + 7 >= n) return false;
    memcpy(out, g_logChiavetta, lc);
    snprintf(out + lc, n - lc, "/%s.avvii", NOME_PLUGIN);
    return true;
}

void scriviRiga(const char* path, const char* riga) {
    void* f = fopen(path, "a");
    if (!f) return;
    fprintf(f, "%s\n", riga);
    fclose(f);
}

// 0.1.6: every start begins a new log. At the first line of this start (and when the log passes kLogMaxByte) the log
// is moved to <log>.1, which replaces the .1 of before: the log of the previous start stays readable (a start that
// ended badly is often what must be read), nothing older piles up (emulator 12/12: 14 starts in one stick log).
const u32 kLogMaxByte = 1024 * 1024;
struct FileLog { bool nuovo; u32 byte; };
FileLog g_fileShmem = {false, 0}, g_fileChiavetta = {false, 0};

void scriviRigaLog(const char* path, const char* riga, FileLog& f) {
    if (!f.nuovo || f.byte > kLogMaxByte) {
        char vecchio[200];
        snprintf(vecchio, sizeof(vecchio), "%s.1", path);
        unlink(vecchio);
        rename(path, vecchio);
        f.nuovo = true;
        f.byte = 0;
    }
    scriviRiga(path, riga);
    f.byte += strlen(riga) + 1;
}

void scriviLog(const char* fmt, ...) {
    char msg[900];
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    __builtin_va_end(ap);
    int tmv[16];
    memset(tmv, 0, sizeof(tmv));
    time_t_q t = time(0);
    localtime_r(&t, tmv);
    char riga[1000];
    snprintf(riga, sizeof(riga), "%02d:%02d:%02d UTC [%d] %s", tmv[2], tmv[1], tmv[0], getpid(), msg);
    scriviRigaLog(kLogShmem, riga, g_fileShmem);
    cercaChiavetta();
    if (g_logChiavetta[0]) scriviRigaLog(g_logChiavetta, riga, g_fileChiavetta);
}

// ---- small files -------------------------------------------------------------------------------------------
// the whole numbers of a text: returns how many
int numeriDa(const char* b, int* out, int max) {
    int n = 0;
    for (int i = 0; b[i] && n < max;) {
        bool neg = false;
        if (b[i] == '-' && b[i + 1] >= '0' && b[i + 1] <= '9') { neg = true; ++i; }
        if (b[i] >= '0' && b[i] <= '9') {
            int v = 0;
            while (b[i] >= '0' && b[i] <= '9') { if (v < 100000000) v = v * 10 + (b[i] - '0'); ++i; }
            out[n++] = neg ? -v : v;
        } else {
            ++i;
        }
    }
    return n;
}

// up to 8 numbers of a small text file; returns how many (-1: no file)
int leggiNumeri(const char* path, int* out, int max) {
    int fd = open(path, O_RDONLY_Q);
    if (fd < 0) return -1;
    char b[96];
    memset(b, 0, sizeof(b));
    read(fd, b, sizeof(b) - 1);
    close(fd);
    return numeriDa(b, out, max);
}

// the line of the reader: returns how many numbers (-1: no file, -2: empty or without its end, not used)
int leggiRiga(const char* path, int* out, int max) {
    int fd = open(path, O_RDONLY_Q);
    if (fd < 0) return -1;
    char b[200];
    memset(b, 0, sizeof(b));
    ssize_t_q r = read(fd, b, sizeof(b) - 1);
    close(fd);
    if (r <= 0 || b[r - 1] != '\n') return -2;
    return numeriDa(b, out, max);
}

void scriviNumeri(const char* path, const int* v, int n) {
    void* f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < n; ++i) fprintf(f, i ? " %d" : "%d", v[i]);
    fprintf(f, "\n");
    fclose(f);
}

// [u32 size][bytes] of a file in the plugin folder (pictures: at most 1 MB); every failure is written in the log
unsigned char* bloccoDaFile(const char* nome) {
    char path[192];
    snprintf(path, sizeof(path), "%s/%s", kDirPlugin, nome);
    int fd = open(path, O_RDONLY_Q);
    if (fd < 0) { scriviLog("%s: MISSING (cannot open %s)", nome, path); return 0; }
    u32 cap = 1024 * 1024, tot = 0;     // the menu backgrounds are 264-267 KB: 256 KB cut them out
    unsigned char* b = (unsigned char*)malloc(4 + cap);
    if (!b) { close(fd); scriviLog("%s: no memory for %u bytes", nome, cap); return 0; }
    for (;;) {
        if (tot == cap) { close(fd); free(b); scriviLog("%s: bigger than %u bytes, not sent", nome, cap); return 0; }
        ssize_t_q r = read(fd, b + 4 + tot, cap - tot);
        if (r <= 0) break;
        tot += (u32)r;
    }
    close(fd);
    if (!tot) { free(b); scriviLog("%s: empty file", nome); return 0; }
    memcpy(b, &tot, 4);
    return b;
}

