// MINI Sport Plus on the PC (Linux x86) with a fake HMI framework: car values in, and what the plugin sends out is kept
// as the state of the screen (picture of every model, position of every component). At the chosen moments the
// state is written to test/out/<name>.txt; preview.py draws it as the HMI would.
// Usage: sh apps/MiniSportPlus/test/host.sh
#include "../mini_sport_plus.cpp"
extern "C" int printf(const char*, ...);
extern "C" int memcmp(const void*, const void*, unsigned long);
extern "C" void bsCrea(void* self, const char* s) __asm__("_ZN3bmw11BasicStringIcEC1EPKc");
extern "C" void bsCrea(void* self, const char* s) { *(const char**)self = s; }
extern "C" void bsDistruggi(void* self) __asm__("_ZN3bmw11BasicStringIcED1Ev");
extern "C" void bsDistruggi(void*) {}
extern "C" void bsCopia(void* self, const void* altra) __asm__("_ZN3bmw11BasicStringIcEC1ERKS1_");
extern "C" void bsCopia(void* self, const void* altra) { *(const char**)self = *(const char* const*)altra; }
extern "C" void parcelDistruggi(void*) {}
extern "C" void* dlsym(void*, const char*) { return 0; }     // QNX RTLD_DEFAULT (-2) means nothing on Linux
extern "C" int fwrite(const void*, u32, u32, void*);
extern "C" char* strcpy(char*, const char*);

// time of the test, moved by the test itself
u32 g_finto = 100000;
extern "C" int clock_gettime(int, void* ts) {
    long* t = (long*)ts;
    t[0] = (long)(g_finto / 1000);
    t[1] = (long)(g_finto % 1000) * 1000000L;
    return 0;
}

namespace bmw {
BufferStream::~BufferStream() {}
// Image: the bytes are kept in a buffer of the test (pointer + size in the storage)
Image::Image(const unsigned char* d, u32 n) {
    unsigned char* c = (unsigned char*)malloc(n);
    memcpy(c, d, n);
    memcpy(m_storage, &c, sizeof(c));
    memcpy(m_storage + 8, &n, 4);
}
ImageID::ImageID(u32 id) { memcpy(m_storage, &id, 4); }
Parcel::Parcel(bool v) { m_storage[0] = 'b'; m_storage[1] = v; }
Parcel::Parcel(int v) { m_storage[0] = 'i'; memcpy(m_storage + 4, &v, 4); }
PluginApp::PluginApp(IDispatcher&, BasicString<char>, u32, u32, RHMIInterfaceVersion, const Bundle&, const Bundle&) {}
u32 g_attesaPost = 0;
void PluginApp::post(Runnable*, u32 ms) { g_attesaPost = ms; }

const u32 kMaxId = 4000;
u32 g_idDi[kMaxId];              // model -> picture id of MiniSportPlus_ALL_Images.zip (0 = none)
u32 g_imgDi[kMaxId];             // model -> number of the picture file sent (0 = none)
int g_x[kMaxId], g_y[kMaxId];    // component -> position set (-1000000 = as in the XML)
u32 g_nImg = 0, g_nId = 0, g_nProp = 0, g_nTesti = 0;
const char* g_dirOut = "test/out";

void PluginApp::updateModel(u32, const char*) { ++g_nTesti; }
void PluginApp::updateModel(u32 id, const Image& im) {
    unsigned char* c; u32 n;
    memcpy(&c, &im, sizeof(c));
    memcpy(&n, (const unsigned char*)&im + 8, 4);
    ++g_nImg;
    char path[160];
    snprintf(path, sizeof(path), "%s/img_%u.png", g_dirOut, g_nImg);
    void* f = fopen(path, "wb");
    if (f) { fwrite(c, 1, n, f); fclose(f); }
    free(c);
    if (id < kMaxId) { g_imgDi[id] = g_nImg; g_idDi[id] = 0; }
}
void PluginApp::updateModel(u32 id, const ImageID& im) {
    u32 n; memcpy(&n, &im, 4);
    if (id < kMaxId) { g_idDi[id] = n; g_imgDi[id] = 0; }
    ++g_nId;
}
void PluginApp::setProperty(u32 c, u32 p, const Parcel& v) {
    ++g_nProp;
    const unsigned char* s = (const unsigned char*)&v;
    int i; memcpy(&i, s + 4, 4);
    if (c >= kMaxId || s[0] != 'i') { printf("  setProperty %u.%u (unexpected)\n", c, p); return; }
    if (p == kPropX) g_x[c] = i;
    else if (p == kPropY) g_y[c] = i;
    else printf("  setProperty %u.%u = %d (unexpected)\n", c, p, i);
}
// pad table of the test: Map = 8 cells (key, Variant) kept in a block of the test; the storage of the real class is 24 bytes
struct CellaFinta { unsigned chiave; bool usata; Variant v; };
u32 g_tabId1 = 0;
u32 g_tabelle = 0, g_tabId = 0, g_tabModello = 0, g_tabTesti = 0, g_celleLibere = 0;
struct MappaFinta { void* m_table; };                 // first field of the real class
extern "C" Variant* mapCella(MappaFinta* self, const unsigned* k) __asm__("_ZN3bmw3MapIjNS_7VariantEEixERKj");
extern "C" Variant* mapCella(MappaFinta* self, const unsigned* k) {
    if (!self->m_table) { self->m_table = malloc(8 * sizeof(CellaFinta)); memset(self->m_table, 0, 8 * sizeof(CellaFinta)); }
    CellaFinta* c = (CellaFinta*)self->m_table;
    for (int i = 0; i < 8; ++i) if (c[i].usata && c[i].chiave == *k) return &c[i].v;
    for (int i = 0; i < 8; ++i) if (!c[i].usata) { c[i].usata = true; c[i].chiave = *k; c[i].v.m_obj = 0; return &c[i].v; }
    return &c[0].v;
}
extern "C" void mapDistruggi(MappaFinta* self) __asm__("_ZN3bmw3MapIjNS_7VariantEED1Ev");
extern "C" void mapDistruggi(MappaFinta* self) {
    if (!self->m_table) return;
    CellaFinta* c = (CellaFinta*)self->m_table;
    for (int i = 0; i < 8; ++i) if (c[i].usata && c[i].v.m_obj) { delete c[i].v.m_obj; ++g_celleLibere; }
    free(self->m_table);
}
DataTableBase::DataTableBase(Map<unsigned, Variant>* colonne, unsigned quante) {
    memcpy(m_storage, &colonne, sizeof(colonne));
    memcpy(m_storage + 8, &quante, 4);
}
void PluginApp::updateModel(u32 id, const DataTableBase& t) {
    Map<unsigned, Variant>* col; unsigned n;
    memcpy(&col, &t, sizeof(col));
    memcpy(&n, (const unsigned char*)&t + 8, 4);
    ++g_tabelle; g_tabModello = id; g_tabId = 0; g_tabTesti = 0;
    for (unsigned c = 0; c < n; ++c) {
        Variant::Contenitore* o = col[c][0].m_obj;
        if (!o) continue;
        Variant::Contenitore* copia = o->clone();          // the HMI clones the cells: clone() runs here too
        if (copia->type() == 0x2b && c == 0) memcpy(&g_tabId, (const unsigned char*)copia + sizeof(void*), 4);
        else if (copia->type() == 0x2b && c == 1) memcpy(&g_tabId1, (const unsigned char*)copia + sizeof(void*), 4);
        else if (copia->type() == 0x22) ++g_tabTesti;
        else printf("  table: column %u type %d (unexpected)\n", c, copia->type());
        delete copia;
    }
}
bool PluginApp::onInit() { return true; }
void PluginApp::addHandler(u32 id, const DelegatoAzione& d) { printf("  addHandler(%u)\n", id); (void)d; }
void PluginApp::onFinalize() {}
DelegatoCds g_cds[32]; u32 g_nCds = 0;
void PluginApp::cdsAddPropertyChangedEventHandler(BasicString<char>&, u32, const DelegatoCds& d) { g_cds[g_nCds++] = d; }
}

void cds(u32 i, const char* json) {
    static u16 buf[512]; u32 n = 0;
    while (json[n] && n < 511) { buf[n] = (unsigned char)json[n]; ++n; }
    buf[n] = 0;
    u16* p = buf;
    bmw::g_cds[i].funzione(bmw::g_cds[i].oggetto, *(const bmw::BasicString<u16>*)&p);
}

// 0.9.6: the pair number of the plugin against the two pictures really put in the table
bool dueGiuste(u32 coppiaId) {
    const u32 c = coppiaId - kIdCasella;
    return bmw::g_tabId == kIdCasella + c % kCasellaPerStato && bmw::g_tabId1 == kIdCasellaGiri + c / kCasellaPerStato;
}
void avantiVero(u32 ms) {                   // as the HMI does: the next turn after the wait the plugin asked for
    for (u32 t = 0; t < ms;) { u32 a = bmw::g_attesaPost ? bmw::g_attesaPost : kTickMs; g_finto += a; t += a; giroRun(0); }
}
void avanti(u32 ms) {                       // ticks of kTickMs
    for (u32 t = 0; t < ms; t += kTickMs) { g_finto += kTickMs; giroRun(0); }
}

void scegliMenu(int i) {
    static char finto[64];
    sceltaMenu((void*)(unsigned long)(kAzioneScelta0 + i), *(const bmw::Parcel*)finto);   // object = action id, as in onInit
}

// state of the screen for the preview: page, theme, background picture of each model, picture id of each model,
// position of each component that was moved
void fotografa(const char* nome, int stato) {
    char path[160];
    snprintf(path, sizeof(path), "%s/%s.txt", bmw::g_dirOut, nome);
    void* f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "state %d\ntheme %d\nmenu %d\n", stato, g_tema, g_pagina);
    for (u32 m = 0; m < bmw::kMaxId; ++m) {
        if (bmw::g_imgDi[m]) fprintf(f, "img %u %s/img_%u.png\n", m, bmw::g_dirOut, bmw::g_imgDi[m]);
        if (bmw::g_idDi[m]) fprintf(f, "id %u %u\n", m, bmw::g_idDi[m]);
        if (bmw::g_x[m] != -1000000) fprintf(f, "x %u %d\n", m, bmw::g_x[m]);
        if (bmw::g_y[m] != -1000000) fprintf(f, "y %u %d\n", m, bmw::g_y[m]);
    }
    fclose(f);
    printf("== %s: pictures %u ids %u moves %u so far\n", nome, bmw::g_nImg, bmw::g_nId, bmw::g_nProp);
}

void valoriBase(int modo) {
    char b[96];
    snprintf(b, sizeof(b), "{\"mode\":%d}", modo);
    cds(C_MODO, b);
    cds(C_TEMP, "{\"temperature\":{\"engine\":89,\"oil\":100}}");
    cds(C_GAS, "{\"acceleratorPedal\":{\"position\":64,\"ecoPosition\":0}}");
    cds(C_COPPIA, "{\"torque\":182}");
    cds(C_MARCIA, "{\"gear\":3}");
    cds(C_BATTERIA, "{\"battery\":82}");
    cds(C_STERZO, "{\"steeringWheel\":{\"angle\":-12.5,\"speed\":-0.0,\"error\":0}}");
    cds(C_FRIZIONE, "{\"clutchPedal\":{\"position\":0}}");
    cds(C_GIRI, "{\"RPMSpeed\":4230}");
    cds(C_VELOCITA, "{\"speedActual\":0}");
    cds(C_ACCEL, "{\"acceleration\":{\"lateral\":0.0,\"longitudinal\":0.0}}");
}

void velocita(int kmh) { char b[64]; snprintf(b, sizeof(b), "{\"speedActual\":%d}", kmh); cds(C_VELOCITA, b); }
void accel(const char* lat, const char* lon) {
    char b[128]; snprintf(b, sizeof(b), "{\"acceleration\":{\"lateral\":%s,\"longitudinal\":%s}}", lat, lon); cds(C_ACCEL, b);
}

int main() {
    for (u32 m = 0; m < bmw::kMaxId; ++m) bmw::g_x[m] = bmw::g_y[m] = -1000000;
    static unsigned char mem[0x200];
    g_app = (bmw::PluginApp*)mem;
    {   // start count on the stick: the path is taken from the log path found on the stick
        char out[192];
        g_ultimaRicerca = time(0);
        strcpy(g_logChiavetta, "/mnt/umass0/nbt-evo-apps/MiniSportPlus.log");
        bool a = avviiSuChiavetta(out, sizeof(out));
        printf("== stick count, folder nbt-evo-apps: %d %s\n", (int)a, a ? out : "-");
        strcpy(g_logChiavetta, "/mnt/umass0/MiniSportPlus.log");
        bool b = avviiSuChiavetta(out, sizeof(out));
        printf("== stick count, stick without the folder: %d (expected 0)\n", (int)b);
        g_logChiavetta[0] = 0;
        g_ultimaRicerca = 0;
    }
    // start count (0.9: RAM + flash): three short starts, then off; a restart of the head unit empties the RAM, the flash keeps it off
    {
        unlink(kAvvii); unlink(kAvviiFlash);
        int n = 0, esito[8], k = 0;
        esito[k++] = contaAvvio(&n) && n == 1;
        esito[k++] = contaAvvio(&n) && n == 2;
        esito[k++] = contaAvvio(&n) && n == 3;
        esito[k++] = !contaAvvio(&n);
        unlink(kAvvii);                                   // head unit restarted: /dev/shmem is empty
        esito[k++] = !contaAvvio(&n);
        int zero = 0;
        scriviNumeri(kAvvii, &zero, 1); scriviNumeri(kAvviiFlash, &zero, 1);    // what a good start writes
        esito[k++] = contaAvvio(&n) && n == 1;
        scriviNumeri(kAvvii, &zero, 1); scriviNumeri(kAvviiFlash, &zero, 1);
        bool tutti = true;
        for (int i = 0; i < k; ++i) if (!esito[i]) tutti = false;
        printf("== start count: %d %d %d %d %d %d -> %s\n", esito[0], esito[1], esito[2], esito[3], esito[4], esito[5], tutti ? "OK" : "WRONG");
    }
    printf("== onInit (the fake framework has no vtable: creaApp is not run here)\n");
    appOnInit(g_app);
    avanti(2000);
    printf("== CDS registered: %u\n", bmw::g_nCds);
    int v;
    printf("== numbers: %d %d %d %d\n", numeroDa("{\"RPMSpeed\":3250}", "RPMSpeed", &v) ? v : -1,
           numeroDa("{\"acceleration\":{\"lateral\":-0.25,\"longitudinal\":1.5}}", "longitudinal", &v) ? v : -1,
           numeroDa("{\"steeringWheel\":{\"angle\":-8.3}}", "angle", &v) ? v : -1,
           numeroDa("{\"gear\":\"N\"}", "gear", &v) ? v : -1);
    printf("== sqrt: %d %d %d\n", radice(0), radice(430 * 430), radice(1000000 + 2));

    for (int tema = 0; tema < 2; ++tema) {
        const char* tn = tema ? "sport" : "mid";
        char nome[64];
        valoriBase(tema ? 4 : 3);                 // driving.mode in the car: 3 = MID, 4 = SPORT
        avanti(200);
        // menu with each choice
        for (int i = 0; i < 4; ++i) { scegliMenu(i); avanti(100); snprintf(nome, sizeof(nome), "menu%d_%s", i, tn); fotografa(nome, 100); }
        // revs page
        scegliMenu(PAG_GIRI);
        avanti(300);
        snprintf(nome, sizeof(nome), "giri_%s", tn); fotografa(nome, 110);
        cds(C_GIRI, "{\"RPMSpeed\":6080}");
        avanti(100);
        snprintf(nome, sizeof(nome), "giri_alti_%s", tn); fotografa(nome, 110);
        cds(C_GIRI, "{\"RPMSpeed\":830}");
        cds(C_MARCIA, "{\"gear\":0}");
        avanti(100);
        snprintf(nome, sizeof(nome), "giri_minimo_%s", tn); fotografa(nome, 110);
        cds(C_GIRI, "{\"RPMSpeed\":4230}");
        cds(C_MARCIA, "{\"gear\":3}");
        // G-meter: a minute of curves, then a right curve with some push
        scegliMenu(PAG_G);
        static const char* const lats[6] = {"3.1", "-8.6", "1.0", "-2.0", "9.0", "0.5"};
        static const char* const lons[6] = {"1.2", "0.4", "4.0", "-9.5", "-1.0", "2.5"};
        for (int k = 0; k < 30; ++k) { accel(lats[k % 6], lons[k % 6]); avanti(2000); }
        accel("3.70", "1.96");
        avanti(500);
        snprintf(nome, sizeof(nome), "gmeter_%s", tn); fotografa(nome, 111);
        accel("0.0", "0.0");
        // timers: stop, then 0-100 in ~6.8 s, 80-120, braking 100-0
        scegliMenu(PAG_CRONO);
        velocita(0);
        avanti(1000);
        snprintf(nome, sizeof(nome), "crono_pronto_%s", tn); fotografa(nome, 112);
        for (int k = 1; k <= 74; ++k) { velocita(k); avanti(50); }
        snprintf(nome, sizeof(nome), "crono_corsa_%s", tn); fotografa(nome, 112);
        for (int k = 75; k <= 125; ++k) { velocita(k); avanti(100); }
        for (int k = 124; k >= 0; k -= 2) { velocita(k); avanti(50); }
        avanti(300);
        snprintf(nome, sizeof(nome), "crono_fatto_%s", tn); fotografa(nome, 112);
        // engine
        scegliMenu(PAG_MOTORE);
        avanti(300);
        snprintf(nome, sizeof(nome), "motore_%s", tn); fotografa(nome, 113);
    }
    // demo (engine off): the file switches it on within 5 s
    { void* f = fopen(kDemo, "w"); if (f) fclose(f); }
    scegliMenu(PAG_GIRI);
    avanti(9000);
    fotografa("demo_giri", 110);
    scegliMenu(PAG_CRONO);
    avanti(9000);
    fotografa("demo_crono", 112);
    unlink(kDemo);
    avanti(6000);
    // diesel, manual gearbox (F60 Cooper D, 16/11): the car says fuelType 6 and no gear; gears from revs and speed
    {
        static const int r[6] = {1167, 625, 392, 281, 220, 183};
        for (int i = 0; i < 6; ++i) g_rapp[i] = r[i];
        for (int i = 0; i < 5; ++i) g_limite[i] = radice((u32)(r[i] * r[i + 1]));
        g_nRapp = 6;
    }
    cds(C_INFO, "{\"info\":{\"numberOfGears\":6,\"numberOfCylinders\":4,\"fuelType\":6,\"gearboxType\":0,\"displacement\":2000}}");
    cds(C_MARCIA, "{\"gear\":0}");
    cds(C_COPPIA, "{\"torque\":-27}");
    for (int tema = 0; tema < 2; ++tema) {
        const char* tn = tema ? "sport" : "mid";
        char nome[64];
        char b[32]; snprintf(b, sizeof(b), "{\"mode\":%d}", tema ? 4 : 3); cds(C_MODO, b);
        scegliMenu(PAG_GIRI);
        cds(C_GIRI, "{\"RPMSpeed\":830}"); velocita(0);
        avanti(600);
        snprintf(nome, sizeof(nome), "diesel_folle_%s", tn); fotografa(nome, 110);
        cds(C_GIRI, "{\"RPMSpeed\":3210}"); velocita(82);
        avanti(600);
        snprintf(nome, sizeof(nome), "diesel_terza_%s", tn); fotografa(nome, 110);
        cds(C_GIRI, "{\"RPMSpeed\":4650}"); velocita(40);
        avanti(600);
        snprintf(nome, sizeof(nome), "diesel_rosso_%s", tn); fotografa(nome, 110);
        scegliMenu(PAG_MOTORE);
        avanti(600);
        snprintf(nome, sizeof(nome), "diesel_motore_%s", tn); fotografa(nome, 113);
    }
    printf("== records: 0-100 %d ms, 0-50 %d ms, 80-120 %d ms, braking %d mm\n", g_record[0], g_record[1], g_record[2], g_record[3]);
    // home tile (0.9.1): the frame follows the line of the reader and the revs (diesel: lights from 3000, shift at 4000)
    {
        bool ok = true;
        { void* f = fopen(kFileScalaProva, "w"); if (f) { fprintf(f, "150\n"); fclose(f); } }   // the checks below are on the 1.5 bar scale
        avanti(6000);
        struct { const char* riga; int giri; u32 atteso; const char* cosa; } p[] = {
            {0, 2000, kIdCasella, "no file of the reader"},
            {"1 236 0 0 0 0 0 0 -9999 -9999 100 0 1\n", 2000, kIdCasella + 1 + 37, "2.36 bar absolute, 100 kPa outside = 1.36 -> level 37 (1.35)"},
            {"2 100 0 0 0 0 0 0 -9999 -9999 100 0 2\n", 2000, kIdCasella + 1 + 10, "0.00 -> level 10"},
            {"3 68 0 0 0 0 0 0 -9999 -9999 100 0 3\n", 2000, kIdCasella + 1 + 4, "-0.32 -> level 4 (-0.30)"},
            {"4 150 0 0 0 0 0 0 -9999 -9999\n", 3600, kIdCasella + 4 * kCasellaPerStato + 1 + 20, "old reader (10 numbers): 101 kPa -> 0.49 -> level 20 (0.50), rev dots at step 4 of 16"},
            {"5 300 0 0 0 0 0 0 -9999 -9999 100 0 5\n", 4600, kIdCasella + (kCasellaStati - 1) * kCasellaPerStato + 1 + 40, "2.00 -> top level 40, shift now"},
            {"6 300 0 0 0 0 0 0 -9999 -9999 100 2 6\n", 900, kIdCasella, "reader stopped (engine off): no data"},
            {"7 120 0 0 0 0 0 0 -9999 -9999 100 0 7", 900, kIdCasella, "line without its end: skipped"},
        };
        for (u32 i = 0; i < sizeof(p) / sizeof(p[0]); ++i) {
            if (p[i].riga) { void* f = fopen(kFileDme, "w"); if (f) { fprintf(f, "%s", p[i].riga); fclose(f); } } else unlink(kFileDme);
            char b[40]; snprintf(b, sizeof(b), "{\"RPMSpeed\":%d}", p[i].giri); cds(C_GIRI, b);
            avanti(600);
            bool giusto = g_casellaId == p[i].atteso && dueGiuste(p[i].atteso);
            if (!giusto) ok = false;
            printf("   tile %u: frame %u, wanted %u (%s) %s\n", i, g_casellaId, p[i].atteso, p[i].cosa, giusto ? "ok" : "WRONG");
        }
        { void* f = fopen(kFileDme, "w"); if (f) { fprintf(f, "8 180 0 0 0 0 0 0 -9999 -9999 100 0 8\n"); fclose(f); } }
        avanti(600);
        u32 prima = g_casellaId;
        avanti(7000);                                      // the same count for more than 6 s: no data
        bool vecchio = prima == kIdCasella + 1 + 26 && g_casellaId == kIdCasella;
        if (!vecchio) ok = false;
        printf("   tile: 0.80 bar -> frame %u, after 7 s without a new line -> %u (wanted %u then %u) %s\n", prima, g_casellaId, kIdCasella + 1 + 26, kIdCasella, vecchio ? "ok" : "WRONG");
        unlink(kFileDme);
        // nothing changes -> nothing is sent
        u32 t0 = bmw::g_tabelle;
        avanti(20000);
        bool fermo = bmw::g_tabelle == t0;
        if (!fermo) ok = false;
        printf("   tile: 20 s with the same values -> %u tables sent (wanted 0) %s\n", bmw::g_tabelle - t0, fermo ? "ok" : "WRONG");
        // fixed-rate test
        static const int ritmi[3] = {2, 5, 10};
        for (int r = 0; r < 3; ++r) {
            { void* f = fopen(kFileRitmo, "w"); if (f) { fprintf(f, "%d\n", ritmi[r]); fclose(f); } }
            avanti(6000);                                  // the file is checked every 5 s
            t0 = bmw::g_tabelle;
            avanti(10000);
            u32 n = bmw::g_tabelle - t0;
            bool g = n >= (u32)ritmi[r] * 10 - 2 && n <= (u32)ritmi[r] * 10 + 2 && bmw::g_tabId >= kIdCasella && bmw::g_tabId < kIdCasella + kCasellaQuante;
            if (!g) ok = false;
            printf("   tile: rate %d a second -> %u tables in 10 s, last frame %u %s\n", ritmi[r], n, bmw::g_tabId, g ? "ok" : "WRONG");
        }
        // 0.9.3: fast rates, the loop asked more often; the full turns stay 10 a second
        static const int veloci[7] = {20, 25, 50, 100, 200, 500, 1000};
        for (int r = 0; r < 7; ++r) {
            { void* f = fopen(kFileRitmo, "w"); if (f) { fprintf(f, "%d\n", veloci[r]); fclose(f); } }
            avantiVero(6000);
            t0 = bmw::g_tabelle; u32 pieni0 = g_tick;
            avantiVero(10000);
            u32 n = bmw::g_tabelle - t0, pieni = g_tick - pieni0;
            bool g = n >= (u32)veloci[r] * 10 - 10 && n <= (u32)veloci[r] * 10 + 10 && pieni >= (veloci[r] == 25 ? 82u : 98u) && pieni <= 102;
            if (!g) ok = false;
            printf("   tile: fast rate %d a second -> %u tables in 10 s, %u full turns (wanted 100, 83 at 25) %s\n", veloci[r], n, pieni, g ? "ok" : "WRONG");
        }
        avantiVero(400000);                                // the fast rate ends by itself
        bool scaduto = g_ritmo == 0 && g_ritmoScaduto && bmw::g_attesaPost == kTickMs;
        if (!scaduto) ok = false;
        t0 = bmw::g_tabelle;
        avantiVero(20000);
        bool zitto = bmw::g_tabelle - t0 <= 1;
        if (!zitto) ok = false;
        printf("   tile: fast rate after 400 s -> rate %d, loop asked every %u ms, %u tables in the next 20 s %s\n", g_ritmo, bmw::g_attesaPost, bmw::g_tabelle - t0, scaduto && zitto ? "ok" : "WRONG");
        unlink(kFileRitmo);
        avanti(6000);
        // 0.9.2: test files of revs and boost, fixed values: every pair gives its frame
        {
            static const int turbi[5] = {-30, 0, 70, 120, 140}, giri[3] = {900, 3600, 4600};
            for (int g = 0; g < 3; ++g) for (int t = 0; t < 5; ++t) {
                { void* f = fopen(kFileProvaGiri, "w"); if (f) { fprintf(f, "%d\n", giri[g]); fclose(f); } }
                { void* f = fopen(kFileProvaTurbo, "w"); if (f) { fprintf(f, "%d\n", turbi[t]); fclose(f); } }
                avanti(6000);
                static const u32 statoAtteso[3] = {0, 4, kCasellaStati - 1};      // 900: off; 3600: step 4 of 16; 4600: shift
                u32 atteso = kIdCasella + statoAtteso[g] * kCasellaPerStato + 1 + (u32)((turbi[t] + 52) / 5);
                bool giusto = g_casellaId == atteso && dueGiuste(atteso);
                if (!giusto) ok = false;
                printf("   pair: boost %4d revs %4d -> frame %u, wanted %u %s\n", turbi[t], giri[g], g_casellaId, atteso, giusto ? "ok" : "WRONG");
            }
        }
        // 0.9.6: the rev row moves one cell at a time (diesel: 3000 + 125 a cell, shift at 4000)
        {
            static const int g[] = {3374, 3375, 3500, 3516, 3657, 3797, 3938, 4079, 4219, 4360, 4499, 4500, 5000};
            static const u32 st[] = {0, 1, 2, 3, 5, 7, 9, 11, 13, 15, 16, kCasellaStati - 1, kCasellaStati - 1};
            unlink(kFileProvaTurbo);
            for (u32 i = 0; i < sizeof(g) / sizeof(g[0]); ++i) {
                { void* f = fopen(kFileProvaGiri, "w"); if (f) { fprintf(f, "%d\n", g[i]); fclose(f); } }
                avanti(6000);
                bool giusto = g_casellaId == kIdCasella + st[i] * kCasellaPerStato;
                if (!giusto) ok = false;
                printf("   revs %4d -> rev state %u, wanted %u %s\n", g[i], (g_casellaId - kIdCasella) / kCasellaPerStato, st[i], giusto ? "ok" : "WRONG");
            }
        }
        // sweeps with their own periods: tables sent in 30 s, by cause (these numbers go in the request to the emulator)
        {
            struct { const char* giri; const char* turbo; } c[] = {
                {"900", "-50 150 4100"}, {"2500 4500 1000", "70"}, {"2500 4500 700", "-50 150 3100"}, {"1500 4200 5000", "0 140 6100"},
                {"2990 3010 200", "100"}, {"900", "95 105 400"},
            };
            for (u32 i = 0; i < sizeof(c) / sizeof(c[0]); ++i) {
                unlink(kFileProvaGiri); unlink(kFileProvaTurbo);
                avanti(6000);
                { void* f = fopen(kFileProvaGiri, "w"); if (f) { fprintf(f, "%s\n", c[i].giri); fclose(f); } }
                { void* f = fopen(kFileProvaTurbo, "w"); if (f) { fprintf(f, "%s\n", c[i].turbo); fclose(f); } }
                avanti(6000);
                u32 t0 = bmw::g_tabelle, perLivello = 0, perStato = 0, prima = g_casellaId - kIdCasella;
                static u32 visti[kCasellaQuante]; memset(visti, 0, sizeof(visti));
                for (int k = 0; k < 300; ++k) {            // the plugin's own counters start again at every 30 s line: counted here
                    avanti(100);
                    u32 ora = g_casellaId - kIdCasella;
                    visti[ora] = 1;
                    if (ora % kCasellaPerStato != prima % kCasellaPerStato) ++perLivello;
                    if (ora / kCasellaPerStato != prima / kCasellaPerStato) ++perStato;
                    prima = ora;
                }
                u32 diversi = 0; for (u32 k = 0; k < kCasellaQuante; ++k) diversi += visti[k];
                printf("   sweep: revs \"%s\" boost \"%s\" -> %u tables in 30 s (boost level %u, shift state %u), %u different frames\n",
                       c[i].giri, c[i].turbo, bmw::g_tabelle - t0, perLivello, perStato, diversi);
            }
            // 0.9.6 all-moving stress: both sweeps followed at every 10 ms turn
            { void* f = fopen(kFileProvaGiri, "w"); if (f) { fprintf(f, "2500 4500 700\n"); fclose(f); } }
            { void* f = fopen(kFileProvaTurbo, "w"); if (f) { fprintf(f, "-50 150 1100\n"); fclose(f); } }
            { void* f = fopen(kFileVeloce, "w"); if (f) { fprintf(f, "1\n"); fclose(f); } }
            avantiVero(6000);
            u32 t0 = bmw::g_tabelle, perL = 0, perS = 0, prima = g_casellaId - kIdCasella, n = 0;
            static u32 visti[kCasellaQuante]; memset(visti, 0, sizeof(visti));
            for (int k = 0; k < 3000; ++k) {
                avantiVero(10);
                u32 ora = g_casellaId - kIdCasella; visti[ora] = 1;
                if (ora % kCasellaPerStato != prima % kCasellaPerStato) ++perL;
                if (ora / kCasellaPerStato != prima / kCasellaPerStato) ++perS;
                prima = ora;
            }
            for (u32 k = 0; k < kCasellaQuante; ++k) n += visti[k];
            printf("   STRESS all moving (revs 2500 4500 700, boost -50 150 1100, 10 ms loop): %u tables in 30 s (boost level %u, rev state %u), %u different frames\n",
                   bmw::g_tabelle - t0, perL, perS, n);
            avantiVero(400000);
            bool fermo = !g_veloce && bmw::g_attesaPost == kTickMs;
            if (!fermo) ok = false;
            printf("   STRESS all moving after 400 s: on %d, loop asked every %u ms %s\n", (int)g_veloce, bmw::g_attesaPost, fermo ? "ok" : "WRONG");
            unlink(kFileVeloce); unlink(kFileProvaGiri); unlink(kFileProvaTurbo);
            avanti(6000);
            // 0.9.7 random paths, normal loop and 10 ms loop
            for (int veloce = 0; veloce < 2; ++veloce) {
                { void* f = fopen(kFileCaso, "w"); if (f) { fprintf(f, "1\n"); fclose(f); } }
                if (veloce) { void* f = fopen(kFileVeloce, "w"); if (f) { fprintf(f, "1\n"); fclose(f); } }
                avantiVero(6000);
                u32 t0 = bmw::g_tabelle, perL = 0, perS = 0, prima = g_casellaId - kIdCasella, n = 0;
                static u32 visti[kCasellaQuante]; memset(visti, 0, sizeof(visti));
                for (int k = 0; k < (veloce ? 3000 : 300); ++k) {
                    avantiVero(veloce ? 10 : 100);
                    u32 ora = g_casellaId - kIdCasella; visti[ora] = 1;
                    if (ora % kCasellaPerStato != prima % kCasellaPerStato) ++perL;
                    if (ora / kCasellaPerStato != prima / kCasellaPerStato) ++perS;
                    prima = ora;
                }
                for (u32 k = 0; k < kCasellaQuante; ++k) n += visti[k];
                printf("   RANDOM %s: %u tables in 30 s (boost level %u, rev state %u), %u different frames\n", veloce ? "with .fast (10 ms loop)" : "normal loop", bmw::g_tabelle - t0, perL, perS, n);
                unlink(kFileCaso); unlink(kFileVeloce);
                avanti(6000);
            }
        }
        bool tornato = g_ritmo == 0 && g_casellaId == kIdCasella;
        if (!tornato) ok = false;
        // 0.9.6 (17:00): the full scale follows the highest boost measured and is kept in flash
        {
            unlink(kFileScalaProva); unlink(kFileProvaGiri); unlink(kFileProvaTurbo); unlink(kFileScala);
            avanti(6000);
            struct { const char* riga; u32 atteso; const char* cosa; } q[] = {
                {"21 180 0 0 0 0 0 0 -9999 -9999 100 0 21\n", kIdCasella + kScalaPrimo[0] + 1 + 26, "0.80 -> scale 1.5, level 26"},
                {"22 265 0 0 0 0 0 0 -9999 -9999 100 0 22\n", kIdCasella + kScalaPrimo[1] + 1 + 34, "1.65 -> scale 2.0, level 34"},
                {"23 180 0 0 0 0 0 0 -9999 -9999 100 0 23\n", kIdCasella + kScalaPrimo[1] + 1 + 21, "0.80 again -> stays on 2.0, level 21"},
                {"24 320 0 0 0 0 0 0 -9999 -9999 100 0 24\n", kIdCasella + kScalaPrimo[2] + 1 + 43, "2.20 -> scale 2.5, level 43"},
                {"25 400 0 0 0 0 0 0 -9999 -9999 100 0 25\n", kIdCasella + kScalaPrimo[3] + 1 + 56, "3.00 -> scale 3.0, top level 56"},
            };
            for (u32 i = 0; i < sizeof(q) / sizeof(q[0]); ++i) {
                { void* f = fopen(kFileDme, "w"); if (f) { fprintf(f, "%s", q[i].riga); fclose(f); } }
                avanti(3000);
                bool giusto = g_casellaId == q[i].atteso;
                if (!giusto) ok = false;
                printf("   scale: frame %u, wanted %u (%s) %s\n", g_casellaId, q[i].atteso, q[i].cosa, giusto ? "ok" : "WRONG");
            }
            int w[1] = {0};
            bool tenuta = leggiNumeri(kFileScala, w, 1) == 1 && w[0] == 300;
            if (!tenuta) ok = false;
            printf("   scale kept in %s: %d (wanted 300) %s\n", kFileScala, w[0], tenuta ? "ok" : "WRONG");
            unlink(kFileDme); unlink(kFileScala);
            avanti(8000);
        }
        printf("== tile: %s (after the rate test: rate %d, frame %u; model %u, %u text cells, %u cells freed)\n", ok ? "OK" : "WRONG", g_ritmo, g_casellaId,
               bmw::g_tabModello, bmw::g_tabTesti, bmw::g_celleLibere);
    }
    // 0.9.10: the boost of the reader glides; the engine file for the launcher of the reader
    {
        bool ok = true;
        { void* f = fopen(kFileScalaProva, "w"); if (f) { fprintf(f, "150\n"); fclose(f); } }
        avanti(6000);
        cds(C_GIRI, "{\"RPMSpeed\":2000}");
        unlink(kFileProvaGiri); unlink(kFileProvaTurbo);
        int conta = 100;
        // steady at 0.00 bar, then ONE reading at 1.20 bar: the dial goes there in steps, not in one jump
        { void* f = fopen(kFileDme, "w"); if (f) { fprintf(f, "%d 100 0 0 0 0 0 0 -9999 -9999 100 0 %d\n", conta, conta); fclose(f); } ++conta; }
        avanti(1500);
        const u32 base = g_casellaId;
        { void* f = fopen(kFileDme, "w"); if (f) { fprintf(f, "%d 220 0 0 0 0 0 0 -9999 -9999 100 0 %d\n", conta, conta); fclose(f); } ++conta; }
        u32 passi[12], np = 0, distinti = 0, ultimo = base;
        for (int t = 0; t < 12; ++t) { avanti(100); passi[np++] = g_casellaId; if (g_casellaId != ultimo) { ++distinti; ultimo = g_casellaId; } }
        const u32 fine = kIdCasella + 7 * kCasellaPerStato * 0 + 1 + 34;     // 1.20 bar on the 1.5 scale = level 34 (rev row: 2000 rpm, state 0)
        bool scorre = distinti >= 3 && passi[np - 1] == fine && passi[0] != fine;
        if (!scorre) ok = false;
        printf("   glide: 0.00 -> 1.20 bar in one reading: frames every 100 ms");
        for (u32 i = 0; i < np; ++i) printf(" %u", passi[i] - kIdCasella - 1);
        printf(" (levels; %u different, last %u wanted %u) %s\n", distinti, passi[np - 1] - kIdCasella - 1, fine - kIdCasella - 1, scorre ? "ok" : "WRONG");
        // a ramp of the reader at 5 readings a second, 0.00 -> 1.40 bar in 1.4 s: the level changes at (almost) every turn
        u32 cambi = 0, salti = 0; ultimo = g_casellaId;
        { void* f = fopen(kFileDme, "w"); if (f) { fprintf(f, "%d 100 0 0 0 0 0 0 -9999 -9999 100 0 %d\n", conta, conta); fclose(f); } ++conta; }
        avanti(2000); ultimo = g_casellaId;
        for (int r = 1; r <= 7; ++r) {
            { void* f = fopen(kFileDme, "w"); if (f) { fprintf(f, "%d %d 0 0 0 0 0 0 -9999 -9999 100 0 %d\n", conta, 100 + r * 20, conta); fclose(f); } ++conta; }
            for (int t = 0; t < 2; ++t) {
                avanti(100);
                if (g_casellaId != ultimo) { ++cambi; if (g_casellaId > ultimo + 3) ++salti; ultimo = g_casellaId; }
            }
        }
        bool rampa = cambi >= 12 && salti == 0;
        if (!rampa) ok = false;
        printf("   glide: ramp 0.00 -> 1.40 bar, 5 readings a second: %u changes of the dial in 14 turns, %u jumps over 3 levels %s\n", cambi, salti, rampa ? "ok" : "WRONG");
        // 0.9.11: dme-most 2.0.1, a reading every 100 ms, 0.00 -> 1.40 bar in 1.4 s: the dial changes at every turn and
        // is at most 1 level behind the reading of that turn
        {
            u32 cambi10 = 0, dietro = 0, ult = 0;
            { void* f = fopen(kFileDme, "w"); if (f) { fprintf(f, "%d 100 0 0 0 0 0 0 -9999 -9999 100 0 %d\n", conta, conta); fclose(f); } ++conta; }
            avanti(2000); ult = g_casellaId;
            for (int r = 1; r <= 14; ++r) {
                { void* f = fopen(kFileDme, "w"); if (f) { fprintf(f, "%d %d 0 0 0 0 0 0 -9999 -9999 100 0 %d\n", conta, 100 + r * 10, conta); fclose(f); } ++conta; }
                avanti(100);
                if (g_casellaId != ult) { ++cambi10; ult = g_casellaId; }
                const int voluto = (int)kIdCasella + 1 + (r * 10 * 100 / 150 + 0);   // not used for the check, only printed
                (void)voluto;
            }
            avanti(100);
            const u32 fine = g_casellaId;
            avanti(300);
            dietro = g_casellaId > fine ? g_casellaId - fine : fine - g_casellaId;
            bool ok10 = cambi10 >= 12 && dietro <= 1;
            if (!ok10) ok = false;
            printf("   glide 0.9.11: ramp at 10 readings a second: %u changes of the dial in 14 turns, %u level(s) behind one turn after the last reading %s\n", cambi10, dietro, ok10 ? "ok" : "WRONG");
        }
        // reader gone: no data at once (no glide down to nothing)
        unlink(kFileDme);
        avanti(7000);
        bool spento = g_casellaId == kIdCasella;
        if (!spento) ok = false;
        printf("   glide: reader gone -> frame %u (wanted %u) %s\n", g_casellaId, kIdCasella, spento ? "ok" : "WRONG");
        // engine file: "<count> <rpm> <test>" once a second
        int e1[3] = {0, 0, 0}, e2[3] = {0, 0, 0};
        cds(C_GIRI, "{\"RPMSpeed\":1850}");
        avanti(1000);
        int n1 = leggiNumeri(kFileMotoreVivo, e1, 3);
        avanti(3000);
        int n2 = leggiNumeri(kFileMotoreVivo, e2, 3);
        bool vivo = n1 == 3 && n2 == 3 && e2[0] - e1[0] == 3 && e2[1] == 1850 && e2[2] == 0;
        if (!vivo) ok = false;
        printf("   engine file: \"%d %d %d\" then after 3 s \"%d %d %d\" (count +3, 1850 rpm, test 0) %s\n", e1[0], e1[1], e1[2], e2[0], e2[1], e2[2], vivo ? "ok" : "WRONG");
        { void* f = fopen(kFileProvaGiri, "w"); if (f) { fprintf(f, "3200\n"); fclose(f); } }
        avanti(6000);
        n2 = leggiNumeri(kFileMotoreVivo, e2, 3);
        bool prova = n2 == 3 && e2[1] == 3200 && e2[2] == 1;
        if (!prova) ok = false;
        printf("   engine file with the TEST revs file: \"%d %d %d\" (test 1) %s\n", e2[0], e2[1], e2[2], prova ? "ok" : "WRONG");
        unlink(kFileProvaGiri);
        cds(C_GIRI, "{\"RPMSpeed\":0}");
        avanti(6000);
        n2 = leggiNumeri(kFileMotoreVivo, e2, 3);
        bool zero = n2 == 3 && e2[1] == 0 && e2[2] == 0;
        if (!zero) ok = false;
        printf("   engine file, engine off: \"%d %d %d\" %s\n", e2[0], e2[1], e2[2], zero ? "ok" : "WRONG");
        unlink(kFileScalaProva); unlink(kFileScala);
        printf("== 0.9.10/0.9.11 glide and engine file: %s\n", ok ? "OK" : "WRONG");
    }
    printf("== totals: pictures %u ids %u moves %u texts %u\n", bmw::g_nImg, bmw::g_nId, bmw::g_nProp, bmw::g_nTesti);
    return 0;
}
