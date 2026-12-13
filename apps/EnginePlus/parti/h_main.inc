
// ---- reader line (dme-most), as MINI Sport Plus reads it ---------------------------------------------------------
enum { D_CONTA = 0, D_TURBO, D_RAIL, D_SCARICO, D_ARIA, D_FILTRO, D_VOLT, D_RIGEN, D_ANTICIPO, D_LAMBDA, D_ESTERNA, D_STATO,
       D_LETTURE, D_N };
enum { kNumeriV1 = 10 };
int g_dme[D_N];
bool g_dmeLetto = false, g_dmeVivo = false;
u32 g_dmeMs = 0, g_dmeUltimo = 0;

void leggiDme(u32 ora) {
    if (g_dmeUltimo && ora - g_dmeUltimo < kOgniDmeMs) return;
    g_dmeUltimo = ora;
    int v[D_N];
    int n = leggiRiga(kFileDme, v, D_N);
    if ((n == D_N || n == kNumeriV1) && (!g_dmeLetto || v[D_CONTA] != g_dme[D_CONTA])) {
        for (int i = n; i < D_N; ++i) v[i] = i == D_STATO ? 0 : kDmeManca;
        if (!g_dmeLetto || v[D_STATO] != g_dme[D_STATO]) scriviLog("dme: reader state %d (%d numbers in the line)", v[D_STATO], n);
        for (int i = 0; i < D_N; ++i) g_dme[i] = v[i];
        g_dmeLetto = true;
        g_dmeMs = ora;
    }
    bool vivo = g_dmeLetto && ora - g_dmeMs < kDmeVecchioMs && !(g_dme[D_STATO] >= 1 && g_dme[D_STATO] <= 4);
    if (vivo != g_dmeVivo) { g_dmeVivo = vivo; scriviLog("dme: %s", vivo ? "data from the reader" : "no data"); }
}

// ---- the values shown (kNo = none) -----------------------------------------------------------------------------
const int kNo = -9999;
struct Valori {
    int olio, acqua;           // C
    int scarico;               // C
    int volt;                  // V x10
    int turbo;                 // relative, bar x100
    int rail;                  // bar
    int aria;                  // g/s
    int gas;                   // %
    int filtro;                // hPa
    int rigen;                 // 0 / 1
    int ambiente;              // hPa
    int coppia, giri;          // Nm, rpm
    int diesel;                // 1 diesel, 0 petrol, -1 not known
};

Valori g_prova;                // TEST values from kFileProva
bool g_haProva = false;

int dmeVal(int i) { return g_dmeVivo ? g_dme[i] : kNo; }

Valori valoriDa(const Auto& a) {
    if (g_haProva) return g_prova;
    Valori v;
    v.olio = a.haTemp ? a.olio : kNo;
    v.acqua = a.haTemp ? a.acqua : kNo;
    v.scarico = dmeVal(D_SCARICO);
    v.volt = dmeVal(D_VOLT);
    const int t = dmeVal(D_TURBO), e = dmeVal(D_ESTERNA);
    v.turbo = (t == kNo || t <= 0 || t > 400) ? kNo : t - (e != kNo && e >= 50 && e <= 110 ? e : kEsternaStd);
    v.rail = dmeVal(D_RAIL);
    v.aria = dmeVal(D_ARIA) == kNo ? kNo : dmeVal(D_ARIA) / 10;
    v.gas = a.haGas ? a.gas : kNo;
    v.filtro = dmeVal(D_FILTRO);
    v.rigen = dmeVal(D_RIGEN);
    v.ambiente = (e == kNo || e < 50 || e > 110) ? kNo : e * 10;
    v.coppia = a.haCoppia ? a.coppia : kNo;
    v.giri = a.haGiri ? a.giri : kNo;
    v.diesel = g_carburante < 0 ? -1 : g_carburante == 6 ? 1 : 0;
    return v;
}

// ---- warm-up state ---------------------------------------------------------------------------------------------
enum { ST_NODATA = 0, ST_COLD, ST_WARMING, ST_READY, ST_HOT };
int g_olioFreddo = kLim_oil[2], g_olioPronto = kProntoOlio, g_olioCaldo = kLim_oil[3], g_acquaPronta = kProntoAcqua;

int statoMotore(const Valori& v) {
    if (v.olio == kNo) return ST_NODATA;
    if (v.olio >= g_olioCaldo) return ST_HOT;
    if (v.olio < g_olioFreddo) return ST_COLD;
    if (v.olio >= g_olioPronto && v.acqua != kNo && v.acqua >= g_acquaPronta) return ST_READY;
    return ST_WARMING;
}

// ---- digits -------------------------------------------------------------------------------------------------------
// frames of a digit set: 0..9, 10 ".", 11 "-", 12 empty
enum { F_PUNTO = 10, F_MENO = 11, F_VUOTO = 12 };

// a whole number (or kNo = "- -") right-aligned in n cells; dec > 0: v is x10^dec and cell n-1-dec is the narrow
// point cell of the set (ids of <set>P), always in the same place
void numero(u32 primo, int n, const u32 (&ids)[2][13], int v, int dec = 0, const u32 (*idsP)[2] = 0) {
    if (dec && !idsP) dec = 0;
    const int m = dec ? n - 1 : n;     // digit cells
    int f[6];
    for (int k = 0; k < 6; ++k) f[k] = F_VUOTO;
    if (v == kNo) {                    // "- -" in the last two digit cells, as every other field
        f[m - 1] = F_MENO;
        f[m - 2] = F_MENO;
    } else {
        bool neg = v < 0;
        int x = neg ? -v : v;
        if (x > 99999) x = 99999;
        int k = m - 1, d = 0;
        do {
            f[k--] = x % 10;
            x /= 10;
            ++d;
        } while ((x > 0 || d <= dec) && k >= 0);
        if (neg && k >= 0) f[k] = F_MENO;
    }
    for (int i = 0, j = 0; i < n; ++i) {
        if (dec && i == n - 1 - dec) { metti(primo + i, idsP[g_tema][v == kNo ? 1 : 0]); continue; }
        metti(primo + i, ids[g_tema][f[j++]]);
    }
}

// ---- bars and gauge -----------------------------------------------------------------------------------------------
int passi(int v, const int (&lim)[4], int n) {          // 0..n
    if (v == kNo) return 0;
    const int lo = lim[0], hi = lim[1];
    if (v <= lo) return 0;
    if (v >= hi) return n;
    return (int)dividi((u32)(v - lo) * (u32)n + (u32)(hi - lo) / 2, (u32)(hi - lo));
}

int zona(int v, const int (&lim)[4]) {                  // 0 cold, 1 in range, 2 out
    if (v == kNo) return 1;
    if (lim[3] != -9999 && v >= lim[3]) return 2;
    if (lim[2] != -9999 && v < lim[2]) return 0;
    return 1;
}

void barra(u32 pezzo, int v, const int (&lim)[4]) {
    const int z = zona(v, lim);
    const int p = passi(v, lim, kBarPassi);
    metti(pezzo, ID_BAR[g_tema][z * (kBarPassi + 1) + p]);
}

void piccolaBarra(u32 pezzo, int v, int max) {
    int p = v == kNo || v <= 0 ? 0 : v >= max ? kSBarPassi : (int)dividi((u32)v * kSBarPassi + (u32)max / 2, (u32)max);
    metti(pezzo, ID_SBAR[g_tema][p]);
}

// segments lit from the start of the scale to the value; colore = SEG_* for all of them, or -1 = by zone of each
void quadrante(u32 primo, int v, const int (&lim)[4], int colore) {
    const int acc = passi(v, lim, kNSeg);
    for (int k = 0; k < kNSeg; ++k) {
        int c = SEG_OFF;
        if (v != kNo && k < acc) {
            if (colore >= 0) c = colore;
            else {
                const int z = zona(v, lim);
                c = z == 0 ? SEG_COLD : z == 2 ? SEG_OUT : SEG_OK;
            }
        }
        metti(primo + k, ID_SEG[k][g_tema][c]);
    }
}

int g_picco = kNo;                     // highest boost of this start, bar x100

// 0.1.7: the peak marker is ONE component (P_PK) with one picture per tick position (ID_PK[theme][0 = none, 1 + k]):
// with 20 components state 111 had 73 and the HMI dropped the last 13 (tick 19, max, torque, power)
void picco(int v) {
    const int k = v == kNo ? -1 : passi(v, kLim_boost, kNSeg) - 1;
    metti(P_PK, ID_PK[g_tema][k < 0 || k >= kNSeg ? 0 : k + 1]);
}

// ---- pages ---------------------------------------------------------------------------------------------------------
int g_pagina = PAG_MOTORE;
int g_tema = 0;

// 0.1.6: which of the three pages is on screen, from the VISIBLE notification (kind 11) of their hmiStates 110, 111,
// 112, registered in appOnInit as NBT-AAD does for its state 13 in the car. Written by the notification, read by the
// tick: plain ints, one writer each. No page is on screen until a notification says so. Safety net, so a page is never
// left without values: a page chosen in the menu (g_sceltaMs) with no notification at all 2 s later -> g_visRiserva = 1,
// pages sent as before 0.1.6, until the next notification. g_visRinfresca: a page came on screen, the tick sends all
// its pictures again (as at the choice in the menu).
const u32 kStatoPagina[3] = {110, 111, 112};
const u32 kStatoMenu = 100, kStatoSpunte = 113;   // 0.1.7: also the menu (with the preview of a page) and the Engine Tile page
const u32 kNotificaVisibile = 11;
const u32 kRiservaMs = 2000;
volatile int g_visPagina[3] = {0, 0, 0};
volatile int g_visMenu = 0, g_visSpunte = 0;
volatile int g_visNota = 0;
volatile int g_visRiserva = 0;
volatile int g_visRinfresca = 0;
volatile u32 g_sceltaMs = 0;

// 0.1.7: the object of the delegate is the state id (110..113, 100), never 0: in 0.1.6 page 0 passed a null object
// and the HMI never called it (emulator 13/12: state 110 never notified, 111 and 112 yes)
bool paginaVisibile(void* oggetto, const bmw::Parcel& argomenti) {
    const u32 stato = (u32)(unsigned long)oggetto;
    bool v = false;
    argomenti.readBool(v);
    const int iv = v ? 1 : 0;
    volatile int* dove = 0;
    int p = -1;
    if (stato == kStatoMenu) dove = &g_visMenu;
    else if (stato == kStatoSpunte) dove = &g_visSpunte;
    else for (int i = 0; i < 3; ++i) if (stato == kStatoPagina[i]) { p = i; dove = &g_visPagina[i]; }
    if (!dove) return true;
    if (!g_visNota || g_visRiserva) scriviLog("pages: first VISIBLE notification (state %u %s)%s", stato, v ? "on screen" : "off screen",
                                             g_visRiserva ? ": pages again only while on screen" : "");
    g_visNota = 1;
    g_visRiserva = 0;
    if (*dove != iv) {
        *dove = iv;
        if (v && p >= 0) g_visRinfresca = 1;
        if (p >= 0) scriviLog("page %d (state %u) %s", p, stato, v ? "on screen" : "off screen");
        else scriviLog("state %u %s", stato, v ? "on screen" : "off screen");
    }
    return true;
}

// pages whose pictures are sent in this tick: the ones on screen (page or preview in the menu); with the safety net
// on, the page chosen in the menu as before 0.1.6
bool paginaDaAggiornare(int p) {
    if (p < 0 || p >= 3) return false;
    if (g_visRiserva) return p == g_pagina;
    return g_visPagina[p] != 0;
}
bool paginaDaAggiornare() {
    for (int p = 0; p < 3; ++p) if (paginaDaAggiornare(p)) return true;
    return false;
}
// one of our states on screen: the home (and its tile) is behind
bool nostroAschermo() {
    return g_visMenu || g_visSpunte || g_visPagina[0] || g_visPagina[1] || g_visPagina[2];
}

void controllaRiserva(u32 ora) {
    if (g_visNota || g_visRiserva || !g_sceltaMs || ora - g_sceltaMs < kRiservaMs) return;
    g_visRiserva = 1;
    scriviLog("pages: chosen in the menu and no VISIBLE notification in %u ms: pages sent always, as before 0.1.6", kRiservaMs);
}
int g_sfondoPag[3] = {-1, -1, -1};     // what each page background shows: theme + 2 * petrol, -1 = none
const u32 kModSfondoPag[3] = {kModSfondo110, kModSfondo111, kModSfondo112};

bool benzina() { return g_carburante >= 0 && g_carburante != 6; }

void sfondoPagina(int pag) {
    if (pag < 0 || pag > 2) return;
    const bool b = benzina();
    const int quale = g_tema + (b ? 2 : 0);
    if (g_sfondoPag[pag] == quale) return;
    static const char* const kNomi[3][2] = {{"motore_d", "motore_b"}, {"turbo_d", "turbo_b"}, {"fap_d", "benzina_b"}};
    char nome[48];
    snprintf(nome, sizeof(nome), "bg_%s_%s.png", kNomi[pag][b ? 1 : 0], g_tema ? "sport" : "mid");
    if (mostraFile(kModSfondoPag[pag], nome)) g_sfondoPag[pag] = quale;
}

void dimenticaTutto() {
    for (u32 p = 0; p < kNumPezzi; ++p) g_idMostrato[p] = 0;
}

void paginaMotore(const Valori& v) {
    numero(P_R110_0_0, 4, ID_D28, v.acqua);
    barra(P_BAR110_0, v.acqua, kLim_water);
    numero(P_R110_1_0, 4, ID_D28, v.scarico);
    barra(P_BAR110_1, v.scarico, kLim_exhaust);
    numero(P_R110_2_0, 4, ID_D28, v.volt, 1, ID_D28P);
    barra(P_BAR110_2, v.volt, kLim_volts);
    quadrante(P_SEG110_0, v.olio, kLim_oil, -1);
    numero(P_C110_0, 3, ID_D42, v.olio);
    const int st = statoMotore(v);
    metti(P_RING, ID_RING[g_tema][st]);
    metti(P_CARDICON, ID_CARDICON[g_tema][st]);
    metti(P_CARDWORD, ID_CARDWORD[g_tema][st]);
    metti(P_DOT0, ID_DOT[g_tema][v.olio != kNo && v.olio >= g_olioPronto ? 1 : 0]);
    metti(P_DOT1, ID_DOT[g_tema][v.acqua != kNo && v.acqua >= g_acquaPronta ? 1 : 0]);
}

void paginaTurbo(const Valori& v) {
    numero(P_R111_0_0, 4, ID_D28, v.rail);
    barra(P_BAR111_0, v.rail, kLim_rail);
    numero(P_R111_1_0, 4, ID_D28, v.aria);
    barra(P_BAR111_1, v.aria, kLim_air);
    numero(P_R111_2_0, 4, ID_D28, v.gas);
    barra(P_BAR111_2, v.gas, kLim_gas);
    quadrante(P_SEG111_0, v.turbo, kLim_boost, SEG_ACCENT);
    numero(P_C111_0, 5, ID_D58, v.turbo, 2, ID_D58P);
    picco(g_picco);
    numero(P_MAX_0, 4, ID_D20, g_picco, 2, ID_D20P);
    numero(P_BLK0_0, 3, ID_D42, v.coppia);
    piccolaBarra(P_SBAR0, v.coppia, 400);
    // power from torque and revs: kW = Nm x rpm / 9549 (constant division)
    const int kw = v.coppia == kNo || v.giri == kNo || v.coppia < 0 ? kNo : (v.coppia * v.giri) / 9549;
    numero(P_BLK1_0, 3, ID_D42, kw);
    piccolaBarra(P_SBAR1, kw, 150);
}

void paginaTerza(const Valori& v) {
    const bool b = benzina();
    if (!b) {
        numero(P_R112_0_0, 4, ID_D28, v.scarico);
        barra(P_BAR112_0, v.scarico, kLim_exhaust);
        numero(P_R112_1_0, 4, ID_D28, v.aria);
        barra(P_BAR112_1, v.aria, kLim_air);
        numero(P_R112_2_0, 4, ID_D28, v.ambiente);
        barra(P_BAR112_2, v.ambiente, kLim_ambient);
        const int rf = v.rigen == kNo ? 0 : v.rigen ? 2 : 1;
        quadrante(P_SEG112_0, v.filtro, kLim_dp, rf == 2 ? SEG_AMBER : SEG_ACCENT);
        numero(P_C112_0, 5, ID_D58, v.filtro);
        metti(P_REGICON, ID_REGICON[g_tema][rf]);
        metti(P_REGWORD, ID_REGWORD[g_tema][rf]);
        numero(P_EGT_0, 3, ID_D20W, v.scarico);
        static int maxEgt = kNo;
        if (v.scarico != kNo && (maxEgt == kNo || v.scarico > maxEgt)) maxEgt = v.scarico;
        numero(P_EGTMAX_0, 3, ID_D20, maxEgt);
        for (int i = 0; i < 3; ++i) { metti(P_PBLK0_0 + i, ID_D42[g_tema][F_VUOTO]); metti(P_PBLK1_0 + i, ID_D42[g_tema][F_VUOTO]); }
        metti(P_PSBAR, ID_SBAR[g_tema][0]);
    } else {
        // petrol page: the values of a petrol engine computer are not read yet (the reader reads the diesel one)
        numero(P_R112_0_0, 4, ID_D28, kNo);
        barra(P_BAR112_0, kNo, kLim_intake);
        numero(P_R112_1_0, 4, ID_D28, kNo);
        barra(P_BAR112_1, kNo, kLim_oilp);
        numero(P_R112_2_0, 4, ID_D28, kNo);
        barra(P_BAR112_2, kNo, kLim_volts);
        quadrante(P_SEG112_0, kNo, kLim_lam, SEG_ACCENT);
        numero(P_C112_0, 5, ID_D58, kNo);
        metti(P_REGICON, kIdVuoto);
        metti(P_REGWORD, kIdVuoto);
        for (int i = 0; i < 3; ++i) { metti(P_EGT_0 + i, kIdVuoto); metti(P_EGTMAX_0 + i, kIdVuoto); }
        numero(P_PBLK0_0, 3, ID_D42, kNo);
        numero(P_PBLK1_0, 3, ID_D42, v.gas);
        piccolaBarra(P_PSBAR, v.gas, 100);
    }
}

// ---- menu ----------------------------------------------------------------------------------------------------------
int g_voceTerza = -1;                  // text of the third entry: 0 filter, 1 petrol

void testiMenu() {
    const int t = benzina() ? 1 : 0;
    if (t == g_voceTerza) return;
    g_voceTerza = t;
    g_app->updateModel(kModTestoVoce0 + 0, "Motore");
    g_app->updateModel(kModTestoVoce0 + 1, "Turbo");
    g_app->updateModel(kModTestoVoce0 + 2, t ? "Benzina" : "Filtro antiparticolato");
    g_app->updateModel(kModTestoVoce0 + 3, "Engine Tile: cosa mostrare");
}

void scegli(int pag) {
    if (pag < 0 || pag >= PAG_N) return;
    if (pag != g_pagina) scriviLog("menu: page %d", pag);
    g_pagina = pag;
    if (pag < 3 && !g_visNota && !g_sceltaMs) g_sceltaMs = adessoMs() | 1;     // safety net of the VISIBLE notification
    if (pag <= PAG_TERZA) sfondoPagina(pag);
    dimenticaTutto();
}

bool sceltaMenu(void* oggetto, const bmw::Parcel&) {
    u32 azione = (u32)(unsigned long)oggetto;
    if (azione < kAzioneScelta0 || azione >= kAzioneScelta0 + PAG_N) { scriviLog("menu: action %u unknown", azione); return true; }
    scegli((int)(azione - kAzioneScelta0));
    return true;
}

// ---- Engine Tile: what it shows (checkboxes) -------------------------------------------------------------------------
// V_STATO (4): no longer a checkbox since 11/12 (the warm-up arc shows the engine state); the number stays unused so
// that a saved choice keeps its meaning
enum { V_OLIO = 0, V_ACQUA, V_SCARICO, V_BATTERIA, V_STATO, V_FILTRO, V_RAIL, V_ARIA, V_GAS, V_N };
const char* const kNomeVoce[V_N] = {"oil", "coolant", "exhaust", "battery", "(unused)", "particulate filter", "rail", "air", "throttle"};
const u32 kMaxTile = 4;
int g_tile[kMaxTile] = {V_OLIO, V_ACQUA, V_SCARICO, V_BATTERIA};     // default when nothing was chosen
u32 g_nTile = 4;
bool g_tileCambiato = true;

void mostraSpunte() {
    for (u32 i = 0; i < V_N; ++i) {
        if (i == V_STATO) continue;    // no checkbox (no model 55 in the XML)
        bool on = false;
        for (u32 k = 0; k < g_nTile; ++k) if (g_tile[k] == (int)i) on = true;
        g_app->updateModel(kModSpunta0 + i, on);
    }
}

void leggiTile() {
    int v[8];
    int n = leggiNumeri(kFileTile, v, 8);
    if (n < 0) { scriviLog("tile: %s not there, default (oil, coolant, exhaust, battery)", kFileTile); return; }
    u32 k = 0;
    for (int i = 0; i < n && k < kMaxTile; ++i) {
        if (v[i] < 0 || v[i] >= V_N || v[i] == V_STATO) continue;
        bool gia = false;
        for (u32 j = 0; j < k; ++j) if (g_tile[j] == v[i]) gia = true;
        if (!gia) g_tile[k++] = v[i];
    }
    g_nTile = k;
    scriviLog("tile: %u values from %s", g_nTile, kFileTile);
}

void salvaTile() {
    mkdir(kDirDati, 0777);
    scriviNumeri(kFileTile, g_tile, (int)g_nTile);
    int r[8];
    int n = leggiNumeri(kFileTile, r, 8);
    bool ok = n == (int)g_nTile;
    for (int i = 0; ok && i < n; ++i) if (r[i] != g_tile[i]) ok = false;
    if (g_nTile == 0 && n == 0) ok = true;
    scriviLog("tile: %u values saved in %s (%s)", g_nTile, kFileTile, ok ? "read back" : "NOT SAVED: back as before at the next start");
}

// the press of a checkbox (raAction 30..38): on = added at the end (refused when 4 are on already), off = removed
bool cambiaSpunta(void* oggetto, const bmw::Parcel&) {
    u32 azione = (u32)(unsigned long)oggetto;
    if (azione < kAzioneSpunta0 || azione >= kAzioneSpunta0 + V_N || azione == kAzioneSpunta0 + V_STATO) {
        scriviLog("checkbox: action %u unknown", azione);
        return true;
    }
    const int voce = (int)(azione - kAzioneSpunta0);
    int dove = -1;
    for (u32 k = 0; k < g_nTile; ++k) if (g_tile[k] == voce) dove = (int)k;
    if (dove >= 0) {
        for (u32 k = (u32)dove; k + 1 < g_nTile; ++k) g_tile[k] = g_tile[k + 1];
        --g_nTile;
        scriviLog("checkbox: %s off", kNomeVoce[voce]);
    } else if (g_nTile < kMaxTile) {
        g_tile[g_nTile++] = voce;
        scriviLog("checkbox: %s on (place %u)", kNomeVoce[voce], g_nTile);
    } else {
        scriviLog("checkbox: %s refused, 4 values on already", kNomeVoce[voce]);
    }
    salvaTile();
    mostraSpunte();                    // the HMI does not tick a plugin checkbox by itself
    g_tileCambiato = true;
    return true;
}

// ---- Engine Tile: drawing (palette PNG in memory) ---------------------------------------------------------------
// palette: 0 transparent; colour c (0 white, 1 cold, 2 amber, 3 green, 4 red) at alpha level l (1..15) =
// 1 + c * 15 + (l - 1); 76 + (l - 1) = the dark shadow at level l
enum { TC_BIANCO = 0, TC_FREDDO, TC_AMBRA, TC_VERDE, TC_ROSSO, TC_N };
const unsigned char kTileRgb[TC_N][3] = {{255, 255, 255}, {90, 160, 255}, {255, 184, 44}, {110, 226, 130}, {255, 60, 50}};
const u32 kIdxOmbra = 1 + TC_N * 15;
const u32 kNumPalette = kIdxOmbra + 15;
const u32 kRiga = (u32)kTileW + 1;                     // filter byte + one byte a pixel
const u32 kTelaByte = kRiga * (u32)kTileH;
const u32 kPngMax = 120000;
unsigned char* g_tela = 0;             // the tile: palette indexes, PNG rows (filter byte 0 first)
unsigned char* g_luce = 0;             // glyph alpha (0..15) and colour of every pixel, before the shadow
unsigned char* g_coloreTela = 0;
unsigned char* g_png = 0;

void telaPulisci() {
    memset(g_luce, 0, (u32)kTileW * kTileH);
    memset(g_coloreTela, 0, (u32)kTileW * kTileH);
}

// a glyph of glifi.h with its top left corner at x, y; scala: its alpha x scala / 15 (15 = as drawn)
void glifo(u32 g, int x, int y, int col, u32 scala = 15) {
    if (g >= kNumGlifi) return;
    const Glifo& q = kGlifi[g];
    const unsigned char* d = kGlifiDati + q.off;
    u32 n = 0, tot = (u32)q.w * q.h;
    int cx = 0, cy = 0;                                 // column and row of pixel n (no division: none in the HMI)
    while (n < tot) {
        const u32 run = (u32)(*d >> 4) + 1;
        u32 lv = *d & 15u;
        if (scala < 15) lv = (lv * scala + 7) / 15;     // constant divisor: no division helper
        ++d;
        for (u32 i = 0; i < run && n < tot; ++i, ++n) {
            if (lv) {
                const int px = x + cx, py = y + cy;
                if (px >= 0 && py >= 0 && px < kTileW && py < kTileH) {
                    const u32 k = (u32)py * kTileW + (u32)px;
                    if (lv > g_luce[k]) { g_luce[k] = (unsigned char)lv; g_coloreTela[k] = (unsigned char)col; }
                }
            }
            if (++cx == (int)q.w) { cx = 0; ++cy; }
        }
    }
}

int larghezzaGlifo(u32 g) { return g < kNumGlifi ? kGlifi[g].w : 0; }

// the characters of a value: digits, '.', '-'; kNo = "--"
int caratteri(int v, int dec, char* b) {
    int n = 0;
    if (v == kNo) { b[n++] = '-'; b[n++] = '-'; return n; }
    bool neg = v < 0;
    int a = neg ? -v : v, d = 0;
    char r[12];
    int m = 0;
    do {
        if (dec && d == dec) r[m++] = '.';
        r[m++] = (char)('0' + a % 10);
        a /= 10;
        ++d;
    } while ((a > 0 || d <= dec) && m < 10);
    if (neg) r[m++] = '-';
    while (m) b[n++] = r[--m];
    return n;
}

u32 glifoCarattere(char c, u32 primo) { return c == '.' ? primo + 10 : c == '-' ? primo + 11 : primo + (u32)(c - '0'); }

// width of the characters: boxes of their advance + 1 px of margin each side, one after the other at the advance
int larghezzaNumero(const char* b, int n, u32 primo) {
    int w = 0;
    for (int i = 0; i < n; ++i) w += larghezzaGlifo(glifoCarattere(b[i], primo)) - 2;
    return w;
}

// characters with the left edge at x, baseline y
void numeroTile(const char* b, int n, u32 primo, int x, int y, int col) {
    int px = x - 1;
    for (int i = 0; i < n; ++i) {
        const u32 g = glifoCarattere(b[i], primo);
        glifo(g, px, y - kGlifi[g].base, col);
        px += larghezzaGlifo(g) - 2;
    }
}

enum { U_C = 0, U_V, U_HPA, U_BAR, U_GS, U_PERC };
enum { I_OLIO = 0, I_ACQUA, I_SCARICO, I_BATTERIA, I_FAP, I_RAIL, I_ARIA, I_GAS };

int coloreZona(int v, const int (&lim)[4]) {
    const int z = zona(v, lim);
    return v == kNo ? TC_BIANCO : z == 0 ? TC_FREDDO : z == 2 ? TC_ROSSO : TC_BIANCO;
}

// geometry approved 11/12 (preview "C"): cells of 142 px, icon slot 52 px (icon centred in its first 44 px),
// value at most 86 px wide (else the small digits); rows at baselines 117 / 173, a single row at 145 (12/12: 17 px lower
// than 0.1.2, so that the drawing is centred on the ring: emulator 0.1.2 measured it 17 px too high)
const int kSlot = 52, kMaxLargValore = 86, kRiga1 = 117, kRiga2 = 173, kRigaSola = 145;
const int kGapUnita = 4;

struct Cella { int icona, unita, val, dec, col; char b[12]; int n; bool piccole; int w; };

Cella cellaDi(int voce, const Valori& v) {
    Cella c;
    c.icona = -1; c.unita = U_C; c.val = kNo; c.dec = 0; c.col = TC_BIANCO;
    switch (voce) {
        case V_OLIO:
            c.icona = I_OLIO; c.val = v.olio;
            c.col = v.olio == kNo ? TC_BIANCO : v.olio < g_olioFreddo ? TC_FREDDO : v.olio >= g_olioCaldo ? TC_ROSSO : TC_BIANCO;
            break;
        case V_ACQUA:    c.icona = I_ACQUA; c.val = v.acqua; c.col = v.acqua != kNo && v.acqua < 60 ? TC_FREDDO : TC_BIANCO; break;
        case V_SCARICO:
            c.icona = I_SCARICO; c.val = v.scarico; c.col = coloreZona(v.scarico, kLim_exhaust);
            if (v.rigen == 1 && c.col == TC_BIANCO) c.col = TC_AMBRA;              // regeneration running
            break;
        case V_BATTERIA: c.icona = I_BATTERIA; c.unita = U_V; c.val = v.volt; c.dec = 1; break;
        case V_FILTRO:   c.icona = I_FAP; c.unita = U_HPA; c.val = v.filtro; if (v.rigen == 1) c.col = TC_AMBRA; break;
        case V_RAIL:     c.icona = I_RAIL; c.unita = U_BAR; c.val = v.rail; break;
        case V_ARIA:     c.icona = I_ARIA; c.unita = U_GS; c.val = v.aria; break;
        case V_GAS:      c.icona = I_GAS; c.unita = U_PERC; c.val = v.gas; break;
        default: break;
    }
    c.n = caratteri(c.val, c.dec, c.b);
    c.piccole = false;
    c.w = larghezzaNumero(c.b, c.n, G_CHAR0) + kGapUnita + larghezzaGlifo(G_UNITA0 + (u32)c.unita);
    if (c.w > kMaxLargValore) {
        c.piccole = true;
        c.w = larghezzaNumero(c.b, c.n, G_CHARP0) + kGapUnita + larghezzaGlifo(G_UNITAP0 + (u32)c.unita);
    }
    return c;
}

void disegnaCella(const Cella& c, int x0, int base) {
    if (c.icona >= 0) {
        const u32 gi = G_ICONA0 + (u32)c.icona;
        glifo(gi, x0 + (kSlot - 8) / 2 - kGlifi[gi].w / 2, base - 12 - kGlifi[gi].h / 2, c.col);
    }
    const int x = x0 + kSlot;
    numeroTile(c.b, c.n, c.piccole ? (u32)G_CHARP0 : (u32)G_CHAR0, x, base, c.col);
    const u32 gu = (c.piccole ? (u32)G_UNITAP0 : (u32)G_UNITA0) + (u32)c.unita;
    glifo(gu, x + larghezzaNumero(c.b, c.n, c.piccole ? (u32)G_CHARP0 : (u32)G_CHAR0) + kGapUnita, base - kGlifi[gu].base, c.col);
}

// warm-up arc (approved 11/12, preview "A"): 15 segments lit with the oil from 40 to 90 C in the colour of the state;
// all lit only when ready (green) or too hot (red); the others dim white
int g_arcoAccese = 0, g_arcoColore = 0;

void statoArco(const Valori& v) {
    const int st = statoMotore(v);
    static const int kCol[5] = {TC_BIANCO, TC_FREDDO, TC_AMBRA, TC_VERDE, TC_ROSSO};
    g_arcoColore = kCol[st];
    if (st == ST_NODATA) { g_arcoAccese = 0; return; }
    if (st == ST_READY || st == ST_HOT) { g_arcoAccese = kArcoN; return; }
    int a = (v.olio - 40) * kArcoN;                    // round(p x 15), p = (oil - 40) / 50 in 0.06 .. 0.85
    a = a <= 0 ? 0 : (a + 25) / 50;                    // constant divisor
    const int massimo = (kArcoN * 85 + 50) / 100;      // 13 of 15
    if (a < 1) a = 1;
    if (a > massimo) a = massimo;
    g_arcoAccese = a;
}

// the tile picture of the values, as palette indexes (with the shadow of the stock tiles: dark, 1 px down)
void disegnaTile(const Valori& v) {
    telaPulisci();
    statoArco(v);
    // the whole drawing centred on the ring (tile y 103.5, measured 12/12): with 3-4 values arc + two rows already are;
    // with 1-2 values (one row at 145) the arc comes 28 px lower, with none the arc alone 51 px lower
    const int dy = g_nTile == 0 ? 51 : g_nTile <= 2 ? 28 : 0;
    for (int k = 0; k < kArcoN; ++k) {
        if (k < g_arcoAccese) glifo(G_ARCO0 + (u32)k, kArcoX[k], kArcoY[k] + dy, g_arcoColore);
        else glifo(G_ARCO0 + (u32)k, kArcoX[k], kArcoY[k] + dy, TC_BIANCO, 3);     // 55/255 of white
    }
    bool filtroInTile = false;
    for (u32 k = 0; k < g_nTile; ++k) if (g_tile[k] == V_FILTRO) filtroInTile = true;
    if (v.rigen == 1 && !filtroInTile) glifo(G_DPF, 160 - kGlifi[G_DPF].w / 2, 51 + dy, TC_AMBRA);  // 34 + 17
    // cells: n = 1 centred; 2 side by side; 3 = two on top + one centred below; 4 = 2 x 2
    Cella c[kMaxTile];
    int cx[kMaxTile], base[kMaxTile];
    for (u32 k = 0; k < g_nTile; ++k) c[k] = cellaDi(g_tile[k], v);
    for (u32 k = 0; k < g_nTile; ++k) {
        if (g_nTile == 1) { cx[k] = 160; base[k] = kRigaSola; }
        else if (g_nTile == 2) { cx[k] = k == 0 ? 85 : 235; base[k] = kRigaSola; }
        else if (g_nTile == 3 && k == 2) { cx[k] = 160; base[k] = kRiga2; }
        else { cx[k] = (k & 1) ? 235 : 85; base[k] = k < 2 ? kRiga1 : kRiga2; }
    }
    // the two cells one above the other share the icon column and the value column
    int x0[kMaxTile];
    int sinistra = 10000, destra = -10000;
    for (u32 k = 0; k < g_nTile; ++k) {
        int larg = 0;
        for (u32 j = 0; j < g_nTile; ++j) if (cx[j] == cx[k] && c[j].w > larg) larg = c[j].w;
        x0[k] = cx[k] - (kSlot + larg) / 2;
        const int wIcona = c[k].icona >= 0 ? kGlifi[G_ICONA0 + (u32)c[k].icona].w : 0;
        const int l = x0[k] + (kSlot - 8) / 2 - wIcona / 2, r = x0[k] + kSlot + c[k].w;
        if (l < sinistra) sinistra = l;
        if (r > destra) destra = r;
    }
    // the values as a whole centred on the ring: the halves differ with the values shown (12/12). Ring centre measured on
    // the emulator at screen x 640.5 = tile x 160.5; the edges above are glyph boxes (1 px of margin): +1 puts the ink there
    const int dx = g_nTile ? kTileW / 2 + 1 - (sinistra + destra) / 2 : 0;
    for (u32 k = 0; k < g_nTile; ++k) disegnaCella(c[k], x0[k] + dx, base[k]);
    for (int y = 0; y < kTileH; ++y) {
        unsigned char* r = g_tela + (u32)y * kRiga;
        r[0] = 0;
        for (int x = 0; x < kTileW; ++x) {
            const u32 k = (u32)y * kTileW + (u32)x;
            const u32 l = g_luce[k];
            if (l) { r[1 + x] = (unsigned char)(1 + g_coloreTela[k] * 15 + (l - 1)); continue; }
            const u32 sopra = y > 0 ? g_luce[k - kTileW] : 0;           // shadow: the glyph 1 px higher, 45 %
            const u32 o = (sopra * 7) >> 4;
            r[1 + x] = o ? (unsigned char)(kIdxOmbra + o - 1) : 0;
        }
    }
}

// ---- PNG (fixed-code deflate, runs at distance 1), as Meteo Tile ----------------------------------------------------
struct Bit { unsigned char* out; u32 n, cap, acc, quanti; };
void bitMetti(Bit& b, u32 valore, u32 quanti) {
    b.acc |= valore << b.quanti;
    b.quanti += quanti;
    while (b.quanti >= 8) { if (b.n < b.cap) b.out[b.n] = (unsigned char)b.acc; ++b.n; b.acc >>= 8; b.quanti -= 8; }
}
void bitCodice(Bit& b, u32 codice, u32 quanti) {
    u32 r = 0;
    for (u32 i = 0; i < quanti; ++i) r |= ((codice >> i) & 1u) << (quanti - 1 - i);
    bitMetti(b, r, quanti);
}
void deflateSimbolo(Bit& b, u32 s) {
    if (s < 144) bitCodice(b, 0x30 + s, 8);
    else if (s < 256) bitCodice(b, 0x190 + (s - 144), 9);
    else if (s < 280) bitCodice(b, s - 256, 7);
    else bitCodice(b, 0xC0 + (s - 280), 8);
}
const unsigned short kLunBase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
const unsigned char  kLunBit[29]  = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
u32 crc32Agg(u32 crc, const unsigned char* p, u32 n) {
    for (u32 i = 0; i < n; ++i) {
        crc ^= p[i];
        for (u32 k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc;
}
void be32(unsigned char* p, u32 v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }
u32 chiudiPezzo(unsigned char* out, const char* tipo, u32 nDati) {
    be32(out, nDati);
    memcpy(out + 4, tipo, 4);
    be32(out + 8 + nDati, crc32Agg(0xFFFFFFFFu, out + 4, 4 + nDati) ^ 0xFFFFFFFFu);
    return 12 + nDati;
}

u32 telaInPng() {
    unsigned char* o = g_png;
    static const unsigned char firma[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
    memcpy(o, firma, 8);
    u32 n = 8;
    unsigned char* d = o + n + 8;
    be32(d, (u32)kTileW); be32(d + 4, (u32)kTileH); d[8] = 8; d[9] = 3; d[10] = 0; d[11] = 0; d[12] = 0;
    n += chiudiPezzo(o + n, "IHDR", 13);
    d = o + n + 8;
    memset(d, 0, 3 * kNumPalette);
    for (u32 c = 0; c < TC_N; ++c) for (u32 l = 0; l < 15; ++l) memcpy(d + 3 * (1 + c * 15 + l), kTileRgb[c], 3);
    for (u32 l = 0; l < 15; ++l) { d[3 * (kIdxOmbra + l)] = 10; d[3 * (kIdxOmbra + l) + 1] = 14; d[3 * (kIdxOmbra + l) + 2] = 18; }
    n += chiudiPezzo(o + n, "PLTE", 3 * kNumPalette);
    d = o + n + 8;
    d[0] = 0;
    for (u32 c = 0; c < TC_N; ++c) for (u32 l = 0; l < 15; ++l) d[1 + c * 15 + l] = (unsigned char)((l + 1) * 17);
    for (u32 l = 0; l < 15; ++l) d[kIdxOmbra + l] = (unsigned char)((l + 1) * 17);
    n += chiudiPezzo(o + n, "tRNS", kNumPalette);
    d = o + n + 8;
    Bit b = { d, 0, kPngMax - n - 8 - 16, 0, 0 };
    bitMetti(b, 0x78, 8); bitMetti(b, 0x01, 8);
    bitMetti(b, 1, 1); bitMetti(b, 1, 2);
    const unsigned char* t = g_tela;
    u32 s1 = 1, s2 = 0;
    for (u32 i = 0; i < kTelaByte; ++i) { s1 += t[i]; if (s1 >= 65521) s1 -= 65521; s2 += s1; if (s2 >= 65521) s2 -= 65521; }
    u32 i = 0;
    while (i < kTelaByte) {
        deflateSimbolo(b, t[i]);
        u32 uguali = 0;
        while (i + 1 + uguali < kTelaByte && t[i + 1 + uguali] == t[i]) ++uguali;
        ++i;
        while (uguali >= 3) {
            u32 lun = uguali > 258 ? 258 : uguali;
            if (uguali - lun > 0 && uguali - lun < 3) lun = uguali - 3;
            u32 k = 28;
            while (kLunBase[k] > lun) --k;
            deflateSimbolo(b, 257 + k);
            if (kLunBit[k]) bitMetti(b, lun - kLunBase[k], kLunBit[k]);
            bitCodice(b, 0, 5);
            i += lun; uguali -= lun;
        }
    }
    deflateSimbolo(b, 256);
    if (b.quanti) bitMetti(b, 0, 8 - b.quanti);
    if (b.n + 4 > b.cap) return 0;
    be32(d + b.n, (s2 << 16) | s1);
    n += chiudiPezzo(o + n, "IDAT", b.n + 4);
    n += chiudiPezzo(o + n, "IEND", 0);
    return n;
}

// ---- Engine Tile: sending ----------------------------------------------------------------------------------------
u32 g_tileMs = 0, g_tileInviate = 0, g_tileStat = 0;
unsigned char g_tileFirma[64];         // what the tile shows now: the values drawn (sent again only when it changes)
u32 g_nFirma = 0;

u32 g_statTileDisegnoMaxMs = 0, g_statTileInvioMaxMs = 0;   // 0.1.9: slowest tile drawing and tile sending in 30 s

void mandaTile(const Valori& v, u32 ora) {
    if (!g_tela || !g_png) return;
    unsigned char firma[64];
    u32 nf = 0;
    statoArco(v);
    int vals[V_N] = {v.olio, v.acqua, v.scarico, v.volt, 0, v.filtro, v.rail, v.aria, v.gas};
    firma[nf++] = (unsigned char)g_nTile;
    firma[nf++] = (unsigned char)g_arcoAccese;
    firma[nf++] = (unsigned char)g_arcoColore;
    firma[nf++] = (unsigned char)(v.rigen == 1 ? 1 : 0);
    for (u32 k = 0; k < g_nTile; ++k) {
        const int x = vals[g_tile[k]];
        firma[nf++] = (unsigned char)g_tile[k];
        memcpy(firma + nf, &x, 4); nf += 4;
    }
    bool uguale = nf == g_nFirma;
    for (u32 i = 0; uguale && i < nf; ++i) if (firma[i] != g_tileFirma[i]) uguale = false;
    if (!g_tileCambiato && uguale) return;
    if (g_tileMs && ora - g_tileMs < (nostroAschermo() ? kTileDietroMs : kTileMinMs) && !g_tileCambiato) return;
    const u32 td0 = adessoMs();
    disegnaTile(v);
    const u32 n = telaInPng();
    const u32 td = adessoMs() - td0;
    if (td > g_statTileDisegnoMaxMs) g_statTileDisegnoMaxMs = td;
    if (!n) { scriviLog("tile: PNG bigger than %u bytes, not sent", kPngMax); return; }
    bmw::Map<unsigned, bmw::Variant> colonne[4];
    bmw::DataTableBase tabella(colonne, 4);
    { bmw::Variant& c = colonne[0][0]; delete c.m_obj; c.m_obj = new bmw::DatiImmagineVariant(g_png, n); }
    { bmw::Variant& c = colonne[1][0]; delete c.m_obj; c.m_obj = new bmw::ImmagineVariant(kIdVuoto); }
    { bmw::Variant& c = colonne[2][0]; delete c.m_obj; c.m_obj = new bmw::TestoVariant(" "); }
    { bmw::Variant& c = colonne[3][0]; delete c.m_obj; c.m_obj = new bmw::TestoVariant(" "); }
    const u32 tu0 = adessoMs();
    g_app->updateModel(kPadModello, tabella);
    const u32 tu = adessoMs() - tu0;
    if (tu > g_statTileInvioMaxMs) g_statTileInvioMaxMs = tu;
    memcpy(g_tileFirma, firma, nf);
    g_nFirma = nf;
    g_tileMs = ora;
    g_tileCambiato = false;
    ++g_tileStat;
    if (g_tileInviate++ < 3) scriviLog("tile: picture of %u bytes sent to model %u (send no. %u)", n, kPadModello, g_tileInviate);
}

// ---- files checked every few seconds ------------------------------------------------------------------------------
u32 g_ultimiFile = 0;
int g_temaForzato = -1;

void controllaFile(u32 ora) {
    if (g_ultimiFile && ora - g_ultimiFile < kOgniFileMs) return;
    g_ultimiFile = ora;
    int v[16];
    int n = leggiNumeri(kTemaForz, v, 1);
    int t = n == 1 && (v[0] == 0 || v[0] == 1) ? v[0] : -1;
    if (t != g_temaForzato) { g_temaForzato = t; scriviLog("theme forced: %d", t); }
    n = leggiNumeri(kFileProva, v, 16);
    if (n == 14) {
        if (!g_haProva) scriviLog("TEST values from %s", kFileProva);
        g_haProva = true;
        Valori& p = g_prova;
        p.olio = v[0]; p.acqua = v[1]; p.scarico = v[2]; p.volt = v[3]; p.turbo = v[4]; p.rail = v[5]; p.aria = v[6];
        p.gas = v[7]; p.filtro = v[8]; p.rigen = v[9]; p.ambiente = v[10]; p.coppia = v[11]; p.giri = v[12]; p.diesel = v[13];
        if (p.diesel == 0 || p.diesel == 1) g_carburante = p.diesel ? 6 : 1;
    } else if (g_haProva) {
        g_haProva = false;
        scriviLog("TEST values: off (%s has %d numbers, 14 needed)", kFileProva, n);
    }
}

int temaDaValori(const Auto& a) {
    if (g_temaForzato == 0 || g_temaForzato == 1) return g_temaForzato;
    return a.haModo && a.modo == 4 ? 1 : 0;
}

void leggiSoglie() {
    int v[4];
    int n = leggiNumeri(kFileSoglie, v, 4);
    if (n != 4) return;
    if (v[0] >= 20 && v[0] < v[1] && v[1] < v[2] && v[2] <= 160 && v[3] >= 20 && v[3] <= 120) {
        g_olioFreddo = v[0]; g_olioPronto = v[1]; g_olioCaldo = v[2]; g_acquaPronta = v[3];
        scriviLog("thresholds from %s: oil cold < %d, ready >= %d, hot >= %d; coolant ready >= %d", kFileSoglie, v[0], v[1], v[2], v[3]);
    } else scriviLog("thresholds in %s NOT used (need 4 numbers: oil cold < oil ready < oil hot <= 160, coolant 20..120)", kFileSoglie);
}

// ---- tick ------------------------------------------------------------------------------------------------------------
u32 g_tick = 0, g_tickMaxMs = 0, g_inizio = 0, g_ultimaStat = 0;
bool g_sano = false;
int g_carburanteVisto = -2;

void statistiche(u32 ora, const Valori& v) {
    if (ora - g_ultimaStat < kOgniStatMs) return;
    g_ultimaStat = ora;
    scriviLog("30 s: ticks %u (slowest %u ms) page %d %s (on screen: menu %d pages %d%d%d tile page %d) theme %d | pictures %u ids %u (%u ms, slowest %u ms) | tile sent %u (drawing %u ms, sending %u ms at most) | oil %d coolant %d exhaust %d volts %d boost %d rail %d filter %d regen %d fuel %d state %d | car values file: taken %u, new values %u, refused %u",
              g_tick, g_tickMaxMs, g_pagina, g_visRiserva ? "(sent always: no notification)" : paginaDaAggiornare() ? "on screen" : "off screen",
              g_visMenu, g_visPagina[0], g_visPagina[1], g_visPagina[2], g_visSpunte, g_tema, g_statImmagini, g_statId, g_statUpdMs, g_statUpdMaxMs,
              g_tileStat, g_statTileDisegnoMaxMs, g_statTileInvioMaxMs, v.olio, v.acqua, v.scarico, v.volt,
              v.turbo, v.rail, v.filtro, v.rigen, g_carburante, statoMotore(v), g_cdsLetture, g_cdsNuovi, g_cdsScartati);
    g_cdsLetture = 0; g_cdsNuovi = 0; g_cdsScartati = 0;
    g_tick = 0; g_tickMaxMs = 0; g_statImmagini = 0; g_statId = 0; g_tileStat = 0;
    g_statUpdMs = 0; g_statUpdMaxMs = 0; g_statTileDisegnoMaxMs = 0; g_statTileInvioMaxMs = 0;
}

// 0.1.5: once a second "<count> <rpm> <test>" for the launcher of the reader (see kFileMotoreVivo), as MINI Sport Plus
// 0.9.10. Only the car's revs say "engine running"; with the TEST file .prova the revs written are those of the test
// (its 13th number) and <test> is 1, which the launcher never takes as an engine running.
u32 g_motoreVivo = 0, g_motoreVivoMs = 0;

void scriviMotoreVivo(u32 ora) {
    if (g_motoreVivoMs && ora - g_motoreVivoMs < kOgniMotoreVivoMs) return;
    g_motoreVivoMs = ora;
    int v[3];
    v[0] = (int)(++g_motoreVivo & 0x3FFFFFFF);
    if (g_haProva) v[1] = g_prova.giri == kNo ? 0 : limita(g_prova.giri, 0, 9999);
    else v[1] = g_auto.haGiri ? limita(g_auto.giri, 0, 9999) : 0;
    v[2] = g_haProva ? 1 : 0;
    scriviNumeri(kFileMotoreVivo, v, 3);
}

int g_threadHmi = -1;                                                // the thread of onInit (the HMI thread)

struct Giro { void** vptr; };
Giro  g_giro;
void* g_giroVtbl[5];

void giroNoop(void*) {}

void giroRun(void*) {
    if (!g_app || g_finito) return;
    const u32 ora = adessoMs();
    g_aggiornamenti = 0;
    g_msTick = 0;
    ++g_tick;
    static bool threadScritto = false;      // 0.1.9: is the tick on the HMI thread?
    if (!threadScritto) { threadScritto = true; scriviLog("tick: on thread %d (onInit on thread %d)", pthread_self(), g_threadHmi); }
    leggiFileCds(ora);                      // 0.1.10: car values from EnginePlusData (was: CDS registration at tick 15)
    leggiValori();
    controllaFile(ora);
    scriviMotoreVivo(ora);
    leggiDme(ora);
    if (g_carburante != g_carburanteVisto) {
        g_carburanteVisto = g_carburante;
        scriviLog("fuel type %d: %s pages", g_carburante, benzina() ? "petrol" : "diesel");
        testiMenu();
        for (int p = 0; p < 3; ++p) sfondoPagina(p);
        dimenticaTutto();
    }
    const int tema = temaDaValori(g_auto);
    if (tema != g_tema) {
        scriviLog("theme %s", tema ? "SPORT" : "MID/GREEN");
        g_tema = tema;
        for (int p = 0; p < 3; ++p) sfondoPagina(p);
        dimenticaTutto();
    }
    const Valori v = valoriDa(g_auto);
    if (v.turbo != kNo && (g_picco == kNo || v.turbo > g_picco)) g_picco = v.turbo;
    controllaRiserva(ora);
    if (g_visRinfresca) { g_visRinfresca = 0; dimenticaTutto(); }
    if (paginaDaAggiornare(PAG_MOTORE)) paginaMotore(v);
    if (paginaDaAggiornare(PAG_TURBO))  paginaTurbo(v);
    if (paginaDaAggiornare(PAG_TERZA))  paginaTerza(v);
    mandaTile(v, ora);
    statistiche(ora, v);
    if (!g_sano && ora - g_inizio > kSecondiSano * 1000) {
        g_sano = true;
        int zero = 0;
        scriviNumeri(kAvvii, &zero, 1);
        scriviNumeri(kAvviiFlash, &zero, 1);
        char suChiavetta[192];
        if (avviiSuChiavetta(suChiavetta, sizeof(suChiavetta))) scriviNumeri(suChiavetta, &zero, 1);
        scriviLog("%u s running: start counted as good", kSecondiSano);
    }
    const u32 durata = adessoMs() - ora;
    if (durata > g_tickMaxMs) g_tickMaxMs = durata;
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

// ---- press on the Engine Tile: the MINI Connected menu, as the stock tile and Meteo Tile --------------------------------
// Emulator 12/12: an hmiAction of the plugin to the stock state 50 is not executed ("HMIACTION ... target=50", nothing
// opens). Meteo Tile's method (in the car since Meteo Tile 0.5), copied as it is: the pad has a raAction; with
// asyncCallbacks no the HMI calls the handler on its own thread at the release of the knob, and the handler calls
// CHmiStateManager::requestState(50, true, false) as CHmiCDrPadController does (vtable slot 7, 0x18399b8, of
// CHmiStateManager, vtable 0x37b0400), after checking the HMI build (two exported vtables), the vtable, the slot and the
// first 32 bytes of requestState. Anything different: nothing done, written in the log.
const u32 kAzionePad = 25;
const u32 kStatoMiniConnected = 50;
const u32 kVtblStateManager = 0x37b0400, kIndRequestState = 0x18399b8;
const u32 kCodiceRequestState[8] = { 0xe92d4ff0, 0xe28db020, 0xe59f4b68, 0xe24dd0ac, 0xe50b30a0, 0xe59f3b60, 0xe08f4004, 0xe1a05000 };
const char* const kFileNoClick = "/var/opt/engineplus.noclick";      // if it exists, a press does nothing

bool codiceUguale(u32 indirizzo, const u32* atteso) {
    const volatile u32* c = reinterpret_cast<const volatile u32*>(indirizzo);
    for (u32 i = 0; i < 8; ++i) if (c[i] != atteso[i]) return false;
    return true;
}

// the identity of the HMI before any call to its code: two exported vtables (chi = prefix of the log lines)
bool hmiVerificato(const char* chi) {
    void* const tutti = (void*)-2;                    // RTLD_DEFAULT on QNX
    u32 vtComm = (u32)(unsigned long)dlsym(tutti, "_ZTV17CLocalCommAdapter");
    u32 vtCasella = (u32)(unsigned long)dlsym(tutti, "_ZTV16ManagedPluginApp");
    scriviLog("%s: HMI check: vtable CLocalCommAdapter %08x (wanted 03855cf8), ManagedPluginApp %08x (wanted 03855a08)", chi, vtComm, vtCasella);
    if (vtComm != 0x3855cf8 || vtCasella != 0x3855a08) { scriviLog("%s: not HmiMain3D ID5_2111-540-2142A Build 28: nothing done", chi); return false; }
    return true;
}

// the service registered as StaticClassProxy under that name (the object is at +4 of the proxy), 0 if not found
void* trovaServizio(const char* nomeServizio, const char* chi) {
    void* const tutti = (void*)-2;
    typedef void* (*FnManager)();
    typedef void* (*FnGetManager)(void*);
    typedef void* (*FnStringa)(void*, const char*);
    typedef void (*FnFineStringa)(void*);
    typedef void* (*FnTrovaProxy)(void*, const void*);
    FnManager prendiManager = reinterpret_cast<FnManager>(dlsym(tutti, "_ZN9hmiplugin16getPluginManagerEv"));
    FnGetManager prendiNucleo = reinterpret_cast<FnGetManager>(dlsym(tutti, "_ZN9hmiplugin17CHmiPluginManager10getManagerEv"));
    FnStringa stringa = reinterpret_cast<FnStringa>(dlsym(tutti, "_ZN4capu6StringC1EPKc"));
    FnFineStringa fineStringa = reinterpret_cast<FnFineStringa>(dlsym(tutti, "_ZN4capu6StringD1Ev"));
    FnTrovaProxy trovaProxy = reinterpret_cast<FnTrovaProxy>(dlsym(tutti, "_ZN15PluginFramework13PluginManager13findRealProxyERKN4capu6StringE"));
    scriviLog("%s: functions %p %p %p %p %p", chi, (void*)prendiManager, (void*)prendiNucleo, (void*)stringa, (void*)fineStringa, (void*)trovaProxy);
    if (!prendiManager || !prendiNucleo || !stringa || !fineStringa || !trovaProxy) { scriviLog("%s: a function is missing: nothing done", chi); return 0; }
    void* manager = prendiManager();
    void* nucleo = manager ? prendiNucleo(manager) : 0;
    scriviLog("%s: plugin manager %p, PluginManager %p", chi, manager, nucleo);
    if (!nucleo) { scriviLog("%s: no PluginManager: nothing done", chi); return 0; }
    u32 nome[8];                                      // capu::String (16 bytes), with room to spare
    memset(nome, 0, sizeof(nome));
    stringa(nome, nomeServizio);
    void* proxy = trovaProxy(nucleo, nome);
    fineStringa(nome);
    scriviLog("%s: proxy %s %p", chi, nomeServizio, proxy);
    if (!proxy || ((u32)(unsigned long)proxy & 3)) { scriviLog("%s: no proxy: nothing done", chi); return 0; }
    void* servizio = *reinterpret_cast<void* volatile*>(reinterpret_cast<char*>(proxy) + 4);
    if (!servizio || ((u32)(unsigned long)servizio & 3)) { scriviLog("%s: no object in the proxy: nothing done", chi); return 0; }
    return servizio;
}

void apriMiniConnected() {
    if (!hmiVerificato("click")) return;
    if (!codiceUguale(kIndRequestState, kCodiceRequestState)) { scriviLog("click: the code of requestState is not the expected one: nothing done"); return; }
    void* gestore = trovaServizio("IHmiStateManager", "click");
    if (!gestore) return;
    u32 vt = *reinterpret_cast<volatile u32*>(gestore);
    u32 slot = (vt && !(vt & 3)) ? reinterpret_cast<const volatile u32*>(vt)[7] : 0;
    scriviLog("click: state manager %p, vtable %08x (wanted %08x), slot 7 %08x (wanted %08x)", gestore, vt, kVtblStateManager, slot, kIndRequestState);
    if (vt != kVtblStateManager || slot != kIndRequestState) { scriviLog("click: it is not CHmiStateManager: nothing done"); return; }
    typedef void (*FnRequestState)(void* gestore, int stato, bool a, bool b);
    scriviLog("click: BEFORE requestState(%u, true, false) on thread %d", kStatoMiniConnected, pthread_self());
    reinterpret_cast<FnRequestState>(kIndRequestState)(gestore, (int)kStatoMiniConnected, true, false);
    scriviLog("click: AFTER requestState");
}

bool padPremuto(void*, const bmw::Parcel&) {
    int t = pthread_self();
    scriviLog("click: tile pressed (action callback on thread %d)", t);
    if (access(kFileNoClick, F_OK_Q) == 0) { scriviLog("click: switched off by %s", kFileNoClick); return true; }
    if (!g_app || g_finito) return true;
    if (t != g_threadHmi) { scriviLog("click: not on the HMI thread (onInit on thread %d, asyncCallbacks must be no): nothing done", g_threadHmi); return true; }
    scriviLog("click: on the HMI thread, at the release of the knob: opening now");
    apriMiniConnected();
    return true;
}

// ---- life cycle ----------------------------------------------------------------------------------------------
bool appOnInit(bmw::PluginApp* self) {
    for (u32 i = 0; i < PAG_N; ++i) {
        bmw::DelegatoAzione d;
        d.oggetto = (void*)(unsigned long)(kAzioneScelta0 + i);
        d.funzione = &sceltaMenu;
        self->addHandler(kAzioneScelta0 + i, d);
    }
    for (u32 i = 0; i < V_N; ++i) {
        if (i == V_STATO) continue;    // no checkbox
        bmw::DelegatoAzione d;
        d.oggetto = (void*)(unsigned long)(kAzioneSpunta0 + i);
        d.funzione = &cambiaSpunta;
        self->addHandler(kAzioneSpunta0 + i, d);
    }
    {
        bmw::DelegatoAzione d;
        d.oggetto = self;
        d.funzione = &padPremuto;
        self->addHandler(kAzionePad, d);
        g_threadHmi = pthread_self();
        scriviLog("click: handler of raAction %u added (init on thread %d)", kAzionePad, g_threadHmi);
    }
    {   // 0.1.6: VISIBLE notification of the pages; 0.1.7: object = state id (never null), also menu 100 and page 113
        const u32 stati[5] = {kStatoMenu, kStatoPagina[0], kStatoPagina[1], kStatoPagina[2], kStatoSpunte};
        for (u32 i = 0; i < 5; ++i) {
            bmw::DelegatoAzione d;
            d.oggetto = (void*)(unsigned long)stati[i];
            d.funzione = &paginaVisibile;
            self->addHandler(stati[i], kNotificaVisibile, d);
        }
        scriviLog("pages: VISIBLE handlers of states %u %u %u %u %u added", stati[0], stati[1], stati[2], stati[3], stati[4]);
    }
    bool ok = self->onInit();
    scriviLog("onInit base -> %d", (int)ok);
    g_inizio = g_ultimaStat = adessoMs();
    leggiTile();
    leggiSoglie();
    for (u32 p = 0; p < kNumPezzi; ++p) { g_idMostrato[p] = 0; g_xMostrato[p] = kPezzi[p].x; g_yMostrato[p] = kPezzi[p].y; }
    controllaFile(g_inizio);
    g_tema = temaDaValori(g_auto);
    testiMenu();
    mostraSpunte();
    for (int p = 0; p < 3; ++p) sfondoPagina(p);
    g_carburanteVisto = g_carburante;
    g_tela = (unsigned char*)malloc(kTelaByte);
    g_luce = (unsigned char*)malloc((u32)kTileW * kTileH);
    g_coloreTela = (unsigned char*)malloc((u32)kTileW * kTileH);
    g_png = (unsigned char*)malloc(kPngMax);
    if (!g_tela || !g_luce || !g_coloreTela || !g_png) scriviLog("tile: no memory, the tile stays as it is");
    mandaTile(valoriDa(g_auto), g_inizio);
    avviaGiro(self);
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

// start count: RAM, flash and stick; false = the plugin stays off (too many short starts, or the count cannot be kept)
bool contaAvvio(int* numero) {
    int avvii = 0, avviiChiavetta = 0;
    leggiNumeri(kAvvii, &avvii, 1);
    char suChiavetta[192];
    bool chiavetta = avviiSuChiavetta(suChiavetta, sizeof(suChiavetta));
    if (chiavetta) leggiNumeri(suChiavetta, &avviiChiavetta, 1);
    int avviiFlash = 0;
    int cFlash = leggiNumeri(kAvviiFlash, &avviiFlash, 1);
    scriviLog("start count: RAM %d, flash %s %d, stick %s %d", avvii, cFlash < 0 ? "(no file)" : kAvviiFlash, avviiFlash,
              chiavetta ? suChiavetta : "(no stick)", avviiChiavetta);
    if (avviiChiavetta > avvii) avvii = avviiChiavetta;
    if (avviiFlash > avvii) avvii = avviiFlash;
    if (avvii >= (int)kMaxAvvii) {
        scriviLog("off: %d starts without reaching %u s (delete %s, %s and %s to try again)", avvii, kSecondiSano, kAvvii, kAvviiFlash,
                  chiavetta ? suChiavetta : "<stick>/nbt-evo-apps/EnginePlus.avvii");
        return false;
    }
    int prossimo = avvii + 1;
    scriviNumeri(kAvvii, &prossimo, 1);
    if (chiavetta) scriviNumeri(suChiavetta, &prossimo, 1);
    {
        int riletto = -1;
        scriviNumeri(kAvviiFlash, &prossimo, 1);
        int c = leggiNumeri(kAvviiFlash, &riletto, 1);
        bool tenuto = c == 1 && riletto == prossimo;
        scriviLog("start count in flash: wrote %d, read back %d (%s)", prossimo, riletto, tenuto ? "kept" : "NOT kept");
        if (!tenuto && !chiavetta) { scriviLog("off: the start count can be kept neither in flash nor on a stick"); return false; }
    }
    *numero = prossimo;
    return true;
}

bmw::PluginApp* creaApp(bmw::IDispatcher& dispatcher, const char* name, const bmw::Bundle& params, const bmw::Bundle& config) {
    scriviLog("create(%s) %s %s (build %s)", name ? name : "(null)", NOME_PLUGIN, VERSIONE, BUILD);
    if (access(kDisable, F_OK_Q) == 0) { scriviLog("off: %s exists", kDisable); return 0; }
    int prossimo = 0;
    if (!contaAvvio(&prossimo)) return 0;
    if (g_app) { scriviLog("create: already created"); return 0; }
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
    scriviLog("create: app %p, start no. %d", (void*)app, prossimo);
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
