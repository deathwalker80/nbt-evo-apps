// ---- screen ------------------------------------------------------------------------------------------------
u32 g_statImmagini = 0, g_statId = 0, g_statPos = 0;

void mostraImmagine(u32 modello, const unsigned char* blocco) {
    if (!blocco) return;
    u32 n; memcpy(&n, blocco, 4);
    unsigned char spazio[64] __attribute__((aligned(8)));
    memset(spazio, 0, sizeof(spazio));
    bmw::Image* img = new (spazio) bmw::Image(blocco + 4, n);
    g_app->updateModel(modello, *img);
    // bmw::Image exports no destructor: its two members are destroyed by hand
    reinterpret_cast<bmw::BufferStream*>(spazio + 4)->~BufferStream();
    reinterpret_cast<bmw::BasicString<char>*>(spazio)->~BasicString();
    ++g_statImmagini;
}

bool mostraFile(u32 modello, const char* nome) {
    unsigned char* b = bloccoDaFile(nome);
    if (!b) return false;
    u32 n; memcpy(&n, b, 4);
    scriviLog("%s: %u bytes sent to model %u", nome, n, modello);
    mostraImmagine(modello, b);
    free(b);
    return true;
}

u32 g_aggiornamenti = 0;               // pictures + positions sent in this tick

void proprietaInt(u32 componente, u32 proprieta, int v) {
    unsigned char spazio[256] __attribute__((aligned(8)));
    memset(spazio, 0, sizeof(spazio));
    bmw::Parcel* p = new (spazio) bmw::Parcel(v);
    g_app->setProperty(componente, proprieta, *p);
    parcelDistruggi(spazio);
    ++g_statPos;
}

// what every piece shows now: picture id and position (0 / -99999 = unknown, sent again)
const int kSconosciuta = -99999;
u32 g_idMostrato[kNumPezzi];
int g_xMostrato[kNumPezzi], g_yMostrato[kNumPezzi];

u32 g_idSconosciuti = 0;
u32 g_msTick = 0;                                   // 0.1.9: ms spent in picture updates in this tick
u32 g_statUpdMs = 0, g_statUpdMaxMs = 0;            // 0.1.9: in 30 s, total ms in picture updates and slowest one

void metti(u32 pezzo, u32 id) {
    if (pezzo >= kNumPezzi || g_idMostrato[pezzo] == id) return;
    if ((id < kIdPrimo || id > kIdUltimo) && id != kIdVuoto) {
        if (g_idSconosciuti++ < 5) scriviLog("picture id %u unknown (piece %u)", id, pezzo);
        return;
    }
    if (g_aggiornamenti >= kMaxAggiornamenti || g_msTick >= kBudgetTickMs) return;   // not marked as shown: sent on a next tick
    ++g_aggiornamenti;
    unsigned char spazio[128] __attribute__((aligned(8)));      // as SportTest t1, whose ImageID updates worked in the car
    memset(spazio, 0, sizeof(spazio));
    bmw::ImageID* img = new (spazio) bmw::ImageID(id);
    const u32 t0 = adessoMs();
    g_app->updateModel(kPezzi[pezzo].modello, *img);
    const u32 dt = adessoMs() - t0;
    g_msTick += dt;
    g_statUpdMs += dt;
    if (dt > g_statUpdMaxMs) g_statUpdMaxMs = dt;
    g_idMostrato[pezzo] = id;
    ++g_statId;
}

void spostaX(u32 pezzo, int x) {
    if (pezzo >= kNumPezzi || g_xMostrato[pezzo] == x || g_aggiornamenti >= kMaxAggiornamenti) return;
    ++g_aggiornamenti;
    proprietaInt(kPezzi[pezzo].comp, kPropX, x);
    g_xMostrato[pezzo] = x;
}

void spostaY(u32 pezzo, int y) {
    if (pezzo >= kNumPezzi || g_yMostrato[pezzo] == y || g_aggiornamenti >= kMaxAggiornamenti) return;
    ++g_aggiornamenti;
    proprietaInt(kPezzi[pezzo].comp, kPropY, y);
    g_yMostrato[pezzo] = y;
}

