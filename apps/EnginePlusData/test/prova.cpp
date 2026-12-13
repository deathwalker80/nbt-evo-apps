// PC test of engine_plus_data.cpp (EnginePlusData 0.1.10): the CDS callback, the loop and the file read by Engine Plus.
// The test of PlusTileData 0.7 (idrive-plus-tile src/prova/prova_dati.cpp) with the properties and rounds of EnginePlusData.
// sh apps/EnginePlusData/test/prova.sh
#include "../engine_plus_data.cpp"
extern "C" int printf(const char*, ...);
extern "C" char* strdup(const char*);
extern "C" char* strstr(const char*, const char*);
extern "C" int strcmp(const char*, const char*);
extern "C" int strncmp(const char*, const char*, unsigned long);
extern "C" int mkdir(const char*, unsigned);
extern "C" int system(const char*);
extern "C" unsigned long fread(void*, unsigned long, unsigned long, void*);
extern "C" void bsCrea(void* self, const char* s) __asm__("_ZN3bmw11BasicStringIcEC1EPKc");
extern "C" void bsCrea(void* self, const char* s) { *(char**)self = strdup(s); }
extern "C" void bsCopia(void* self, const void* altra) __asm__("_ZN3bmw11BasicStringIcEC1ERKS1_");
extern "C" void bsCopia(void* self, const void* altra) { *(char**)self = strdup(*(char* const*)altra); }
extern "C" void bsDistruggi(void* self) __asm__("_ZN3bmw11BasicStringIcED1Ev");
extern "C" void bsDistruggi(void* self) { free(*(char**)self); }
extern "C" void bsLargoCrea(void* self, const unsigned short* s) __asm__("_ZN3bmw11BasicStringItEC1EPKt");
extern "C" void bsLargoCrea(void* self, const unsigned short* s) {
    unsigned n = 0; while (s[n]) ++n;
    unsigned short* q = (unsigned short*)malloc((n + 1) * 2); memcpy(q, s, (n + 1) * 2); *(unsigned short**)self = q;
}
extern "C" void bsLargoDistruggi(void* self) __asm__("_ZN3bmw11BasicStringItED1Ev");
extern "C" void bsLargoDistruggi(void* self) { free(*(unsigned short**)self); }

// stubs of the framework
namespace bmw {
int g_registrate = 0; DelegatoCds g_delegati[16]; char g_nomi[16][64];
void finto_distruttore(void*) {}
void* g_vtFinta[40];
PluginApp::PluginApp(IDispatcher&, BasicString<char>, u32, u32, RHMIInterfaceVersion, const Bundle&, const Bundle&) {
    for (int i = 0; i < 40; ++i) g_vtFinta[i] = (void*)&finto_distruttore;
    *(void***)this = g_vtFinta + 2;
}
void PluginApp::post(Runnable*, u32) {}
void PluginApp::cdsAddPropertyChangedEventHandler(BasicString<char>& p, u32, const DelegatoCds& d) { snprintf(g_nomi[g_registrate], 64, "%s", p.raw()); g_delegati[g_registrate++] = d; }
bool PluginApp::onInit() { return true; }
void PluginApp::onFinalize() {}
}

int g_falliti = 0;
#define FALLITO(m) do { printf("FALLITO: %s\n", m); ++g_falliti; } while (0)

void manda(int k, const char* json) {
    u16 w[300]; u32 n = 0; while (json[n] && n < 299) { w[n] = (u16)(unsigned char)json[n]; ++n; } w[n] = 0;
    bmw::BasicString<u16> s(w);
    bmw::g_delegati[k].funzione(bmw::g_delegati[k].oggetto, s);
}
char* leggi(const char* f) { static char b[8192]; void* x = fopen(f, "r"); if (!x) return 0; unsigned long n = fread(b, 1, sizeof(b) - 1, x); fclose(x); b[n] = 0; return b; }

int main() {
    mkdir("/tmp/engineplus-prova", 0755);
    unlink(kAvvii); unlink(kFileValori); unlink(kLogFlash); unlink(kLogShmem);
    static unsigned long finto[16];
    bmw::PluginApp* app = creaApp(*(bmw::IDispatcher*)finto, "EnginePlusData", *(bmw::Bundle*)finto, *(bmw::Bundle*)finto);
    if (!app) { FALLITO("create"); return 1; }
    appOnInit(app);
    for (int i = 0; i < 7; ++i) giroRun(0);
    if (bmw::g_registrate != 0) FALLITO("registered before 1.6 s");
    giroRun(0);
    printf("registered: %d\n", bmw::g_registrate);
    if (bmw::g_registrate != 12) FALLITO("12 properties registered at round 8 (1.6 s)");
    for (int i = 0; i < 12; ++i) if (strcmp(bmw::g_nomi[i], kNomeProp[i]) != 0) FALLITO("property names and order");
    giroRun(0);
    if (access(kFileValori, 0) == 0) FALLITO("file written with no value");
    manda(8, "{\"temperature\":{\"engine\":47,\"oil\":43}}");
    manda(11, "{\"fuelType\":6,\"numberOfCylinders\":3,\"displacement\":1496}");
    manda(0, "{\"RPMSpeed\":1650}");
    manda(0, "{\"RPMSpeed\":1700}");
    u16 strano[] = { '{', '"', 'a', '"', ':', '"', 0x0a, 0x142, '"', '}', 0 };
    { bmw::BasicString<u16> s(strano); bmw::g_delegati[10].funzione(bmw::g_delegati[10].oggetto, s); }
    giroRun(0);
    char* f = leggi(kFileValori);
    printf("---\n%s---\n", f ? f : "(none)");
    if (!f || strncmp(f, "engineplus-cds 1 ", 17) != 0) FALLITO("header");
    if (!f || !strstr(f, "engine.temperature 1 {\"temperature\":{\"engine\":47,\"oil\":43}}\n")) FALLITO("temperature");
    if (!f || !strstr(f, "engine.RPMSpeed 2 {\"RPMSpeed\":1700}\n")) FALLITO("revs, last value and count");
    if (!f || !strstr(f, "engine.info 1 {\"fuelType\":6,")) FALLITO("engine.info");
    if (!f || !strstr(f, "sensors.battery 1 {\"a\":\"??\"}\n")) FALLITO("control and non-ASCII characters");
    if (!f || !strstr(f, "end 4\n")) FALLITO("end line");
    system("cp /tmp/engineplus-prova/EnginePlus.cds /tmp/engineplus-cds-esempio.txt");   // for the test of Engine Plus
    for (int i = 0; i < 139; ++i) giroRun(0);      // rounds 11..149
    char* a = leggi(kAvvii);
    if (!a || a[0] != '1') FALLITO("start counter still 1 before 30 s");
    giroRun(0);                                         // round 150 = 30 s
    a = leggi(kAvvii);
    if (!a || a[0] != '0') FALLITO("start counter 0 after 30 s");
    distruggiApp(app);
    free(app);
    char* l = leggi(kLogShmem);
    printf("%s", l ? l : "log missing\n");
    // the switch of Engine Plus and three short starts: off
    g_app = 0; g_finito = false;
    { void* x = fopen(kDisable, "w"); fclose(x); }
    if (creaApp(*(bmw::IDispatcher*)finto, "EnginePlusData", *(bmw::Bundle*)finto, *(bmw::Bundle*)finto)) FALLITO("started with engineplus.disable");
    unlink(kDisable);
    { void* x = fopen(kAvvii, "w"); fprintf(x, "3\n"); fclose(x); }
    if (creaApp(*(bmw::IDispatcher*)finto, "EnginePlusData", *(bmw::Bundle*)finto, *(bmw::Bundle*)finto)) FALLITO("started after 3 short starts");
    unlink(kAvvii);
    printf(g_falliti ? "\n%d WRONG\n" : "\nALL OK\n", g_falliti);
    return g_falliti ? 1 : 0;
}
