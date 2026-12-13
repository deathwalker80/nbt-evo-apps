// MINI Engine Plus on the PC (Linux x86) with a fake HMI framework: values in, and the state of the screen out
// (picture of every model, the tile PNG), written to test/out/<name>.txt; preview.py draws it as the HMI would.
// Usage: sh apps/EnginePlus/test/host.sh
#include "../engine_plus.cpp"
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
extern "C" int fread(void*, u32, u32, void*);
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
u32 g_idDi[kMaxId];              // model -> picture id of EnginePlus_ALL_Images.zip (0 = none)
u32 g_imgDi[kMaxId];             // model -> number of the picture file sent (0 = none)
int g_x[kMaxId], g_y[kMaxId];    // component -> position set (-1000000 = as in the XML)
u32 g_nImg = 0, g_nId = 0, g_nProp = 0, g_nTesti = 0;
const char* g_dirOut = "test/out";

void PluginApp::updateModel(u32, const char*) { ++g_nTesti; }
bool g_spunte[200];
void PluginApp::updateModel(u32 id, bool v) { if (id < 200) g_spunte[id] = v; }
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
u32 g_ritardoUpd = 0;      // 0.1.9: ms each picture update takes (a page that the HMI is drawing)
void PluginApp::updateModel(u32 id, const ImageID& im) {
    g_finto += g_ritardoUpd;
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
u32 g_tabId1 = 0, g_tabPng = 0;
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
        if (copia->type() == 0x37 && c == 0) {
            const unsigned char* im = (const unsigned char*)copia + sizeof(void*);
            unsigned char* dati; u32 nd;
            memcpy(&dati, im, sizeof(dati)); memcpy(&nd, im + 8, 4);
            ++g_nImg; g_tabPng = g_nImg;
            char path[160];
            snprintf(path, sizeof(path), "%s/img_%u.png", g_dirOut, g_nImg);
            void* f = fopen(path, "wb");
            if (f) { fwrite(dati, 1, nd, f); fclose(f); }
        }
        else if (copia->type() == 0x2b && c == 0) memcpy(&g_tabId, (const unsigned char*)copia + sizeof(void*), 4);
        else if (copia->type() == 0x2b && c == 1) memcpy(&g_tabId1, (const unsigned char*)copia + sizeof(void*), 4);
        else if (copia->type() == 0x22) ++g_tabTesti;
        else printf("  table: column %u type %d (unexpected)\n", c, copia->type());
        delete copia;
    }
}
bool PluginApp::onInit() { return true; }
void PluginApp::addHandler(u32 id, const DelegatoAzione& d) { printf("  addHandler(%u)\n", id); (void)d; }
DelegatoAzione g_visDel[3], g_visMenuDel, g_visSpunteDel;
int g_visNulli = 0, g_visRegistrati = 0;
void PluginApp::addHandler(u32 id, u32 kind, const DelegatoAzione& d) {
    printf("  addHandler(state %u, kind %u, object %lu)\n", id, kind, (unsigned long)d.oggetto);
    if (kind != 11) return;
    ++g_visRegistrati;
    if (!d.oggetto) ++g_visNulli;     // 0.1.6 bug: the HMI never calls a delegate with a null object
    if (id >= 110 && id <= 112) g_visDel[id - 110] = d;
    if (id == 100) g_visMenuDel = d;
    if (id == 113) g_visSpunteDel = d;
}
void Parcel::readBool(bool& v) const { v = m_storage[0] == 'b' && m_storage[1]; }
void PluginApp::onFinalize() {}
DelegatoCds g_cds[32]; u32 g_nCds = 0;
void PluginApp::cdsAddPropertyChangedEventHandler(BasicString<char>&, u32, const DelegatoCds& d) { g_cds[g_nCds++] = d; }
}

// 0.1.10: as EnginePlusData, the value goes into /dev/shmem/EnginePlus.cds (whole file, the plugin reads it every 200 ms)
char g_cdsVal[kNumProprieta][kMaxValore]; u32 g_cdsConta[kNumProprieta]; u32 g_cdsSec = 0; bool g_cdsFermo = false;
void scriviCds() {
    void* f = fopen(kFileCds, "w");
    if (!g_cdsFermo) ++g_cdsSec;
    fprintf(f, "engineplus-cds 1 %u\n", g_cdsSec);
    u32 r = 0;
    for (u32 k = 0; k < kNumProprieta; ++k) if (g_cdsConta[k]) { fprintf(f, "%s %u %s\n", kProprieta[k], g_cdsConta[k], g_cdsVal[k]); ++r; }
    fprintf(f, "end %u\n", r);
    fclose(f);
}
void cds(u32 i, const char* json) {
    snprintf(g_cdsVal[i], kMaxValore, "%s", json);
    ++g_cdsConta[i];
    scriviCds();
}
void avanti(u32 ms) { for (u32 t = 0; t < ms; t += kTickMs) { g_finto += kTickMs; giroRun(0); } }
void scegliMenuSenzaNotifica(int i) { static char finto[64]; sceltaMenu((void*)(unsigned long)(kAzioneScelta0 + i), *(const bmw::Parcel*)finto); }
// 0.1.6: as the HMI, the chosen page comes on screen (VISIBLE true) and the others go off (VISIBLE false)
void visibile(int p, bool v) {
    static unsigned char par[128];
    new (par) bmw::Parcel(v);
    bmw::g_visDel[p].funzione(bmw::g_visDel[p].oggetto, *(const bmw::Parcel*)par);
}
void scegliMenu(int i) {
    scegliMenuSenzaNotifica(i);
    for (int p = 0; p < 3; ++p) if (p != i) visibile(p, false);
    if (i < 3) visibile(i, true);
}
void spunta(int i) { static char finto[64]; cambiaSpunta((void*)(unsigned long)(kAzioneSpunta0 + i), *(const bmw::Parcel*)finto); }

void fotografa(const char* nome) {
    char path[160];
    snprintf(path, sizeof(path), "%s/%s.txt", bmw::g_dirOut, nome);
    void* f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "page %d\ntheme %d\nfuel %d\n", g_pagina, g_tema, g_carburante);
    for (u32 m = 0; m < bmw::kMaxId; ++m) {
        if (bmw::g_imgDi[m]) fprintf(f, "img %u %s/img_%u.png\n", m, bmw::g_dirOut, bmw::g_imgDi[m]);
        if (bmw::g_idDi[m]) fprintf(f, "id %u %u\n", m, bmw::g_idDi[m]);
        if (bmw::g_x[m] != -1000000) fprintf(f, "x %u %d\n", m, bmw::g_x[m]);
        if (bmw::g_y[m] != -1000000) fprintf(f, "y %u %d\n", m, bmw::g_y[m]);
    }
    if (bmw::g_tabPng) fprintf(f, "tile %s/img_%u.png\n", bmw::g_dirOut, bmw::g_tabPng);
    fprintf(f, "tilecells");
    for (u32 k = 0; k < g_nTile; ++k) fprintf(f, " %d", g_tile[k]);
    fprintf(f, "\nchecks");
    for (u32 i = 0; i < V_N; ++i) fprintf(f, " %d", (int)bmw::g_spunte[kModSpunta0 + i]);
    fprintf(f, "\n");
    fclose(f);
    printf("== %s: pictures %u ids %u moves %u tables %u\n", nome, bmw::g_nImg, bmw::g_nId, bmw::g_nProp, bmw::g_tabelle);
}

void dme(int conta, int boostAbs, int rail, int scarico, int aria10, int filtro, int volt10, int rigen) {
    void* f = fopen(kFileDme, "w");
    // count boost rail exhaust air filter volts regen anticipo lambda ambient state readings
    fprintf(f, "%d %d %d %d %d %d %d %d 0 0 101 0 %d\n", conta, boostAbs, rail, scarico, aria10, filtro, volt10, rigen, conta);
    fclose(f);
}
void temp(int acqua, int olio) { char b[96]; snprintf(b, sizeof(b), "{\"temperature\":{\"engine\":%d,\"oil\":%d}}", acqua, olio); cds(C_TEMP, b); }
void modo(int m) { char b[48]; snprintf(b, sizeof(b), "{\"mode\":%d}", m); cds(C_MODO, b); }
void carburante(int t) { char b[96]; snprintf(b, sizeof(b), "{\"fuelType\":%d,\"numberOfCylinders\":3}", t); cds(C_INFO, b); }

int g_conta = 1;
void scatto(const char* nome, u32 ms) { avanti(ms); fotografa(nome); }

int main() {
    for (u32 m = 0; m < bmw::kMaxId; ++m) bmw::g_x[m] = bmw::g_y[m] = -1000000;
    static unsigned char mem[0x200];
    g_app = (bmw::PluginApp*)mem;
    {
        unlink(kAvvii); unlink(kAvviiFlash);
        int n = 0, e[6], k = 0;
        e[k++] = contaAvvio(&n) && n == 1;
        e[k++] = contaAvvio(&n) && n == 2;
        e[k++] = contaAvvio(&n) && n == 3;
        e[k++] = !contaAvvio(&n);
        unlink(kAvvii);
        e[k++] = !contaAvvio(&n);
        int zero = 0;
        scriviNumeri(kAvvii, &zero, 1); scriviNumeri(kAvviiFlash, &zero, 1);
        e[k++] = contaAvvio(&n) && n == 1;
        scriviNumeri(kAvvii, &zero, 1); scriviNumeri(kAvviiFlash, &zero, 1);
        bool ok = true; for (int i = 0; i < k; ++i) if (!e[i]) ok = false;
        printf("== start count: %s\n", ok ? "OK" : "WRONG");
    }
    appOnInit(g_app);
    avanti(2000);
    {   // 0.1.10: no CDS registration; no file for 15 s -> one line in the log
        bool ok = bmw::g_nCds == 0 && !g_cdsBuono;
        avanti(12000); bool prima = g_cdsDettoManca; avanti(1400);   // 2 s + 12 s = 14 s, + 1.4 s = 15.4 s
        printf("== CDS: registered %u (0 expected), file missing said after 15 s only: %s\n", bmw::g_nCds, ok && !prima && g_cdsDettoManca ? "OK" : "WRONG");
    }
    {   // 0.1.10: a file cut in the middle or with a wrong "end" count is refused, the whole one taken
        void* f = fopen(kFileCds, "w"); fprintf(f, "engineplus-cds 1 3\nengine.temperature 1000 {\"temperature\":{\"engine\":50,\"o"); fclose(f);
        avanti(400); bool a = !g_cdsBuono && g_cdsScartati > 0 && g_auto.haTemp == false;
        f = fopen(kFileCds, "w"); fprintf(f, "engineplus-cds 1 3\nengine.temperature 1000 {\"temperature\":{\"engine\":50,\"oil\":51}}\nend 2\n"); fclose(f);
        avanti(400); bool b = !g_cdsBuono && g_auto.haTemp == false;
        f = fopen(kFileCds, "w"); fprintf(f, "engineplus-cds 1 3\nengine.temperature 1000 {\"temperature\":{\"engine\":50,\"oil\":51}}\nend 1\n"); fclose(f);
        avanti(400); bool c = g_cdsBuono && g_auto.haTemp && g_auto.acqua == 50 && g_auto.olio == 51;
        printf("== car values file: cut refused %s, wrong end refused %s, whole taken %s (coolant %d oil %d)\n", a ? "OK" : "WRONG", b ? "OK" : "WRONG", c ? "OK" : "WRONG", g_auto.acqua, g_auto.olio);
        unlink(kFileCds);
    }
    { static char finto[64]; padPremuto(0, *(const bmw::Parcel*)finto); }   // on the PC: the HMI check must refuse it
    fotografa("tile_nodata");

    // diesel, MID: cold, warming, ready, hot
    carburante(6);
    modo(3);
    struct { const char* n; int acqua, olio, scarico, volt, rail, boost, filtro, rigen; } casi[] = {
        {"cold", 21, 24, 95, 143, 310, 108, 4, 0},
        {"warming", 64, 78, 240, 146, 540, 152, 9, 0},
        {"ready", 89, 102, 410, 144, 1180, 215, 18, 0},
        {"hot", 108, 126, 765, 151, 1650, 279, 86, 1},
    };
    for (int tema = 0; tema < 2; ++tema) {
        modo(tema ? 4 : 3);
        for (u32 c = 0; c < 4; ++c) {
            temp(casi[c].acqua, casi[c].olio);
            dme(g_conta++, casi[c].boost, casi[c].rail, casi[c].scarico, 180, casi[c].filtro, casi[c].volt, casi[c].rigen);
            char b[64]; snprintf(b, sizeof(b), "{\"torque\":%d}", 60 + (int)c * 70); cds(C_COPPIA, b);
            snprintf(b, sizeof(b), "{\"RPMSpeed\":%d}", 1200 + (int)c * 700); cds(C_GIRI, b);
            snprintf(b, sizeof(b), "{\"acceleratorPedal\":{\"position\":%d}}", 10 + (int)c * 25); cds(C_GAS, b);
            for (int p = 0; p < 3; ++p) {
                dme(g_conta++, casi[c].boost, casi[c].rail, casi[c].scarico, 180, casi[c].filtro, casi[c].volt, casi[c].rigen);
                scegliMenu(p);
                char nome[64]; snprintf(nome, sizeof(nome), "d_%s_%d_%s", casi[c].n, p, tema ? "sport" : "mid");
                g_tileCambiato = true;
                scatto(nome, 2200);
            }
        }
    }
    // checkboxes: off oil, on filter, on rail (refused: 4 on), off coolant, ... ; the engine state (4) is no checkbox
    modo(3);
    scegliMenu(PAG_TILE);
    spunta(V_OLIO); spunta(V_FILTRO); spunta(V_RAIL); scatto("tile_a", 2200);
    spunta(V_ACQUA); spunta(V_RAIL); scatto("tile_b", 2200);
    spunta(V_SCARICO); spunta(V_BATTERIA); scatto("tile_c", 2200);
    spunta(V_STATO); scatto("tile_d", 2200);
    spunta(V_GAS); spunta(V_ARIA); spunta(V_OLIO); spunta(V_ACQUA); scatto("tile_e", 2200);
    {
        int r[8]; int n = leggiNumeri(kFileTile, r, 8);
        printf("== tile file: %d values:", n); for (int i = 0; i < n; ++i) printf(" %d", r[i]); printf("\n");
    }
    // petrol
    carburante(1);
    for (int tema = 0; tema < 2; ++tema) {
        modo(tema ? 4 : 3);
        temp(86, 97);
        dme(g_conta++, 0, 0, 0, 0, 0, 0, 0);
        for (int p = 0; p < 3; ++p) { scegliMenu(p); char nome[64]; snprintf(nome, sizeof(nome), "b_%d_%s", p, tema ? "sport" : "mid"); scatto(nome, 2200); }
    }
    // reader stops: values become "- -"
    carburante(6); modo(3); scegliMenu(PAG_MOTORE);
    avanti(8000);
    fotografa("d_dmeold_0_mid");
    // cost of a tick with the tile redrawn
    {
        while (g_nTile) spunta(g_tile[0]);
        spunta(V_OLIO); spunta(V_ACQUA); spunta(V_SCARICO); spunta(V_BATTERIA);
        avanti(3000);
        u32 n0 = bmw::g_tabelle;
        for (int i = 0; i < 200; ++i) { temp(80 + i % 20, 90 + i % 30); dme(g_conta++, 150 + i, 800, 300 + i, 150, 20, 144, 0); avanti(100); }
        printf("== 20 s of changing values: %u tile sends (one every 2 s at most expected: <= 11)\n", bmw::g_tabelle - n0);
    }
    // the two values of the approved 4-value preview (enginetile-D-4), to compare
    while (g_nTile) spunta(g_tile[0]);
    spunta(V_OLIO); spunta(V_ACQUA); spunta(V_SCARICO); spunta(V_BATTERIA);
    temp(89, 98); dme(g_conta++, 160, 900, 412, 150, 20, 146, 0); g_tileCambiato = true; scatto("tile_rif_pronto", 2200);
    spunta(V_BATTERIA); spunta(V_FILTRO);
    temp(61, 54); dme(g_conta++, 160, 900, 596, 150, 20, 146, 1); g_tileCambiato = true; scatto("tile_rif_freddo_fap", 2200);
    temp(108, 126); dme(g_conta++, 160, 1650, 765, 150, 20, 152, 0); g_tileCambiato = true; scatto("tile_caldo", 2200);
    // the warm-up arc through the states, and rail 4 digits (small digits)
    while (g_nTile) spunta(g_tile[0]);
    spunta(V_OLIO); spunta(V_RAIL); spunta(V_GAS); spunta(V_ARIA);
    temp(30, 40); dme(g_conta++, 160, 1650, 300, 150, 20, 146, 0); g_tileCambiato = true; scatto("tile_arco_40", 2200);
    temp(70, 81); dme(g_conta++, 160, 1650, 300, 150, 20, 146, 0); g_tileCambiato = true; scatto("tile_arco_81", 2200);
    temp(89, 98); dme(g_conta++, 160, 1650, 300, 150, 20, 146, 1); g_tileCambiato = true; scatto("tile_arco_98_dpf", 2200);
    spunta(V_ARIA); spunta(V_GAS); scatto("tile_due", 2200);
    spunta(V_RAIL); scatto("tile_uno", 2200);
    spunta(V_OLIO); scatto("tile_nessuno", 2200);
    {   // 0.1.6: the pictures of a page only while it is on screen (VISIBLE notification), all of them again when it comes back
        unlink(kFileProva);
        scegliMenu(0); avanti(500);
        // as a fresh start: no notification yet, nothing chosen -> nothing sent for the hidden page
        g_visNota = 0; g_visRiserva = 0; g_sceltaMs = 0; for (int p = 0; p < 3; ++p) g_visPagina[p] = 0;
        u32 h0 = bmw::g_nId; dme(g_conta++, 160, 750, 285, 420, 12, 140, 0); temp(81, 84); avanti(2500); u32 h1 = bmw::g_nId;
        // chosen in the menu but no notification in 2 s -> safety net: pages sent always
        scegliMenuSenzaNotifica(0); avanti(2500);
        bool riserva = g_visRiserva;
        u32 a0 = bmw::g_nId; dme(g_conta++, 180, 900, 300, 500, 10, 140, 0); temp(80, 85); avanti(1500); u32 a1 = bmw::g_nId;
        // a notification comes: safety net off; the page off screen -> nothing sent
        visibile(0, false);
        u32 b0 = bmw::g_nId; dme(g_conta++, 150, 700, 280, 400, 12, 138, 0); temp(70, 75); avanti(1500); u32 b1 = bmw::g_nId;
        bool riservaSpenta = !g_visRiserva;
        // back on screen -> all its pictures again
        visibile(0, true); avanti(300); u32 c1 = bmw::g_nId;
        fotografa("vis-back-on-screen");
        // 0.1.7: the menu on screen with the preview of the Turbo page: Turbo sent, Motore not; tile slower behind our states
        visibile(0, false);
        static unsigned char pm[128]; new (pm) bmw::Parcel(true);
        bmw::g_visMenuDel.funzione(bmw::g_visMenuDel.oggetto, *(const bmw::Parcel*)pm);
        visibile(1, true);
        u32 t0 = bmw::g_nId, tt0 = g_tileInviate;
        for (int i = 0; i < 10; ++i) { dme(g_conta++, 120 + i * 9, 600 + i * 40, 250 + i * 7, 380, 12, 137 + i, 0); temp(60 + i, 62 + i); avanti(1000); }
        u32 t1 = bmw::g_nId, tt1 = g_tileInviate;
        bool soloTurbo = g_visPagina[1] && !g_visPagina[0] && nostroAschermo();
        new (pm) bmw::Parcel(false);
        bmw::g_visMenuDel.funzione(bmw::g_visMenuDel.oggetto, *(const bmw::Parcel*)pm);
        visibile(1, false);
        u32 u0 = g_tileInviate;
        for (int i = 0; i < 10; ++i) { dme(g_conta++, 200 - i * 9, 900 - i * 40, 320 - i * 7, 420, 11, 141 - i, 0); temp(80 - i, 83 - i); avanti(1000); }
        u32 u1 = g_tileInviate;
        printf("== menu with Turbo preview: %s (%u ids in 10 s; tile behind our states %u sends in 10 s, at home %u sends in 10 s; "
               "%d VISIBLE handlers, %d with a null object)\n",
               soloTurbo && t1 > t0 && tt1 - tt0 <= 2 && u1 - u0 >= 4 && bmw::g_visRegistrati == 5 && bmw::g_visNulli == 0 ? "OK" : "WRONG",
               t1 - t0, tt1 - tt0, u1 - u0, bmw::g_visRegistrati, bmw::g_visNulli);
        bool ok = h1 == h0 && riserva && a1 > a0 && riservaSpenta && b1 == b0 && c1 > b1;
        printf("== pages on screen only: %s (start, hidden: %u ids; chosen, no notification -> safety net %d: %u ids; "
               "notification, off screen: safety net %d, %u ids; back on screen: %u ids)\n", ok ? "OK" : "WRONG", h1 - h0,
               (int)riserva, a1 - a0, (int)!riservaSpenta, b1 - b0, c1 - b1);
    }
    {   // 0.1.9: with updates of 30 ms each (HMI busy), at most 40 ms of them per tick: 2 per tick, the rest in the next ticks
        scegliMenu(1); avanti(300);
        bmw::g_ritardoUpd = 30;
        u32 n0 = bmw::g_nId, maxPerTick = 0; g_tickMaxMs = 0;
        dme(g_conta++, 210, 1700, 330, 520, 9, 142, 0); temp(90, 92);
        for (int i = 0; i < 30; ++i) { u32 a = bmw::g_nId; g_finto += kTickMs; giroRun(0); if (bmw::g_nId - a > maxPerTick) maxPerTick = bmw::g_nId - a; }
        u32 n1 = bmw::g_nId; u32 lento = g_tickMaxMs;
        bmw::g_ritardoUpd = 0;
        printf("== time budget: %s (updates of 30 ms: at most %u per tick, slowest tick %u ms, %u updates in 3 s)\n",
               maxPerTick == 2 && lento < 100 && n1 - n0 > 4 ? "OK" : "WRONG", maxPerTick, lento, n1 - n0);
    }
    {   // 0.1.5: the engine file for the reader's launcher, "<count> <rpm> <test>" once a second
        unlink(kFileProva); avanti(1200);
        cds(C_GIRI, "{\"RPMSpeed\":1650}");
        int a[3], z[3], t[3], o[3], e[6], k = 0;
        avanti(1000); int na = leggiNumeri(kFileMotoreVivo, a, 3);
        avanti(1000); int nz = leggiNumeri(kFileMotoreVivo, z, 3);
        e[k++] = na == 3 && nz == 3 && z[0] == a[0] + 1 && a[1] == 1650 && a[2] == 0 && z[1] == 1650 && z[2] == 0;
        void* f = fopen(kFileProva, "w");
        fprintf(f, "90 88 300 146 160 900 150 20 10 0 101 200 2500 1\n"); fclose(f);
        avanti(2200); int nt = leggiNumeri(kFileMotoreVivo, t, 3);
        e[k++] = nt == 3 && t[1] == 2500 && t[2] == 1;
        unlink(kFileProva); cds(C_GIRI, "{\"RPMSpeed\":0}");
        avanti(2200); int no = leggiNumeri(kFileMotoreVivo, o, 3);
        e[k++] = no == 3 && o[1] == 0 && o[2] == 0 && o[0] > t[0];
        bool ok = true; for (int i = 0; i < k; ++i) if (!e[i]) ok = false;
        printf("== engine file: %s (car %d %d %d -> %d %d %d, test %d %d %d, off %d %d %d)\n", ok ? "OK" : "WRONG",
               a[0], a[1], a[2], z[0], z[1], z[2], t[0], t[1], t[2], o[0], o[1], o[2]);
    }
    {   // 0.1.10: same count = value not taken again; EnginePlusData stopped (seconds still for 12 s) said once, then again
        cds(C_TEMP, "{\"temperature\":{\"engine\":77,\"oil\":79}}");
        avanti(400); u32 n0 = g_cdsNuovi; scriviCds(); avanti(400); bool stesso = g_cdsNuovi == n0 && g_auto.olio == 79;
        g_cdsFermo = true; scriviCds(); avanti(11000); bool primaFermo = g_cdsDettoFermo; avanti(1600); bool fermo = g_cdsDettoFermo;
        g_cdsFermo = false; scriviCds(); avanti(400);
        printf("== car values file: same count not taken again %s, stopped after 12 s %s, writing again %s\n", stesso ? "OK" : "WRONG",
               !primaFermo && fermo ? "OK" : "WRONG", !g_cdsDettoFermo ? "OK" : "WRONG");
        // EnginePlusData started again: its seconds go back, the counts start again (here the same count, new value)
        g_cdsSec = 0; snprintf(g_cdsVal[C_TEMP], kMaxValore, "%s", "{\"temperature\":{\"engine\":66,\"oil\":68}}");
        scriviCds(); avanti(400);
        printf("== car values file: EnginePlusData started again, same count taken: %s (oil %d)\n", g_auto.olio == 68 ? "OK" : "WRONG", g_auto.olio);
    }
    {   // 0.1.10: the file written by the PC test of EnginePlusData (apps/EnginePlusData/test/prova.sh), read here
        void* in = fopen("/tmp/engineplus-cds-esempio.txt", "r");
        if (!in) printf("== file of EnginePlusData: SKIPPED (run apps/EnginePlusData/test/prova.sh first)\n");
        else {
            static char b[4096]; u32 n = (u32)fread(b, 1, sizeof(b), in); fclose(in);
            void* out = fopen(kFileCds, "w"); fwrite(b, 1, n, out); fclose(out);
            g_carburante = -1; avanti(400);
            bool ok = g_auto.giri == 1700 && g_auto.acqua == 47 && g_auto.olio == 43 && g_carburante == 6;
            printf("== file of EnginePlusData read by Engine Plus: %s (rpm %d coolant %d oil %d fuel %d)\n", ok ? "OK" : "WRONG",
                   g_auto.giri, g_auto.acqua, g_auto.olio, g_carburante);
        }
    }
    printf("== done\n");
    return 0;
}
