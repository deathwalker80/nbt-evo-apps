// MINI Engine Plus - engine values for NBT EVO (ID6), hu-omap: three pages (engine, turbo, particulate filter or
// petrol page), the "Engine Tile" of the home (up to 4 values chosen with the checkboxes of the plugin) and the
// warm-up state ("can I push?": cold, warming, ready, too hot).
//
// Read only. Car values from the head unit (CDS: oil and coolant temperature, revs, torque, accelerator, driving
// mode, fuel type; 0.1.10: through /dev/shmem/EnginePlus.cds, written by the second plugin EnginePlusData, because with
// asyncCallbacks no - needed by the press that opens MINI Connected - the HMI gives this plugin no CDS value) and from the line of the dme-most reader of MINI Sport Plus (/dev/shmem/MiniSport.dme: boost,
// rail, exhaust, air mass, particulate filter, volts, regeneration, ambient pressure). This plugin never talks to the
// engine computer and never starts the reader itself: it writes /dev/shmem/EnginePlus.engine once a second as
// MINI Sport Plus writes its own, and the launcher of the reader (launcher 0.9.15) runs the ONE reader while either
// plugin says the engine is running.
//
// How things move on the screen: as MINI Sport Plus (pictures of EnginePlus_ALL_Images.zip chosen by id, a picture
// sent only when it changes, at most kMaxAggiornamenti per tick, 10 ticks a second). 0.1.6: the pictures of a page are
// sent only while that page is on screen (VISIBLE notification of its hmiState, addHandler(state, 11), as NBT-AAD in
// the car). If a page is chosen in the menu and no notification at all has come 2 s later, the pages are sent as
// before 0.1.6 (logged) until a notification comes (emulator 12/12: a hidden Motore page cost about 1 point of
// HmiMain3D and ticks of 53-118 ms with the home on screen). 0.1.7: the notification is registered also for the
// plugin menu (100, whose right side is a live preview of the page of the selected entry) and the Engine Tile page
// (113); the page sent is the one the HMI says is on screen (page or preview), not the entry selected; behind one of
// our states the home tile is drawn at most every 10 s. 0.1.7 tried 20 pictures per tick instead of 40; 0.1.8 is back
// to 40: with 20 the slowest tick at the opening of the Turbo page was still 721 ms in the emulator (13/12, job 7107),
// so that time is the HMI drawing the page, not the number of updates. The HMI creates at most 60 components per state
// (make.py stops above): the 20 peak ticks of the Turbo page are one component (73 -> 54). The page backgrounds
// (bg_<page>_<d|b>_<theme>.png: d diesel or fuel not known yet, b petrol) are sent as pictures when the page, the
// theme or the fuel type changes. Theme: driving mode SPORT (CDS driving.mode 4) = red, else cyan.
//
// The Engine Tile is the only picture this plugin draws itself: 320x222, palette PNG made in memory (glyphs of
// glifi.h), sent only when what it shows changes and at most every kTileMinMs.
//
// Files:
//   /opt/aa/engineplus.disable                 exists: the plugin stays off
//   /dev/shmem/EnginePlus.avvii, /var/opt/engineplus.starts, <stick>/nbt-evo-apps/EnginePlus.avvii
//                                              starts that did not reach 30 s; at 3 the plugin stays off
//   /var/opt/hmi/data/rw/EnginePlus/tile       the values of the Engine Tile, in order (written by the checkboxes)
//   /var/opt/hmi/data/rw/EnginePlus/soglie     optional: "oil-cold oil-ready oil-hot coolant-ready" (C), e.g. "70 90 120 80"
//   /dev/shmem/EnginePlus.tema                 optional "0" (MID) or "1" (SPORT): forces the theme
//   /dev/shmem/EnginePlus.prova                TEST (emulator): "oil coolant exhaust volts boost rail air gas dp regen
//                                              ambient torque rpm fuel" in place of the car values (-9999 = none)
//   /dev/shmem/EnginePlus.engine               0.1.5: written once a second, "<count> <rpm> <test>": revs of the car (CDS),
//                                              test 1 = revs from the TEST file .prova. Read by the reader's launcher
//                                              (/opt/aa/dme-most/launcher.sh, 0.9.15): the reader runs while this count
//                                              (or the one of MINI Sport Plus) moves and the revs are over 400, never
//                                              with test revs. Same format as /dev/shmem/MiniSportPlus.engine.
//   /dev/shmem/EnginePlus.cds                  0.1.10: the car values, written by EnginePlusData (asyncCallbacks yes, no
//                                              menu entry), read every 200 ms; format in e_cds.inc
//   /dev/shmem/EnginePlus.log                  log; also <stick>/nbt-evo-apps/EnginePlus.log with a USB stick. 0.1.6: every
//                                              start begins a new log; the one of the previous start is kept as
//                                              EnginePlus.log.1 (one only, also on the stick); a log over 1 MB in the
//                                              same start is moved to .1 too
#include "../../framework/bmw_plugin.h"
#include "layout.h"
#include "glifi.h"

extern "C" int pthread_self(void);     // the thread of a callback (press on the tile: only on the HMI thread)

#define NOME_PLUGIN "EnginePlus"
#define VERSIONE EP_VERSIONE
#define BUILD "13/12 0.1.10: car values from /dev/shmem/EnginePlus.cds, written by EnginePlusData (with asyncCallbacks no the HMI gives this plugin no CDS value)"   // the version number is the owner's

namespace bmw {
// Picture sent as data (PNG in memory) in a cell of the pad table: type 0x37 with a bmw::Image at +4, as Meteo Tile
// (idrive-plus-tile, in the car since 07/12). bmw::Image exports no destructor: its two members are destroyed by hand.
class DatiImmagineVariant : public Variant::Contenitore {
public:
    DatiImmagineVariant(const unsigned char* dati, u32 n) { memset(m_spazio, 0, sizeof(m_spazio)); new (m_spazio) Image(dati, n); }
    DatiImmagineVariant(const DatiImmagineVariant& altra) { memset(m_spazio, 0, sizeof(m_spazio)); new (m_spazio) Image(*reinterpret_cast<const Image*>(altra.m_spazio)); }
    virtual ~DatiImmagineVariant() {
        reinterpret_cast<BufferStream*>(reinterpret_cast<unsigned char*>(m_spazio) + sizeof(void*))->~BufferStream();
        reinterpret_cast<BasicString<char>*>(m_spazio)->~BasicString();
    }
    virtual int type() const { return 0x37; }
    virtual Variant::Contenitore* clone() const { return new DatiImmagineVariant(*this); }
private:
    unsigned long m_spazio[8];
};
}

namespace {

// ---- constants ---------------------------------------------------------------------------------------------
const char* const kDisable   = "/opt/aa/engineplus.disable";
const char* const kFileDme   = "/dev/shmem/MiniSport.dme";            // written by the reader (dme-most), never by this plugin
const char* const kAvvii     = "/dev/shmem/" NOME_PLUGIN ".avvii";
const char* const kAvviiFlash = "/var/opt/engineplus.starts";
const char* const kTemaForz  = "/dev/shmem/" NOME_PLUGIN ".tema";
const char* const kFileProva = "/dev/shmem/" NOME_PLUGIN ".prova";
const char* const kLogShmem  = "/dev/shmem/" NOME_PLUGIN ".log";
const char* const kFileMotoreVivo = "/dev/shmem/" NOME_PLUGIN ".engine";   // 0.1.5: "<count> <rpm> <test>" once a second, for the reader's launcher
const char* const kDirPlugin = "/opt/hmi/ID5/data/ro/Plugins/" NOME_PLUGIN;
const char* const kDirDati   = "/var/opt/hmi/data/rw/" NOME_PLUGIN;  // rw data of the HMI, kept across restarts (as Velox)
const char* const kFileTile  = "/var/opt/hmi/data/rw/" NOME_PLUGIN "/tile";
const char* const kFileSoglie = "/var/opt/hmi/data/rw/" NOME_PLUGIN "/soglie";
const u32 kTickMs      = 100;
const u32 kMaxAggiornamenti = 40;    // 0.1.8: 40 again (0.1.7: 20 gave the same 721 ms slowest tick at a page opening, emulator 7107)
// 0.1.9: and at most 40 ms spent in picture updates in one tick (measured around each updateModel): a page that the HMI
// is drawing makes each update slow, and with a count limit only one tick could last 1462 ms (emulator 13/12, job 7111,
// Turbo page). What is not sent in a tick is sent in the next ones (the piece is not marked as shown).
const u32 kBudgetTickMs = 40;
const u32 kSecondiSano = 30;
const u32 kMaxAvvii    = 3;
const u32 kOgniStatMs  = 30000;
const u32 kOgniDmeMs   = 190;          // the reader's line, 5 a second (the values here change slowly)
const u32 kDmeVecchioMs = 6000;
const int kDmeManca    = -9999;
const int kEsternaStd  = 101;          // ambient pressure used when the reader has none, kPa
const u32 kOgniFileMs  = 1000;                  // test values and forced theme (5000 in 0.1.1: test values seen up to 5 s late)
const u32 kOgniMotoreVivoMs = 1000;    // 0.1.5: the engine file for the launcher of the reader, once a second
const u32 kTileDietroMs = 10000;       // 0.1.7: with one of our states on screen (the home is behind), the tile at most every 10 s
const u32 kTileMinMs   = 2000;         // the tile is drawn again at most every 2 s, and only when what it shows changed
enum { kSlotOnError = 21, kSlotOnInit = 22, kSlotOnFinalize = 23, kVtblSlots = 34 };
const u32 kAzioneScelta0 = 20;         // selectAction of the 4 menu entries: raAction 20..23
const u32 kModTestoVoce0 = 11;         // text models of the 4 menu entries
const u32 kAzioneSpunta0 = 30;         // the checkboxes of the Engine Tile page: raAction 30..38, models 51..59
const u32 kModSpunta0 = 51;

enum { PAG_MOTORE = 0, PAG_TURBO, PAG_TERZA, PAG_TILE, PAG_N };      // PAG_TERZA: filter (diesel) or petrol page

bmw::PluginApp* g_app = 0;
void* g_vtbl[2 + kVtblSlots];
volatile bool g_finito = false;

