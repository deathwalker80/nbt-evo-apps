// EnginePlusData 0.1.10 - the car values for MINI Engine Plus 0.1.10 on the MINI HMI
//
// Why a second plugin: the press on the Engine Tile opens the MINI Connected menu, and that works only with
// asyncCallbacks "no" (the HMI calls the pad action on its own thread, where IHmiStateManager::requestState is safe).
// With asyncCallbacks "no" the HMI never delivers CDS values (Meteo Tile, emulator F11b, F17; Engine Plus 0.1.5-0.1.9,
// emulator 12-13/12: not one value). With "yes" they arrive. So this plugin, with "yes", no visible menu entry and no
// page that anything opens, registers the CDS properties of Engine Plus and writes their last values to a file in RAM;
// Engine Plus (asyncCallbacks no) reads it. It is PlusTileData 0.7 (Meteo Tile 0.7, in the car 26/11-07/12/2026) with
// the properties, names, files and the 200 ms round of Engine Plus; nothing else changed.
//
// File kFileValori (/dev/shmem/EnginePlus.cds), rewritten at most every 200 ms when a value changed, and every 5 s anyway:
//   engineplus-cds 1 <seconds since the start of this plugin>
//   <property> <number of values received> <last value, the JSON of the CDS in ASCII>
//   ...
//   end <number of property lines>
// A reader takes the file only when the "end" line is there with the right count.
//
// Safeguards (the plugin runs inside HmiMain3D):
//   - /opt/aa/engineplus.disable (the switch of Engine Plus) or /var/opt/engineplus-data.off present -> it does not start
//   - /var/opt/engineplus-data.starts >= 3 -> it does not start (3 starts in a row that did not reach 30 s)
//   - log: /dev/shmem/EnginePlusData.log and /var/opt/engineplus-data.log (started again beyond 100 KB)
//   - no network, no thread of its own, no model, no state: only CDS registrations, a 200 ms loop and one small file
//
// ABI of the RHMI framework (PluginApp, Runnable, vtable, pluginAppInfo) taken from NBT-AAD:
//   Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//   (PolyForm-Noncommercial-1.0.0) - personal, non-commercial use.
// Copyright (c) 2026 DeathWalkeR

#define NOME_PLUGIN "EnginePlusData"
#define VERSIONE_PLUGIN "0.1.10 (PlusTileData 0.7 with the properties of Engine Plus, 200 ms)"

typedef unsigned int  u32;
typedef unsigned short u16;
typedef int ssize_t_q;
typedef long time_t_q;

extern "C" {
void* malloc(u32);
void  free(void*);
void* memset(void*, int, u32);
void* memcpy(void*, const void*, u32);
int   snprintf(char*, u32, const char*, ...);
int   vsnprintf(char*, u32, const char*, __builtin_va_list);
void* fopen(const char*, const char*);
int   fclose(void*);
int   fprintf(void*, const char*, ...);
int   open(const char*, int, ...);
ssize_t_q read(int, void*, u32);
int   close(int);
int   access(const char*, int);
int   unlink(const char*);
time_t_q time(time_t_q*);
void* localtime_r(const time_t_q*, void*);
void* dlsym(void*, const char*);
int   getpid(void);
int   pthread_self(void);
}

inline void* operator new(__SIZE_TYPE__, void* p) { return p; }   // placement new, without <new>

namespace bmw {
class IDispatcher;
class Bundle;
class Runnable;
enum RHMIInterfaceVersion { RHMI_INTERFACE_VERSION_1 = 1 };

template <typename T> class BasicString {
public:
    BasicString(const T* s);                       // _ZN3bmw11BasicStringIcEC1EPKc
    BasicString(const BasicString& other);         // _ZN3bmw11BasicStringIcEC1ERKS1_
    ~BasicString();                                // _ZN3bmw11BasicStringIcED1Ev
    const T* raw() const { return m_data; }
private:
    T* m_data;
};

// Delegate<bool, const BasicString<unsigned short>&>: value of a CDS property as UTF-16 JSON text (NBT-AAD)
struct DelegatoCds { void* oggetto; bool (*funzione)(void* oggetto, const BasicString<u16>& valore); };

const u32 kPluginAppStorage = 0x200;               // as NBT-AAD

class PluginApp {
public:
    PluginApp(IDispatcher& dispatcher, BasicString<char> name, u32 major, u32 minor,
              RHMIInterfaceVersion rhmi, const Bundle& params, const Bundle& config);
    void post(Runnable* runnable, u32 delayMs);                  // run() on the plugin thread after delayMs
    void cdsAddPropertyChangedEventHandler(BasicString<char>& proprieta, u32 id, const DelegatoCds& handler)
        __asm__("_ZN3bmw9PluginApp33cdsAddPropertyChangedEventHandlerERNS_11BasicStringIcEEjRKNS_8DelegateIbRKNS1_ItEEvvvEE");
    bool onInit();
    void onFinalize();
private:
    unsigned char m_storage[kPluginAppStorage];
};
} // namespace bmw

#ifdef PROVA_HOST
#define dlsym(h, n) ((void*)0)          // PC test: glibc has no QNX handle -2
#endif

namespace {

// ---- constants --------------------------------------------------------------------------------------------
#ifdef PROVA_HOST
const char* const kDisable    = "/tmp/engineplus-prova/engineplus.disable";
const char* const kSpento     = "/tmp/engineplus-prova/engineplus-data.off";
const char* const kAvvii      = "/tmp/engineplus-prova/engineplus-data.starts";
const char* const kLogShmem   = "/tmp/engineplus-prova/EnginePlusData.log";
const char* const kLogFlash   = "/tmp/engineplus-prova/engineplus-data.log";
const char* const kFileValori = "/tmp/engineplus-prova/EnginePlus.cds";
#else
const char* const kDisable    = "/opt/aa/engineplus.disable";
const char* const kSpento     = "/var/opt/engineplus-data.off";
const char* const kAvvii      = "/var/opt/engineplus-data.starts";
const char* const kLogShmem   = "/dev/shmem/" NOME_PLUGIN ".log";
const char* const kLogFlash   = "/var/opt/engineplus-data.log";
const char* const kFileValori = "/dev/shmem/EnginePlus.cds";
#endif
const u32 kLogFlashMax  = 100u * 1024u;
const u32 kTickMs       = 200;      // Engine Plus reads the file every 200 ms (PlusTileData: 500)
const u32 kGiriSano     = 150;      // 200 ms rounds = 30 s: then the start counts as good
const u32 kMaxAvvii     = 3;
const u32 kGiroCds      = 8;        // registration 1.6 s after onInit (PlusTileData: 1.5 s; NBT-AAD and Plus Tile 1.5 s)
const u32 kGiriScrittura = 25;      // the file again at least every 5 s, also when nothing changed
const u32 kMaxValore    = 300;      // longest JSON kept, as Engine Plus (engine.info is the longest, about 120 characters)
enum { kSlotOnError = 21, kSlotOnInit = 22, kSlotOnFinalize = 23, kVtblSlots = 34 };
enum { O_RDONLY_Q = 0, F_OK_Q = 0 };

// the same properties, in the same order, as Engine Plus 0.1.10 (kProprieta of parti/e_cds.inc)
enum { kNumProp = 12 };
const char* const kNomeProp[kNumProp] = {
    "engine.RPMSpeed", "driving.speedActual", "driving.acceleration", "driving.gear", "engine.torque",
    "driving.acceleratorPedal", "driving.clutchPedal", "driving.steeringWheel", "engine.temperature",
    "driving.mode", "sensors.battery", "engine.info",
};

// ---- state ----------------------------------------------------------------------------------------------------
bmw::PluginApp* g_app = 0;
void* g_vtbl[2 + kVtblSlots];
volatile bool g_finito = false;
u32  g_giri = 0;
void* volatile g_arrivato[kNumProp];       // last value from the CDS callback, not taken yet by the loop
volatile u32 g_eventi[kNumProp];            // values received per property (callback side)
char g_valore[kNumProp][kMaxValore];       // last value, kept by the loop
u32  g_eventiScritti[kNumProp];
bool g_cambiato = false;
u32  g_ultimaScrittura = 0;
u32  g_scritture = 0;
bool g_primoValoreDetto[kNumProp];

// ---- log ------------------------------------------------------------------------------------------------------
u32 g_byteFlash = 0;
void scriviRiga(const char* file, const char* riga) {
    void* f = fopen(file, "a");
    if (!f) return;
    fprintf(f, "%s\n", riga);
    fclose(f);
}

void scriviLog(const char* fmt, ...) {
    char msg[400];
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    __builtin_va_end(ap);
    int tmv[16];
    memset(tmv, 0, sizeof(tmv));
    time_t_q t = time(0);
    localtime_r(&t, tmv);
    char riga[480];
    int n = snprintf(riga, sizeof(riga), "%02d:%02d:%02d UTC [%d] %s", tmv[2], tmv[1], tmv[0], getpid(), msg);
    scriviRiga(kLogShmem, riga);
    if (n > 0) g_byteFlash += (u32)n + 1;
    if (g_byteFlash > kLogFlashMax) { unlink(kLogFlash); g_byteFlash = 0; }
    scriviRiga(kLogFlash, riga);
}

/** the size of the flash log at the start (read in blocks: no stat in the stub libc) */
u32 dimensioneFile(const char* file) {
    int fd = open(file, O_RDONLY_Q);
    if (fd < 0) return 0;
    char b[1024];
    u32 tot = 0;
    for (;;) { ssize_t_q n = read(fd, b, sizeof(b)); if (n <= 0) break; tot += (u32)n; if (tot > 2 * kLogFlashMax) break; }
    close(fd);
    return tot;
}

// ---- start counter ------------------------------------------------------------------------------------------
u32 leggiAvvii() {
    int fd = open(kAvvii, O_RDONLY_Q);
    if (fd < 0) return 0;
    char b[16]; memset(b, 0, sizeof(b));
    read(fd, b, sizeof(b) - 1);
    close(fd);
    u32 n = 0;
    for (int i = 0; b[i] >= '0' && b[i] <= '9'; ++i) n = n * 10 + (u32)(b[i] - '0');
    return n;
}

void scriviAvvii(u32 n) {
    void* f = fopen(kAvvii, "w");
    if (!f) return;
    fprintf(f, "%u\n", n);
    fclose(f);
}

// ---- CDS ------------------------------------------------------------------------------------------------------
/** callback of the CDS (plugin thread, asyncCallbacks yes): the value as ASCII into the slot of its property */
bool cambioCds(void* oggetto, const bmw::BasicString<u16>& valore) {
    u32 i = (u32)(unsigned long)oggetto;          // the index of the property travels in place of the object
    if (i >= kNumProp) return true;
    const u16* p = valore.raw();
    u32 n = 0;
    while (p && p[n] && n < kMaxValore - 1) ++n;
    char* b = (char*)malloc(n + 1);
    if (!b) return true;
    for (u32 k = 0; k < n; ++k) {
        u16 c = p[k];
        b[k] = (c >= 0x20 && c < 0x7f) ? (char)c : '?';           // one line per property: no control characters
    }
    b[n] = 0;
    void* vecchio = __atomic_exchange_n(&g_arrivato[i], (void*)b, __ATOMIC_ACQ_REL);
    if (vecchio) free(vecchio);
    __atomic_fetch_add(&g_eventi[i], 1u, __ATOMIC_ACQ_REL);
    return true;
}

void registraCds() {
    for (u32 i = 0; i < kNumProp; ++i) {
        bmw::BasicString<char> nome(kNomeProp[i]);
        bmw::DelegatoCds d;
        d.oggetto = (void*)(unsigned long)i;
        d.funzione = &cambioCds;
        scriviLog("values: BEFORE registering %s (thread %d)", kNomeProp[i], pthread_self());
        g_app->cdsAddPropertyChangedEventHandler(nome, 0, d);
        scriviLog("values: AFTER registering %s", kNomeProp[i]);
    }
}

/** the values arrived since the last round into g_valore */
void prendiValori() {
    for (u32 i = 0; i < kNumProp; ++i) {
        char* b = (char*)__atomic_exchange_n(&g_arrivato[i], (void*)0, __ATOMIC_ACQ_REL);
        if (!b) continue;
        u32 n = 0;
        while (b[n] && n < kMaxValore - 1) { g_valore[i][n] = b[n]; ++n; }
        g_valore[i][n] = 0;
        free(b);
        g_cambiato = true;
        if (!g_primoValoreDetto[i]) {
            g_primoValoreDetto[i] = true;
            scriviLog("values: first %s = '%s' (thread %d)", kNomeProp[i], g_valore[i], pthread_self());
        }
    }
}

/** the whole file at once (one fopen/fclose: the reader checks the "end" line) */
void scriviValori() {
    void* f = fopen(kFileValori, "w");
    if (!f) { if (g_scritture == 0) scriviLog("values: %s cannot be written", kFileValori); return; }
    fprintf(f, "engineplus-cds 1 %u\n", g_giri / 5);
    u32 righe = 0;
    for (u32 i = 0; i < kNumProp; ++i) {
        u32 e = __atomic_load_n(&g_eventi[i], __ATOMIC_ACQUIRE);
        if (!g_valore[i][0]) continue;
        fprintf(f, "%s %u %s\n", kNomeProp[i], e, g_valore[i]);
        g_eventiScritti[i] = e;
        ++righe;
    }
    fprintf(f, "end %u\n", righe);
    fclose(f);
    ++g_scritture;
    if (g_scritture == 1) scriviLog("values: %s written for the first time (%u properties)", kFileValori, righe);
}

// ---- periodic loop on the plugin thread ---------------------------------------------------------------------
struct Giro { void** vptr; };
Giro  g_giro;
void* g_giroVtbl[5];

void giroNoop(void*) {}

void giroRun(void*) {
    if (!g_app || g_finito) return;
    ++g_giri;
    if (g_giri == kGiroCds) registraCds();
    prendiValori();
    if (g_cambiato || g_giri - g_ultimaScrittura >= kGiriScrittura) {
        if (g_cambiato || g_scritture) scriviValori();             // nothing to write before the first value
        g_cambiato = false;
        g_ultimaScrittura = g_giri;
    }
    if (g_giri == kGiriSano) { scriviAvvii(0); scriviLog("%u s running: start counted as good", kGiriSano / 5); }
    if (g_giri % 1500 == 0) {                                      // every 5 minutes: how many values per property
        char r[200]; int k = 0;
        for (u32 i = 0; i < kNumProp && k < (int)sizeof(r) - 20; ++i) k += snprintf(r + k, sizeof(r) - k, " %u", (u32)__atomic_load_n(&g_eventi[i], __ATOMIC_ACQUIRE));
        scriviLog("values: received per property%s; file written %u times", r, g_scritture);
    }
    g_app->post(reinterpret_cast<bmw::Runnable*>(&g_giro), kTickMs);
}

void avviaGiro(bmw::PluginApp* app) {
    void** base = reinterpret_cast<void**>(dlsym((void*)-2 /* RTLD_DEFAULT on QNX */, "_ZTVN3bmw8RunnableE"));
    if (base) memcpy(g_giroVtbl, base, sizeof(g_giroVtbl));
    else { g_giroVtbl[0] = 0; g_giroVtbl[1] = 0; }
    g_giroVtbl[2] = reinterpret_cast<void*>(&giroNoop);
    g_giroVtbl[3] = reinterpret_cast<void*>(&giroNoop);
    g_giroVtbl[4] = reinterpret_cast<void*>(&giroRun);
    g_giro.vptr = g_giroVtbl + 2;
    app->post(reinterpret_cast<bmw::Runnable*>(&g_giro), kTickMs);
}

// ---- life cycle ---------------------------------------------------------------------------------------------
bool appOnInit(bmw::PluginApp* self) {
    scriviLog("init: BEFORE base onInit (thread %d)", pthread_self());
    bool ok = self->onInit();
    scriviLog("onInit base -> %d", (int)ok);
    scriviLog("init: BEFORE the timer");
    avviaGiro(self);
    scriviLog("init: AFTER the timer");
    return ok;
}

void appOnError(bmw::PluginApp*, u32 code, const bmw::BasicString<char>& text) {
    const char* s = text.raw();
    scriviLog("onError %u: %s", code, s ? s : "(null)");
}

void appOnFinalize(bmw::PluginApp* self) {
    scriviLog("onFinalize");
    g_finito = true;
    self->onFinalize();
}

bmw::PluginApp* creaApp(bmw::IDispatcher& dispatcher, const char* name, const bmw::Bundle& params, const bmw::Bundle& config) {
    g_byteFlash = dimensioneFile(kLogFlash);
    if (g_byteFlash > kLogFlashMax) { unlink(kLogFlash); g_byteFlash = 0; }
    scriviLog("create(%s) %s %s", name ? name : "(null)", NOME_PLUGIN, VERSIONE_PLUGIN);
    if (access(kDisable, F_OK_Q) == 0) { scriviLog("switched off by %s", kDisable); return 0; }
    if (access(kSpento, F_OK_Q) == 0) { scriviLog("switched off by %s", kSpento); return 0; }
    u32 avvii = leggiAvvii();
    if (avvii >= kMaxAvvii) { scriviLog("switched off: %u starts that did not reach %u s (delete %s to try again)", avvii, kGiriSano / 5, kAvvii); return 0; }
    scriviAvvii(avvii + 1);
    if (g_app) { scriviLog("create: already created"); return 0; }
    unlink(kFileValori);                              // no values of a previous run

    void* mem = malloc(bmw::kPluginAppStorage);
    if (!mem) return 0;
    memset(mem, 0, bmw::kPluginAppStorage);
    bmw::PluginApp* app = new (mem) bmw::PluginApp(dispatcher, bmw::BasicString<char>(name ? name : NOME_PLUGIN), 1, 0,
                                                   bmw::RHMI_INTERFACE_VERSION_1, params, config);
    void** base = *reinterpret_cast<void***>(app);
    memcpy(g_vtbl, base - 2, sizeof(g_vtbl));
    g_vtbl[2 + kSlotOnInit]     = reinterpret_cast<void*>(&appOnInit);
    g_vtbl[2 + kSlotOnError]    = reinterpret_cast<void*>(&appOnError);
    g_vtbl[2 + kSlotOnFinalize] = reinterpret_cast<void*>(&appOnFinalize);
    *reinterpret_cast<void***>(app) = g_vtbl + 2;
    g_app = app;
    scriviLog("create: app %p, start no. %u", (void*)app, avvii + 1);
    return app;
}

void distruggiApp(void* app) {
    scriviLog("destroy(%p)", app);
    if (!app) return;
    g_finito = true;
    void** vt = *reinterpret_cast<void***>(app);
    reinterpret_cast<void (*)(void*)>(vt[1])(app);
    if (app == g_app) g_app = 0;
}

} // namespace

extern "C" {
struct InfoPlugin {
    u16 versionMajor;
    u16 versionMinor;
    const char* name;
    const char* vendor;
    u32 rhmiInterfaceVersion;
    bmw::PluginApp* (*create)(bmw::IDispatcher&, const char*, const bmw::Bundle&, const bmw::Bundle&);
    void (*destroy)(void*);
};
__attribute__((visibility("default"))) InfoPlugin pluginAppInfo = {
    1, 0, NOME_PLUGIN, "DeathWalkeR", 1, &creaApp, &distruggiApp
};
}
