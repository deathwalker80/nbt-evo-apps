// ---- car data (CDS) ----------------------------------------------------------------------------------------
const char* const kProprieta[] = {
    "engine.RPMSpeed", "driving.speedActual", "driving.acceleration", "driving.gear", "engine.torque",
    "driving.acceleratorPedal", "driving.clutchPedal", "driving.steeringWheel", "engine.temperature",
    "driving.mode", "sensors.battery", "engine.info",
};
enum { C_GIRI = 0, C_VELOCITA, C_ACCEL, C_MARCIA, C_COPPIA, C_GAS, C_FRIZIONE, C_STERZO, C_TEMP, C_MODO, C_BATTERIA, C_INFO };
const u32 kNumProprieta = sizeof(kProprieta) / sizeof(kProprieta[0]);
const u32 kMaxValore = 300;
const u32 kRawNelLog = 2;              // the first values of every property go to the log in full

void* volatile g_valori[kNumProprieta];         // last value not yet read (CDS callback -> tick)
volatile u32 g_eventi[kNumProprieta];
u32 g_eventiStat[kNumProprieta];
u32 g_loggati[kNumProprieta];

// 0.1.10: the car values come from the file kFileCds, written by the second plugin EnginePlusData (asyncCallbacks yes,
// no menu entry). With asyncCallbacks no, which the press that opens MINI Connected needs, the HMI delivers no CDS value:
// emulator 0.1.5-0.1.9, not one "raw" line in any log while MINI Sport Plus and Velox (yes) got them in the same boot;
// the same as Meteo Tile (emulator F11b, F17). Format of PlusTileData (Meteo Tile 0.7, in the car 26/11-07/12):
//   engineplus-cds 1 <seconds since EnginePlusData started>
//   <property> <values received> <last value, the JSON of the CDS in ASCII>
//   ...
//   end <number of property lines>
// The file is taken only whole (header, "end" with the right count); a value goes to g_valori, as the CDS callback did,
// when its count moved, so leggiValori() below is unchanged.
const char* const kFileCds = "/dev/shmem/" NOME_PLUGIN ".cds";
const u32 kOgniCdsMs  = 200;
const u32 kCdsFermoMs = 12000;         // the seconds of the file still for 12 s: EnginePlusData stopped (it writes every 5 s)
const u32 kCdsMancaMs = 15000;         // no whole file 15 s after the start: said once in the log
const u32 kMaxFileCds = kNumProprieta * (kMaxValore + 48) + 64;
char g_bufCds[kMaxFileCds + 1];
u32 g_cdsVisti[kNumProprieta];         // count of each property at the last file taken
u32 g_cdsLetture = 0, g_cdsNuovi = 0, g_cdsScartati = 0;     // for the "30 s:" line
u32 g_cdsUltimaMs = 0, g_cdsInizioMs = 0, g_cdsSecondi = 0, g_cdsSecondiMs = 0;
bool g_cdsBuono = false, g_cdsDettoManca = false, g_cdsDettoFermo = false;

// a decimal number at p (no sign), p moved after it
bool numeroCds(const char*& p, u32* out) {
    if (*p < '0' || *p > '9') return false;
    u32 v = 0;
    while (*p >= '0' && *p <= '9') { if (v < 100000000u) v = v * 10 + (u32)(*p - '0'); ++p; }
    *out = v;
    return true;
}

// index of the property named by the n letters at p, or kNumProprieta
u32 proprietaCds(const char* p, u32 n) {
    for (u32 i = 0; i < kNumProprieta; ++i)
        if (strlen(kProprieta[i]) == n && strncmp(kProprieta[i], p, n) == 0) return i;
    return kNumProprieta;
}

// one property line "<name> <count> <json>\n": name, count and json (start, length); p moved after the line
bool rigaCds(const char*& p, const char** nome, u32* nNome, u32* conta, const char** json, u32* nJson) {
    *nome = p;
    while (*p && *p != ' ' && *p != '\n') ++p;
    *nNome = (u32)(p - *nome);
    if (*p != ' ' || *nNome == 0) return false;
    ++p;
    if (!numeroCds(p, conta) || *p != ' ') return false;
    ++p;
    *json = p;
    while (*p && *p != '\n') ++p;
    *nJson = (u32)(p - *json);
    if (*p != '\n') return false;
    ++p;
    return true;
}

void leggiFileCds(u32 ora) {
    if (!g_cdsInizioMs) g_cdsInizioMs = ora ? ora : 1;
    if (ora - g_cdsUltimaMs < kOgniCdsMs) return;
    g_cdsUltimaMs = ora;
    if (!g_cdsBuono && !g_cdsDettoManca && ora - g_cdsInizioMs > kCdsMancaMs) {
        g_cdsDettoManca = true;
        scriviLog("values: no %s %u s after the start: EnginePlusData not running (not installed, switched off or stopped by its start guard): no car values, only the reader and the test file", kFileCds, kCdsMancaMs / 1000);
    }
    int fd = open(kFileCds, O_RDONLY_Q);
    if (fd < 0) return;
    u32 n = 0;
    for (;;) {
        ssize_t_q r = read(fd, g_bufCds + n, kMaxFileCds - n);
        if (r <= 0) break;
        n += (u32)r;
        if (n >= kMaxFileCds) break;
    }
    close(fd);
    g_bufCds[n] = 0;
    // 1) whole? header, property lines, "end <lines>" as the last line
    static const char kTesta[] = "engineplus-cds 1 ";
    const char* p = g_bufCds;
    u32 secondi = 0, righe = 0, fine = 0;
    bool intero = n > 0 && n < kMaxFileCds && strncmp(p, kTesta, sizeof(kTesta) - 1) == 0;
    if (intero) { p += sizeof(kTesta) - 1; intero = numeroCds(p, &secondi) && *p == '\n'; ++p; }
    const char* corpo = p;
    while (intero) {
        if (strncmp(p, "end ", 4) == 0) { p += 4; intero = numeroCds(p, &fine) && *p == '\n' && p[1] == 0 && fine == righe; break; }
        const char* nome; const char* json; u32 nNome, conta, nJson;
        intero = rigaCds(p, &nome, &nNome, &conta, &json, &nJson);
        ++righe;
    }
    if (!intero) { ++g_cdsScartati; return; }
    ++g_cdsLetture;
    // 2) the values whose count moved (all of them when EnginePlusData started again: its seconds went back)
    const bool riavviato = g_cdsBuono && secondi < g_cdsSecondi;
    if (riavviato) scriviLog("values: EnginePlusData started again (%u s, was %u s): all values taken", secondi, g_cdsSecondi);
    p = corpo;
    for (u32 k = 0; k < righe; ++k) {
        const char* nome; const char* json; u32 nNome, conta, nJson;
        rigaCds(p, &nome, &nNome, &conta, &json, &nJson);
        u32 i = proprietaCds(nome, nNome);
        if (i >= kNumProprieta || (g_cdsBuono && !riavviato && conta == g_cdsVisti[i])) continue;
        if (nJson > kMaxValore - 1) nJson = kMaxValore - 1;
        char* b = (char*)malloc(nJson + 1);
        if (!b) continue;
        memcpy(b, json, nJson);
        b[nJson] = 0;
        void* vecchio = __atomic_exchange_n(&g_valori[i], (void*)b, __ATOMIC_ACQ_REL);
        if (vecchio) free(vecchio);
        g_eventi[i] += conta > g_cdsVisti[i] && !riavviato ? conta - g_cdsVisti[i] : conta;
        g_cdsVisti[i] = conta;
        ++g_cdsNuovi;
    }
    if (!g_cdsBuono) {
        g_cdsBuono = true;
        g_cdsSecondi = secondi; g_cdsSecondiMs = ora;
        scriviLog("values: %s from EnginePlusData, %u properties (EnginePlusData running for %u s)", kFileCds, righe, secondi);
    } else if (secondi != g_cdsSecondi) {
        g_cdsSecondi = secondi; g_cdsSecondiMs = ora;
        if (g_cdsDettoFermo) { g_cdsDettoFermo = false; scriviLog("values: EnginePlusData writes %s again", kFileCds); }
    } else if (!g_cdsDettoFermo && ora - g_cdsSecondiMs > kCdsFermoMs) {
        g_cdsDettoFermo = true;
        scriviLog("values: %s not rewritten for %u s: EnginePlusData stopped, the last car values stay", kFileCds, kCdsFermoMs / 1000);
    }
}

// number after "key" in a JSON text, in thousandths (12.345 -> 12345)
bool numeroDa(const char* s, const char* chiave, int* out) {
    const char* p = 0;
    u32 lc = strlen(chiave);
    for (const char* q = s; *q; ++q)
        if (*q == '"' && strncmp(q + 1, chiave, lc) == 0 && q[1 + lc] == '"') { p = q + 2 + lc; break; }
    if (!p) return false;
    while (*p && *p != '-' && (*p < '0' || *p > '9')) { if (*p == ',' || *p == '}' || *p == '{') return false; ++p; }
    bool neg = false;
    if (*p == '-') { neg = true; ++p; }
    if (*p < '0' || *p > '9') return false;
    int v = 0;                                   // 32-bit only (no 64-bit division helpers in the HMI)
    while (*p >= '0' && *p <= '9') { if (v < 2000000) v = v * 10 + (*p - '0'); ++p; }
    v *= 1000;
    if (*p == '.') {
        ++p;
        static const int pesi[3] = {100, 10, 1};
        for (u32 k = 0; *p >= '0' && *p <= '9'; ++k, ++p) if (k < 3) v += (*p - '0') * pesi[k];
    }
    *out = neg ? -v : v;
    return true;
}

// values of the car (or of the demo); -1 / false = not received yet
struct Auto {
    int giri;            // rpm
    int velocita;        // km/h x1000
    int lat, lon;        // m/s2 x1000 (driving.acceleration; unit not confirmed in the car)
    int marcia;          // raw driving.gear
    int coppia;          // Nm
    int gas;             // accelerator pedal position, %
    int frizione;        // clutch pedal position (0/1)
    int sterzo;          // steering wheel angle, degrees x1000
    int acqua, olio;     // engine and oil temperature, °C
    int modo;            // driving.mode
    int batteria;        // sensors.battery, %, 255 = not valid
    bool haGiri, haVel, haAccel, haMarcia, haCoppia, haGas, haFrizione, haSterzo, haTemp, haModo, haBatteria;
};
Auto g_auto;
int g_cilindri = -1;                   // engine.info numberOfCylinders, -1 = not received
int g_carburante = -1;                 // engine.info fuelType, -1 = not received (15 = not valid); 6 = diesel on the F60 Cooper D

void leggiValori() {
    for (u32 i = 0; i < kNumProprieta; ++i) {
        char* b = (char*)__atomic_exchange_n(&g_valori[i], (void*)0, __ATOMIC_ACQ_REL);
        if (!b) continue;
        if (g_loggati[i] < kRawNelLog) { ++g_loggati[i]; scriviLog("raw %s #%u: %s", kProprieta[i], g_loggati[i], b); }
        int v, w;
        Auto& a = g_auto;
        switch (i) {
            case C_GIRI:      if (numeroDa(b, "RPMSpeed", &v)) { a.giri = v / 1000; a.haGiri = true; } break;
            case C_VELOCITA:  if (numeroDa(b, "speedActual", &v)) { a.velocita = v; a.haVel = true; } break;
            case C_ACCEL:     if (numeroDa(b, "lateral", &v) && numeroDa(b, "longitudinal", &w)) { a.lat = v; a.lon = w; a.haAccel = true; } break;
            case C_MARCIA:    if (numeroDa(b, "gear", &v)) { a.marcia = v / 1000; a.haMarcia = true; } break;
            case C_COPPIA:    if (numeroDa(b, "torque", &v)) { a.coppia = v / 1000; a.haCoppia = true; } break;
            case C_GAS:       if (numeroDa(b, "position", &v)) { a.gas = v / 1000; a.haGas = true; } break;
            case C_FRIZIONE:  if (numeroDa(b, "position", &v)) { a.frizione = v / 1000; a.haFrizione = true; } break;
            case C_STERZO:    if (numeroDa(b, "angle", &v)) { a.sterzo = v; a.haSterzo = true; } break;
            case C_TEMP:
                if (numeroDa(b, "engine", &v)) { a.acqua = v / 1000; a.haTemp = true; }
                if (numeroDa(b, "oil", &v)) { a.olio = v / 1000; a.haTemp = true; }
                break;
            case C_MODO:
                if (numeroDa(b, "mode", &v)) {
                    v /= 1000;
                    if (!a.haModo || v != a.modo) scriviLog("driving.mode %d -> %d", a.haModo ? a.modo : -1, v);
                    a.modo = v; a.haModo = true;
                }
                break;
            // battery: 255 = not valid (the car sends it for a while after the start): the last valid value is kept
            case C_BATTERIA:  if (numeroDa(b, "battery", &v) && v >= 0 && v <= 100000) { a.batteria = v / 1000; a.haBatteria = true; } break;
            case C_INFO:
                if (numeroDa(b, "fuelType", &v) && v / 1000 != 15 && v / 1000 != g_carburante) {
                    g_carburante = v / 1000;
                    scriviLog("engine.info fuelType %d -> shift light %s", g_carburante, g_carburante == 6 ? "diesel" : "petrol");
                }
                if (numeroDa(b, "numberOfCylinders", &v) && v / 1000 >= 2 && v / 1000 <= 12) g_cilindri = v / 1000;
                break;
            default: break;
        }
        free(b);
    }
}
