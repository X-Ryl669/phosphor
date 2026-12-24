#ifdef BOARD_TOUCH349

#include "SettingsUi.h"
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <ricmoo_qrcode.h>
#include "ClockFaces.h"
#include "../../../core/net.h"
#include "../../../core/Board.h"
#include "../../../core/state.h"
#include "../../../core/UpdateCheck.h"
#include "Gadget.h"
#include "Settings.h"
#include "Theme.h"
#include "Vfd.h"

using namespace vfd;

// ---------------------------------------------------------------------------------------------------------------------
// Items and texts
// ---------------------------------------------------------------------------------------------------------------------

enum Item : uint8_t { THEME, CLOCK, UNITS, LANG, BRIGHT, CITY, CYCLE, HOLIDAYS, NIGHT, SAVER, WAKE, PAGES, HELP, WIFI, ABOUT, ITEM_COUNT };

struct ItemText {
  const char *en, *tr, *it, *fr;                // in the list
  const char *what_en, *what_tr, *what_it, *what_fr;  // above the value
};

static const ItemText ITEMS[ITEM_COUNT] = {
  { "THEME", "TEMA", "TEMA", "THÈME", "LOOK OF EVERY PAGE", "TÜM SAYFALARIN GÖRÜNÜMÜ", "ASPETTO DI OGNI PAGINA", "APPARENCE DE CHAQUE PAGE" },
  { "CLOCK", "SAAT", "OROLOGIO", "HORLOGE", "CLOCK STYLE", "SAAT BİÇİMİ", "FORMATO ORA", "FORMATO DE L'HORLOGE" },
  { "UNITS", "BİRİM", "UNITÀ", "UNITÉS", "TEMPERATURE", "SICAKLIK", "TEMPERATURA", "TEMPÉRATURE" },
  { "LANGUAGE", "DİL", "LINGUA", "LANGUE", "TEXT ON SCREEN", "EKRANDAKİ YAZILAR", "LINGUA DEI TESTI", "TEXTE À L'ÉCRAN" },
  { "BRIGHTNESS", "PARLAKLIK", "LUMINOSITÀ", "LUMINOSITÉ", "SCREEN LIGHT", "EKRAN IŞIĞI", "LUCE SCHERMO", "LUMIÈRE DE L'ÉCRAN" },
  { "CITY", "ŞEHİR", "CITTÀ", "VILLE", "WEATHER AND TIME ZONE", "HAVA DURUMU VE SAAT DİLİMİ", "METEO E FUSO ORARIO", "MÉTÉO ET FUSEAU HORAIRE" },
  { "AUTO PAGE", "OTO SAYFA", "PAGINA AUTO", "PAGE AUTO", "AMBIENT PAGES TURN BY THEMSELVES", "SAHNELER KENDİLİĞİNDEN DÖNER", "LE SCENE CAMBIANO DA SOLE", "LES SCÈNES CHANGENT TOUTES SEULES" },
  { "HOLIDAYS", "YILBAŞI", "FESTE", "FÊTES", "WINTER LIGHTS ON THE SNOW PAGE", "KAR SAYFASINDA YILBAŞI IŞIKLARI", "LUCI DI FESTA NELLA PAGINA NEVE", "LUMIÈRES DE FÊTE SUR LA PAGE NEIGE" },
  { "NIGHT DIM", "GECE KISMA", "NOTTURNO", "VEILLE NUIT", "SCREEN DIMS AT NIGHT", "EKRAN GECE KISILIR", "SCHERMO PIÙ SCURO DI NOTTE", "ÉCRAN PLUS SOMBRE LA NUIT" },
  { "BATTERY", "PİL", "BATTERIA", "BATTERIE", "SAVER: LESS LIGHT, SLOWER SCENES", "TASARRUF: AZ IŞIK, YAVAŞ SAHNE", "RISPARMIO: MENO LUCE, SCENE LENTE", "ÉCONOMIE : MOINS DE LUMIÈRE, SCÈNES PLUS LENTES" },
  { "WAKE PAGE", "UYANIŞ SAYFASI", "RIAVVIO", "RÉVEIL", "PAGE SHOWN WHEN WAKING UP", "UYANIŞTA GÖSTERİLEN SAYFA", "PAGINA MOSTRATA AL RISVEGLIO", "PAGE AFFICHÉE AU RÉVEIL" },
  { "PAGES", "SAYFALAR", "PAGINE", "PAGES", "TAP THE NAME: SHOW OR HIDE", "İSME DOKUN: GÖSTER YA DA GİZLE", "TOCCA IL NOME: MOSTRA/NASCONDI", "TOUCHEZ LE NOM : MONTRER/CACHER" },
  { "HELP", "YARDIM", "AIUTO", "AIDE", nullptr, nullptr, nullptr, nullptr },
  { "WI-FI", "WI-FI", "WI-FI", "WI-FI", nullptr, nullptr, nullptr, nullptr },
  { "ABOUT", "HAKKINDA", "INFO", "INFOS", nullptr, nullptr, nullptr, nullptr },
};

// The tutorial, one screen per page of it. Lines fit the panel (33 glyphs at size 2).
struct HelpPage {
  const char *title_en, *title_tr, *title_it, *title_fr;
  const char *en[4], *tr[4], *it[4], *fr[4];
};

static const HelpPage HELP_PAGES[] = {
  { "GESTURES", "HAREKETLER", "GESTI", "GESTES",
    { "SWIPE LEFT/RIGHT: NEXT PAGE", "SWIPE UP/DOWN: VOLUME", "TAP OR HOLD THINGS ON SCREEN", "IN AN APP: SWIPE SIDEWAYS = BACK" },
    { "SAĞA/SOLA KAYDIR: SAYFA", "YUKARI/AŞAĞI KAYDIR: SES", "EKRANDAKİLERE DOKUN, BASILI TUT", "UYGULAMADA: YANA KAYDIR = GERİ" },
    { "SCORRI SX/DX: ALTRA PAGINA", "SCORRI SU/GIÙ: VOLUME", "TOCCA O TIENI GLI ELEMENTI", "IN APP: SCORRI DI LATO = ESCI" },
    { "GLISSER G/D : PAGE SUIVANTE", "GLISSER H/B : VOLUME", "TOUCHEZ OU MAINTENEZ À L'ÉCRAN", "DANS UNE APP : GLISSER CÔTÉ = RETOUR" } },
  { "CLOCK", "SAAT", "OROLOGIO", "HORLOGE",
    { "BELL: THE NEXT ALARM, TAP: OPEN", "RINGING: TAP +10 MIN, HOLD OFF", "SNOOZE: A TAP KEEPS, HOLD ENDS", "THE ALARM CARD: THREE ALARMS" },
    { "ZİL: SIRADAKİ ALARM, DOKUN: AÇ", "ÇALARKEN: DOKUN +10 DK, TUT KAPAT", "ERTELEME: DOKUN SÜRER, TUT BITER", "ALARM KARTI: ÜÇ ALARM" },
    { "CAMPANA: PROSSIMA SVEGLIA, TOCCA", "SUONA: TOCCA +10 MIN, TIENI OFF", "POSTICIPO: TOCCA TIENE, TIENI STOP", "SCHEDA SVEGLIA: TRE ALLARMI" },
    { "CLOCHE : PROCHAIN RÉVEIL, TAPEZ", "QUI SONNE : +10 MIN, MAINTENIR OFF", "RAPPEL : TAP GARDE, MAINTENIR FIN", "CARTE RÉVEIL : TROIS ALARMES" } },
  { "ALARM", "ALARM", "SVEGLIA", "RÉVEIL",
    { "THREE ALARMS, EACH WITH ITS DAYS", "TAP THE BOX: ON / OFF", "TIME: TAP +1H +5M, HOLD: MINUS", "NO DAY: IT RINGS ONCE THEN OFF" },
    { "ÜÇ ALARM, HER BİRİNİN GÜNLERİ", "KUTUYA DOKUN: AÇ / KAPA", "SAAT: DOKUN +1S +5DK, TUT: AZALT", "GÜN YOK: BİR ÇALAR, SONRA KAPALI" },
    { "TRE SVEGLIE, CIASCUNA COI GIORNI", "TOCCA LA SCATOLA: ON / OFF", "ORA: TOCCA +1O +5M, TIENI: MENO", "NESSUN GIORNO: SUONA UNA VOLTA" },
    { "TROIS RÉVEILS, CHACUN SES JOURS", "TAPECHEZ LA CASE : ON / OFF", "HEURE : TAP +1H +5M, TENEZ: MOINS", "AUCUN JOUR : IL SONNE UNE FOIS" } },
  { "LAMP", "LAMPA", "LAMPADA", "LAMPE",
    { "A WARM LIGHT FOR THE BEDSIDE", "DOUBLE TAP ON THE DARK GLASS", "IT OPENS AT FULL BRIGHTNESS", "DOUBLE TAP HERE: SCREEN OFF" },
    { "YATAKTA SICAK BIR IŞIK", "KARANLIK EKRANDA ÇİFT DOKUN", "TAM PARLAKLIKLA AÇILIR", "BURADA ÇİFT DOKUN: KAPAT" },
    { "UNA LUCE CALDA AL POSTO LETTO", "DOPPIO TOCCA SUL VETRO SCURO", "SI APRIE A TUTTA LUMINOSITÀ", "DOPPIO TOCCA QUI: SCHERMO OFF" },
    { "UNE LUCE CHAUDE PRÈS DU LIT", "DOUBLE TOUCH : VITRE ÉTEINTE", "PLEINE LUMIÈRE À L'OUVERTURE", "DOUBLE TOUCH ICI : ÉCRAN OFF" } },
  { "RADIO", "RADYO", "RADIO", "RADIO",
    { "TAP: PLAY / STOP", "GENRE KEY: PLAY, AGAIN: NEXT", "HOLD THE EQUALIZER: NEW LOOK", "HOLD THE DANCERS: CHANGE" },
    { "DOKUN: ÇAL / DURDUR", "TÜR: ÇAL, TEKRAR: SONRAKİ", "EKOLAYZIRA BASILI TUT: DEĞİŞ", "DANSÇILARA BASILI TUT: DEĞİŞ" },
    { "TOCCA: SUONA / FERMA", "GENERE: SUONA, ANCORA: PROSSIMA", "TIENI L'EQUALIZZATORE: CAMBIA", "TIENI I BALLERINI: CAMBIA" },
    { "TOUCHEZ : LIRE / STOP", "TOUCHEZ GENRE : LIRE, ENCORE : SUIVANT", "MAINTENEZ L'ÉGALISEUR : CHANGE", "MAINTENEZ LES DANSEURS : CHANGE" } },
  { "TIMERS", "SAYAÇLAR", "TIMER", "MINUTEURS",
    { "TAP: START / PAUSE", "HOLD: RESET", "TIMER KEYS: ADD MINUTES", "HOURGLASS: TILT TO POUR" },
    { "DOKUN: BAŞLAT / DURAKLAT", "BASILI TUT: SIFIRLA", "SAYAÇ TUŞLARI: DAKİKA EKLE", "KUM SAATİ: EĞ, KUM AKSIN" },
    { "TOCCA: AVVIA / PAUSA", "TIENI PREMUTO: AZZERA", "TASTI TIMER: AGGIUNGI MINUTI", "CLESSIDRA: INCLINALA" },
    { "TOUCHEZ : DÉMARRER / PAUSE", "MAINTENIR : REMETTRE À ZÉRO", "TOUCHES : AJOUTER DES MINUTES", "SABLIER : PENCEZ POUR COULER" } },
  { "MOVE", "HAREKET", "MOVIMENTO", "MOUVEMENT",
    { "25 MIN SITTING, 5 MIN MOVING", "TAP: START / PAUSE", "HOLD: RESET", "RUNS ON UNDER THE OTHER PAGES" },
    { "25 DK OTUR, 5 DK HAREKET ET", "DOKUN: BAŞLAT / DURAKLAT", "BASILI TUT: SIFIRLA", "BAŞKA SAYFADAYKEN DE ÇALIŞIR" },
    { "25 MIN SEDUTI, 5 MIN IN MOTO", "TOCCA: AVVIA / PAUSA", "TIENI PREMUTO: AZZERA", "VA AVANTI ANCHE SU ALTRE PAGINE" },
    { "25 MIN ASSIS, 5 EN MARCHE", "TOUCHEZ : DÉMARRER / PAUSE", "MAINTENIR : REMETTRE À ZÉRO", "TOURNE DERRIÈRE LES AUTRES PAGES" } },
  { "SCENES", "SAHNELER", "SCENE", "SCÈNES",
    { "FISH TANK: TAP TO FEED", "FIREPLACE: TAP, CAT WAKES", "LIGHTHOUSE: TAP, BIG WAVE", "LAVA LAMP: TAP, NEW COLORS" },
    { "AKVARYUM: DOKUN, YEM AT", "ŞÖMİNE: DOKUN, KEDİ UYANSIN", "FENER: DOKUN, BÜYÜK DALGA", "LAV LAMBASI: DOKUN, YENİ RENK" },
    { "ACQUARIO: TOCCA PER NUTRIRE", "CAMINO: TOCCA, SVEGLI IL GATTO", "FARO: TOCCA, ONDA GRANDE", "LAMPADA LAVA: TOCCA, NUOVI COLORI" },
    { "BASSIN : TOUCHEZ POUR NUTRIR", "CHEMINÉE : LE CHAT S'ÉVEILLE", "PHARE : TOUCHEZ, GRANDE VAGUE", "LAMPE LAVA : NOUVELLES COULEURS" } },
  { "MORE SCENES", "DAHA FAZLA", "ALTRE SCENE", "PLUS DE SCÈNES",
    { "SNOW: TAP OR SHAKE TO STIR", "SNOW: HOLD FOR THE GLOBE", "SHIP: TAP THE WATER", "TILT: WATER AND SAND MOVE" },
    { "KAR: DOKUN YA DA SALLA", "KAR: BASILI TUT, KAR KÜRESİ", "GEMİ: SUYA DOKUN", "EĞ: SU VE KUM AKAR" },
    { "NEVE: TOCCA O SCUOTI", "NEVE: TIENI PER LA SFERA", "NAVE: TOCCA L'ACQUA", "INCLINA: MUOVI ACQUA E SABBIA" },
    { "NEIGE : TOUCHEZ OU SECOUZ", "NEIGE : MAINTENEZ, BOULE À NEIGE", "NAVIRE : TOUCHEZ L'EAU", "PENTEZ : EAU ET SABLE COULENT" } },
  { "TOOLS", "ARAÇLAR", "STRUMENTI", "OUTILS",
    { "TAP A TILE: OPEN THE APP", "SWIPE LEFT/RIGHT: BACK TO TILES", "LEVEL: TAP SETS ZERO, HOLD CLEARS", "COIN: TAP OR SHAKE TO FLIP" },
    { "KUTUYA DOKUN: UYGULAMA AÇILIR", "SAĞA/SOLA KAYDIR: KUTULARA DÖN", "TERAZİ: DOKUN SIFIR, BASILI SİL", "YAZI-TURA: DOKUN YA DA SALLA" },
    { "TOCCA UN RIQUADRO: APRI L'APP", "SCORRI SX/DX: TORNA AI RIQUADRI", "LIVELLA: TOCCA ZERO, TIENI AZZERA", "MONETA: TOCCA O SCUOTI" },
    { "TOUCHEZ UNE VIGNETTE : OUVREZ", "GLISSER G/D : RETOUR AUX PAGES", "NIVEAU : TOUCHEZ ZÉRO, MAINTENIR EFFACE", "PIÈCE : TOUCHEZ OU SECOUZ" } },
  { "MORE TOOLS", "DAHA FAZLA ARAÇ", "ALTRI STRUMENTI", "PLUS D'OUTILS",
    { "BREATHE: TAP START, HOLD BEEP", "SCORE: TAP +1, HOLD -1", "LAMP: TAP COLOR, UP/DOWN LIGHT", "SETTINGS > PAGES: HIDE PAGES" },
    { "NEFES: DOKUN BAŞLAT, BASILI BİP", "SKOR: DOKUN +1, BASILI TUT -1", "LAMBA: DOKUN RENK, KAYDIR IŞIK", "AYARLAR > SAYFALAR: GİZLE" },
    { "RESPIRO: TOCCA AVVIA, TIENI BIP", "PUNTI: TOCCA +1, TIENI -1", "LAMPADA: TOCCA=TINTA, SU/GIÙ=LUCE", "IMPOSTAZIONI > PAGINE: NASCONDI" },
    { "RESPIRER : DÉMARRER, MAINTENIR BIP", "SCORE : TOUCHEZ +1, MAINTENEZ -1", "LAMPE : COULEUR, H/B = LUMIÈRE", "RÉGLAGES > PAGES : CACHER" } },
  { "PLAY", "OYUN", "GIOCHI", "JEUX",
    { "KEEPER: TAP A LANE, SAVE SHIPS", "TAP LIGHTS THAT LANE AT ONCE", "HOLD: PAUSE. NO SWIPES IN PLAY", "PAUSE/TITLE: SWIPE SIDEWAYS=BACK" },
    { "FENER: ŞERİDE DOKUN, GEMİ KURTAR", "DOKUN: O ŞERİT HEMEN YANAR", "BASILI TUT: DURAKLAT", "DURAK/BAŞLIK: YANA KAYDIR=GERİ" },
    { "GUARDIANO: TOCCA UNA CORSIA", "IL TOCCO ACCENDE SUBITO LA CORSIA", "TIENI: PAUSA. NIENTE SCORRIMENTI", "PAUSA/TITOLO: DI LATO = INDIETRO" },
    { "GARDIEN : UNE VOIE, SAUVEZ LES NAVIRES", "TOUCHEZ : ALLUMEZ LA VOIE D'UN COUP", "MAINTENIR : PAUSE. PAS DE GLISSER", "PAUSE/TITRE : CÔTÉ = RETOUR" } },
  { "MORE PLAY", "DAHA FAZLA OYUN", "ALTRI GIOCHI", "PLUS DE JEUX",
    { "21: 10 HANDS, MOST WINS TAKES IT", "KNOCK ONCE: STAND, TWICE: HIT", "RUNNER: TOP JUMPS, BOTTOM DUCKS", "SWIPE SIDEWAYS: BACK TO TILES" },
    { "21: 10 EL, EN ÇOK KAZANAN ALIR", "1 VURUŞ: DUR, 2 VURUŞ: KART", "KOŞU: ÜST ZIPLAR, ALT EĞİLİR", "YANA KAYDIR: KUTULARA DÖN" },
    { "21: 10 MANI, VINCE IL MIGLIORE", "BUSSA 1 VOLTA: STAI, 2: CARTA", "CORSA: SU SALTA, GIÙ SI ABBASSA", "SCORRI DI LATO: TORNA AI RIQUADRI" },
    { "21 : 10 MAINS, LE MEILLEUR GAGNE", "FRAPPEZ 1 FOIS : TENIR, 2 : CARTER", "COUREUR : HAUT SAUTE, BAS S'ABAISSE", "GLISSER CÔTÉ : RETOUR AUX PAGES" } },
  { "BUTTONS", "TUŞLAR", "TASTI", "BOUTONS",
    { "BOOT: BRIGHTNESS", "HOLD BOOT 5 S: NEW WI-FI", "PWR: SCREEN ON/OFF", "WI-FI VIEW: HOLD = NEW WI-FI" },
    { "BOOT: PARLAKLIK", "BOOT 5 SN BASILI: YENİ WI-FI", "PWR: EKRAN AÇ/KAPA", "WI-FI: BASILI TUT = YENİ AĞ" },
    { "BOOT: LUMINOSITÀ", "TIENI BOOT 5 S: NUOVO WI-FI", "PWR: SCHERMO ON/OFF", "VISTA WI-FI: TIENI = NUOVO WI-FI" },
    { "BOOT : LUMINOSITÉ", "BOOT 5 S : NOUVEAU WI-FI", "PWR : ÉCRAN ON/OFF", "VUE WI-FI : MAINTENIR = NOUVEAU WI-FI" } },
};
static constexpr int HELP_COUNT = sizeof(HELP_PAGES) / sizeof(HELP_PAGES[0]);

// Cities for the list, west to east, so stepping through them walks the time zones.
struct City {
  const char *name;
  float lat, lon;
};

static const City CITIES[] = {
  { "Honolulu", 21.31f, -157.86f },     { "Anchorage", 61.22f, -149.90f },   { "Vancouver", 49.28f, -123.12f },
  { "San Francisco", 37.77f, -122.42f }, { "Seattle", 47.61f, -122.33f },     { "Los Angeles", 34.05f, -118.24f },
  { "Phoenix", 33.45f, -112.07f },      { "Denver", 39.74f, -104.99f },      { "Mexico City", 19.43f, -99.13f },
  { "Dallas", 32.78f, -96.80f },        { "Houston", 29.76f, -95.37f },      { "Chicago", 41.88f, -87.63f },
  { "Miami", 25.76f, -80.19f },         { "Toronto", 43.65f, -79.38f },      { "Lima", -12.05f, -77.04f },
  { "Bogota", 4.71f, -74.07f },         { "New York", 40.71f, -74.01f },     { "Boston", 42.36f, -71.06f },
  { "Santiago", -33.45f, -70.67f },     { "Buenos Aires", -34.60f, -58.38f }, { "Sao Paulo", -23.55f, -46.63f },
  { "Rio de Janeiro", -22.91f, -43.17f }, { "Reykjavik", 64.15f, -21.94f },  { "Lisbon", 38.72f, -9.14f },
  { "Dublin", 53.35f, -6.26f },         { "Madrid", 40.42f, -3.70f },        { "London", 51.51f, -0.13f },
  { "Paris", 48.86f, 2.35f },           { "Lagos", 6.52f, 3.38f },           { "Brussels", 50.85f, 4.35f },
  { "Amsterdam", 52.37f, 4.90f },       { "Rome", 41.90f, 12.50f },          { "Berlin", 52.52f, 13.40f },
  { "Vienna", 48.21f, 16.37f },         { "Stockholm", 59.33f, 18.07f },     { "Warsaw", 52.23f, 21.01f },
  { "Athens", 37.98f, 23.73f },         { "Helsinki", 60.17f, 24.94f },      { "Johannesburg", -26.20f, 28.05f },
  { "Istanbul", 41.01f, 28.98f },       { "Kyiv", 50.45f, 30.52f },          { "Cairo", 30.04f, 31.24f },
  { "Ankara", 39.93f, 32.86f },         { "Nairobi", -1.29f, 36.82f },       { "Moscow", 55.76f, 37.62f },
  { "Riyadh", 24.71f, 46.68f },         { "Tehran", 35.69f, 51.39f },        { "Dubai", 25.20f, 55.27f },
  { "Karachi", 24.86f, 67.01f },        { "Mumbai", 19.08f, 72.88f },        { "Delhi", 28.61f, 77.21f },
  { "Bangalore", 12.97f, 77.59f },      { "Dhaka", 23.81f, 90.41f },         { "Bangkok", 13.76f, 100.50f },
  { "Singapore", 1.35f, 103.82f },      { "Jakarta", -6.21f, 106.85f },      { "Hong Kong", 22.32f, 114.17f },
  { "Perth", -31.95f, 115.86f },        { "Beijing", 39.90f, 116.41f },      { "Manila", 14.60f, 120.98f },
  { "Shanghai", 31.23f, 121.47f },      { "Taipei", 25.03f, 121.57f },       { "Seoul", 37.57f, 126.98f },
  { "Tokyo", 35.68f, 139.69f },         { "Melbourne", -37.81f, 144.96f },   { "Sydney", -33.87f, 151.21f },
  { "Auckland", -36.85f, 174.76f },
};
static constexpr int CITY_COUNT = sizeof(CITIES) / sizeof(CITIES[0]);

static const uint8_t CYCLES[] = { 0, 1, 5, 15 };  // auto page, minutes

// ---------------------------------------------------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------------------------------------------------

static Preferences prefs;
static bool prefs_open = false;
static int sel = 0;       // selected item
static int help_page = 0;
static int page_sel = 1;  // PAGES item: the page the arrows picked (index in Gadget_Page*, 0 = the clock)
static int cycle_min = -1;  // -1 = not read yet
static int xmas = -1;       // holidays: 0 = by the date, 1 = always, 2 = never; -1 = not read yet

static int city_idx = -1;          // city picked from the list, -1 = the saved one
static uint32_t wifi_confirm_until = 0;  // "hold again to forget Wi-Fi" is waiting for the second hold until then
static uint32_t city_save_at = 0;  // when to save it (stepping stopped), 0 = nothing pending

enum class Look : uint8_t { Idle, Running, Found, Failed };
static volatile Look look = Look::Idle;
static uint32_t look_done_ms = 0;
static bool look_saved = false;
static String look_city;
static float look_lat = 0, look_lon = 0;
static constexpr uint32_t NOTE_MS = 4000;  // "found" / "not found" stays this long

static void openPrefs()
{
  if (prefs_open) return;
  prefs.begin("ui", false);
  prefs_open = true;
}

int SettingsUi_CycleMin()
{
  if (cycle_min < 0) {
    openPrefs();
    cycle_min = prefs.getUChar("cycle", 0);
  }
  return cycle_min;
}

static int xmasMode()
{
  if (xmas < 0) {
    openPrefs();
    xmas = prefs.getUChar("xmas", 0);
  }
  return xmas;
}

void SettingsUi_SetHolidays(int mode)
{
  xmas = constrain(mode, 0, 2);
  openPrefs();
  prefs.putUChar("xmas", xmas);
}

bool SettingsUi_Holidays()
{
  int m = xmasMode();
  if (m) return m == 1;
  time_t t = time(nullptr);
  if (t < 1700000000) return false;  // clock not set yet
  struct tm tm;
  localtime_r(&t, &tm);
  return tm.tm_mon == 11 || (tm.tm_mon == 0 && tm.tm_mday <= 6);  // Dec 1 - Jan 6
}

static void apply(const String &lines)
{
  String err;
  if (!settings::apply(lines, err)) Serial.printf("settings: %s\n", err.c_str());
}

// ---------------------------------------------------------------------------------------------------------------------
// City: from the list, or found by the IP address (ip-api.com, plain HTTP, no key)
// ---------------------------------------------------------------------------------------------------------------------

static bool jsonText(const String &b, const char *key, String &out)
{
  String k = String("\"") + key + "\":\"";
  int i = b.indexOf(k);
  if (i < 0) return false;
  i += k.length();
  int j = b.indexOf('"', i);
  if (j < 0) return false;
  out = b.substring(i, j);
  return out.length() > 0;
}

static bool jsonNumber(const String &b, const char *key, float &out)
{
  String k = String("\"") + key + "\":";
  int i = b.indexOf(k);
  if (i < 0) return false;
  out = b.substring(i + k.length()).toFloat();
  return true;
}

static void lookupTask(void *)
{
  bool ok = false;
  HTTPClient http;
  http.setTimeout(6000);
  if (http.begin("http://ip-api.com/json/?fields=status,city,lat,lon")) {
    if (http.GET() == 200) {
      String b = http.getString();
      ok = b.indexOf("\"success\"") >= 0 && jsonText(b, "city", look_city) && jsonNumber(b, "lat", look_lat) &&
           jsonNumber(b, "lon", look_lon);
    }
    http.end();
  }
  look_saved = false;
  look_done_ms = millis();
  look = ok ? Look::Found : Look::Failed;
  state.dirty = true;
  vTaskDelete(nullptr);
}

static void startLookup()
{
  if (look == Look::Running) return;
  if (WiFi.status() != WL_CONNECTED) {
    look = Look::Failed;
    look_done_ms = millis();
    return;
  }
  city_save_at = 0;
  city_idx = -1;
  look = Look::Running;
  if (xTaskCreatePinnedToCore(lookupTask, "iplookup", 6144, nullptr, 1, nullptr, 0) != pdPASS) look = Look::Failed;
}

static int nearestCity()
{
  String cur = settings::city();
  for (int i = 0; i < CITY_COUNT; i++) {
    if (cur.equalsIgnoreCase(CITIES[i].name)) return i;
  }
  float lon = settings::lon(), lat = settings::lat(), best = 1e9;
  int bi = 0;
  for (int i = 0; i < CITY_COUNT; i++) {
    float d = fabsf(CITIES[i].lon - lon) + 0.5f * fabsf(CITIES[i].lat - lat);
    if (d < best) best = d, bi = i;
  }
  return bi;
}

static String cityLine(const char *name, float lat, float lon)
{
  return String("city=") + name + "\nlat=" + String(lat, 4) + "\nlon=" + String(lon, 4) + "\n";
}

void SettingsUi_Tick()
{
  if (city_save_at && (int32_t)(millis() - city_save_at) >= 0) {
    city_save_at = 0;
    const City &c = CITIES[city_idx];
    apply(cityLine(c.name, c.lat, c.lon));
    city_idx = -1;
  }
  if (look == Look::Found && !look_saved) {
    look_saved = true;
    apply(cityLine(look_city.c_str(), look_lat, look_lon));
  }
}

static bool wifiConfirming() { return wifi_confirm_until && (int32_t)(wifi_confirm_until - millis()) > 0; }

bool SettingsUi_Busy()
{
  return wifiConfirming() || look == Look::Running || ((look == Look::Found || look == Look::Failed) && millis() - look_done_ms < NOTE_MS + 200);
}

// ---------------------------------------------------------------------------------------------------------------------
// Changing values
// ---------------------------------------------------------------------------------------------------------------------

static void change(int dir)
{
  switch (sel) {
    case THEME: theme::set((theme::Id)((theme::current() + dir + theme::COUNT) % theme::COUNT)); break;
    case CLOCK: apply(settings::h24() ? "h24=0\n" : "h24=1\n"); break;
    case UNITS: apply(settings::fahrenheit() ? "unit=c\n" : "unit=f\n"); break;
    case LANG: {
      int l = ((int)settings::lang() + dir + settings::LANG_COUNT) % settings::LANG_COUNT;
      apply(String("lang=") + settings::langCode((settings::Lang)l) + "\n");
      break;
    }
    case BRIGHT: {
      int b = board().brightness();
      if (b < 0) break;
      int to = dir > 0 ? (b / 10 + 1) * 10 : ((b + 9) / 10 - 1) * 10;
      board().setBrightness(to, false);  // the panel shows the level; no overlay; setBrightness clamps to the board's range
      break;
    }
    case CITY:
      if (city_idx < 0) city_idx = nearestCity();
      city_idx = (city_idx + dir + CITY_COUNT) % CITY_COUNT;
      city_save_at = millis() + 1500;  // save (and fetch the weather) once the stepping stops
      look = Look::Idle;
      break;
    case CYCLE: {
      int n = sizeof(CYCLES), i = 0;
      while (i < n && CYCLES[i] != SettingsUi_CycleMin()) i++;
      cycle_min = CYCLES[(i + dir + n) % n];
      openPrefs();
      prefs.putUChar("cycle", cycle_min);
      break;
    }
    case HOLIDAYS: SettingsUi_SetHolidays((xmasMode() + dir + 3) % 3); break;
    case NIGHT: apply((String("night=") + (settings::nightMode() + dir + settings::NIGHT_MODES) % settings::NIGHT_MODES + "\n").c_str()); break;
    case SAVER: apply((String("saver=") + ((int)settings::saver() + dir + settings::SAVER_MODES) % settings::SAVER_MODES + "\n").c_str()); break;
    case WAKE: {
      String w = settings::wakePage();
      int n = Gadget_WakeCount(), pos = 0;  // 0 = dynamic, then the cards in ring order, alarm and lamp last
      for (int k = 0; k < n; k++)
        if (w == Gadget_WakeKey(k)) pos = k + 1;
      pos = (pos + dir + n + 1) % (n + 1);
      apply((String("wake=") + (pos ? Gadget_WakeKey(pos - 1) : "dynamic") + "\n").c_str());
      break;
    }
    case PAGES: page_sel = (page_sel + dir + Gadget_PageCount()) % Gadget_PageCount(); break;
    case HELP: help_page = (help_page + dir + HELP_COUNT) % HELP_COUNT; break;
    default: return;
  }
}

// ---------------------------------------------------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------------------------------------------------

static constexpr int LIST_X = 16, ROW_Y = 19, ROW_H = 30, ROWS = 5;
static constexpr int DIV_X = 206;               // line between list and panel
static constexpr int PX0 = 226, PX1 = 626;      // the panel
static constexpr int ZONE_L = 300, ZONE_R = 552;  // tap zones: back left of this, next right of that
static constexpr int VALUE_Y = 58;

static const char *const ARROW[] = { "...#", "..##", ".###", "####", ".###", "..##", "...#" };

static int listTop() { return constrain(sel - ROWS / 2, 0, ITEM_COUNT - ROWS); }

static void drawList()
{
  int top = listTop();
  for (int r = 0; r < ROWS; r++) {
    int i = top + r, y = ROW_Y + r * ROW_H;
    const char *name = L(ITEMS[i].en, ITEMS[i].tr, ITEMS[i].it, ITEMS[i].fr);
    if (i == sel) {
      sprite(ARROW, 7, LIST_X, y, 2, HOT, true);
      text(name, LIST_X + 18, y, 2, LIT_INK);
    } else {
      text(name, LIST_X + 18, y, 2, DIM_INK);
    }
  }
  // where the window is in the list
  rect(DIV_X, 12, 1, H - 24, GHOST);
  int th = (H - 24) * ROWS / ITEM_COUNT, ty = 12 + (H - 24) * top / ITEM_COUNT;
  rect(DIV_X - 1, ty, 3, th, DIM);
}

// A line of text centered in the panel at the biggest size that fits between the arrows.
static void centered(const char *s, int y, int max_p, const Ink &ink)
{
  int room = ZONE_R - ZONE_L + 40;
  int p = max_p;
  while (p > 2 && textWidth(s, p) > room) p--;
  int w = textWidth(s, p);
  text(s, (PX0 + PX1 - w) / 2, y + (4 - p) * 4, p, ink);
}

// A title and up to four lines; the first line bright when it is the answer (network name, version).
static void drawLines(const char *title, const char *const *lines, int n, bool first_lit, const char *corner = nullptr)
{
  text(title, PX0, 14, 2, HOT_INK);
  if (corner) text(corner, PX1 - textWidth(corner, 2), 14, 2, DIM_INK);
  for (int i = 0; i < n; i++) {
    if (lines[i] && *lines[i]) text(lines[i], PX0, 46 + i * 28, 2, i == 0 && first_lit ? LIT_INK : DIM_INK);
  }
}

static void drawValue()
{
  const ItemText &it = ITEMS[sel];
  text(L(it.what_en, it.what_tr, it.what_it, it.what_fr), PX0, 14, 2, DIM_INK);
  sprite(ARROW, 7, PX0, VALUE_Y + 3, 3, HOT);
  sprite(ARROW, 7, PX1 - 12, VALUE_Y + 3, 3, HOT, true);

  String value, note;
  bool note_hot = false;
  switch (sel) {
    case THEME: value = theme::def().name; break;
    case CLOCK: value = settings::h24() ? L("24 HOUR", "24 SAAT", "24 ORE", "24 H") : L("12 HOUR", "12 SAAT", "12 ORE", "12 H"); break;
    case UNITS:
      value = settings::fahrenheit() ? "°F" : "°C";
      note = settings::fahrenheit() ? "FAHRENHEIT" : L("CELSIUS", "SANTİGRAT", "CELSIUS", "CELSIUS");
      break;
    case LANG: value = L("ENGLISH", "TÜRKÇE", "ITALIANO", "FRANÇAIS"); break;
    case BRIGHT: {
      int b = board().brightness();
      value = b < 0 ? String("-") : String(b) + "%";
      break;
    }
    case CITY:
      value = city_idx >= 0 ? CITIES[city_idx].name : settings::city().c_str();
      if (look == Look::Running) note = L("LOOKING UP...", "ARANIYOR...", "RICERCA...", "RECHERCHE...");
      else if (look == Look::Found && millis() - look_done_ms < NOTE_MS) note = L("FOUND BY YOUR IP", "IP İLE BULUNDU", "TROVATA DAL TUO IP", "TROUVÉE PAR VOTRE IP");
      else if (look == Look::Failed && millis() - look_done_ms < NOTE_MS) note = L("NOT FOUND, TRY THE LIST", "BULUNAMADI, LİSTEDEN SEÇ", "NON TROVATA, SCEGLI", "INTROUVABLE, CHOISISSEZ DANS LA LISTE");
      else note = L("TAP THE NAME: FIND ME BY IP", "İSME DOKUN: IP İLE BUL", "TOCCA IL NOME: CERCA PER IP", "TOUCHEZ LE NOM : TROUVER PAR IP");
      break;
    case CYCLE: {
      int m = SettingsUi_CycleMin();
      value = m ? String(m) + L(" MIN", " DK", " MIN", " MIN") : String(L("OFF", "KAPALI", "OFF", "OFF"));
      break;
    }
    case PAGES: {
      page_sel = constrain(page_sel, 0, Gadget_PageCount() - 1);
      value = Gadget_PageName(page_sel);
      bool shown = Gadget_PageShown(page_sel);
      note_hot = !shown;
      note = !Gadget_PageCanHide(page_sel) ? L("ALWAYS SHOWN", "HEP GÖRÜNÜR", "SEMPRE VISIBILE", "TOUJOURS VISIBLE") : shown ? L("SHOWN", "GÖRÜNÜR", "VISIBILE", "VISIBLE") : L("HIDDEN", "GİZLİ", "NASCOSTA", "CACHÉE");
      break;
    }
    case HOLIDAYS: {
      static const char *const EN[] = { "BY DATE", "ALWAYS", "OFF" }, *const TR[] = { "TARİHE GÖRE", "HEP AÇIK", "KAPALI" },
                              *const IT[] = { "PER DATA", "SEMPRE", "OFF" }, *const FR[] = { "PAR DATE", "TOUJOURS", "OFF" };
      value = L(EN[xmasMode()], TR[xmasMode()], IT[xmasMode()], FR[xmasMode()]);
      if (xmasMode() == 0) note = L("DEC 1 - JAN 6", "1 ARALIK - 6 OCAK", "1 DIC - 6 GEN", "1ER DÉC - 6 JAN");
      break;
    }
    case NIGHT: {
      int a, b;
      if (!settings::nightWindow(settings::nightMode(), a, b)) {
        value = L("OFF", "KAPALI", "OFF", "OFF");
      } else {
        char w[16];
        snprintf(w, sizeof(w), "%02d:%02d-%02d:%02d", a / 60, a % 60, b / 60, b % 60);
        value = w;
        note = String(L("SCREEN TO ", "EKRAN %", "SCHERMO AL ", "ÉCRAN À ")) + settings::NIGHT_DIM_PCT + L("%", "", "%", "%");
      }
      break;
    }
    case SAVER: {
      static const char *const EN[] = { "BELOW 20%", "ON", "OFF" };
      static const char *const TR[] = { "%20 ALTINDA", "AÇIK", "KAPALI" };
      static const char *const IT[] = { "SOTTO IL 20%", "SEMPRE", "OFF" };
      static const char *const FR[] = { "SOUS 20 %", "TOUJOURS", "OFF" };
      value = L(EN[(int)settings::saver()], TR[(int)settings::saver()], IT[(int)settings::saver()], FR[(int)settings::saver()]);
      if (settings::saver() == settings::Saver::Low) note = L("UNTIL IT IS CHARGED", "ŞARJ OLANA KADAR", "FINCHÉ NON È CARICA", "JUSQU'À CE QU'ELLE SOIT CHARGÉE");
      break;
    }
    case WAKE: {
      String w = settings::wakePage();
      int n = Gadget_WakeCount();
      if (w == "dynamic") value = L("DYNAMIC", "DİNAMİK", "DINAMICO", "DYNAMIQUE");
      else {
        for (int k = 0; k < n; k++)
          if (w == Gadget_WakeKey(k)) { value = Gadget_WakeName(k); break; }
        if (!value.length()) value = w;
      }
      break;
    }
    default: break;
  }
  centered(value.c_str(), VALUE_Y, 4, LIT_INK);

  if (sel == BRIGHT && board().brightness() >= 0) {
    int b = board().brightness(), x0 = (PX0 + PX1) / 2 - 119;
    for (int i = 0; i < 20; i++) {
      bool on = b > 0 && (b >= (i + 1) * 5 || i == 0);  // the first segment means "some light", down to the board's minimum
      rect(x0 + i * 12, 120, 8, 14, on ? LIT : GHOST);
    }
  } else if (note.length()) {
    int w = textWidth(note.c_str(), 2);
    text(note.c_str(), (PX0 + PX1 - w) / 2, 124, 2, look == Look::Running || note_hot ? HOT_INK : sel == PAGES ? LIT_INK : DIM_INK);
  }
}

// A QR code of the text at the right end of the panel: dark modules on a light square even in the dark themes, 5 px per
// module (a phone camera reads that off this panel from arm's length), with a quiet zone of the rest of the 172 px.
static void drawQr(const String &url)
{
  QRCode qr;
  static uint8_t modules[160];
  if (qrcode_getBufferSize(3) > sizeof(modules) || qrcode_initText(&qr, modules, 3, ECC_MEDIUM, url.c_str()) != 0) return;
  const int M = 5, SIDE = 172, X0 = PX1 - SIDE, off = (SIDE - qr.size * M) / 2;
  rect(X0, 0, SIDE, SIDE, 0xFFFF);
  for (int y = 0; y < qr.size; y++) {
    for (int x = 0; x < qr.size; x++) {
      if (qrcode_getModule(&qr, x, y)) rect(X0 + off + x * M, off + y * M, M, M, 0x0000);
    }
  }
}

void SettingsUi_Draw()
{
  clear();
  drawList();
  clip(PX0 - 4, 0, W, H);
  if (sel == HELP) {
    const HelpPage &h = HELP_PAGES[help_page];
    char corner[8];
    snprintf(corner, sizeof(corner), "%d/%d", help_page + 1, HELP_COUNT);
    drawLines(L(h.title_en, h.title_tr, h.title_it, h.title_fr), L(h.en, h.tr, h.it, h.fr), 4, false, corner);
  } else if (sel == WIFI) {
    String l[4];
    bool up = WiFi.status() == WL_CONNECTED;
    l[0] = up ? WiFi.SSID() : String(L("NOT CONNECTED", "BAĞLI DEĞİL", "NON CONNESSO", "NON CONNECTÉ"));
    if (up && l[0].length() > 17) l[0] = l[0].substring(0, 17);  // the QR code takes the right side
    l[1] = up ? WiFi.localIP().toString() : String();
    l[2] = up ? String(L("SIGNAL ", "SİNYAL ", "SEGNALE ", "SIGNAL ")) + WiFi.RSSI() + " DBM" : String();
    l[3] = L("HOLD: NEW WI-FI", "TUT: YENİ WI-FI", "TIENI: NUOVO WI-FI", "MAINTENIR : NOUVEAU WI-FI");
    const char *p[4] = { l[0].c_str(), l[1].c_str(), l[2].c_str(), l[3].c_str() };
    drawLines(up ? L("SCAN FOR SETTINGS", "AYARLAR İÇİN OKUT", "INQUADRA IL QR", "SCANNEZ POUR RÉGLAGES") : L("NETWORK", "AĞ", "RETE", "RÉSEAU"), p, 4, true);
    if (up) drawQr("http://" + l[1] + "/settings");  // the IP: Android often cannot resolve .local
  } else if (sel == ABOUT) {
    String host = state.name + ".local/settings";
    String news = String(L("NEW: ", "YENİ: ", "NUOVA: ", "NOUVEAU : ")) + UpdateCheck_Newer();
    const char *p[4] = { "PHOSPHOR " FW_VERSION, L("MORE ON YOUR PHONE:", "TELEFONDAN DAHA FAZLASI:", "ALTRO DAL TELEFONO:", "PLUS SUR VOTRE TÉLÉPHONE :"), host.c_str(),
                         "github.com/melihkoray/phosphor" };
    if (*UpdateCheck_Newer()) {  // a newer release is out: say so, with where to get it (the device never installs it)
      p[1] = news.c_str();
      p[2] = UpdateCheck_Site();
      p[3] = host.c_str();
    }
    drawLines(L("ABOUT", "HAKKINDA", "INFO", "INFOS"), p, 4, true);
  } else {
    drawValue();
  }
  noClip();
  if (sel == WIFI && wifiConfirming()) {
    ClockFaces_Banner(L("HOLD AGAIN: FORGET WI-FI + SETUP", "TEKRAR BASILI TUT: WI-FI UNUT + KURULUM", "TIENI DI NUOVO: RESET WI-FI", "MAINTENIR ENCORE : OUBLIER LE WI-FI + CONFIG"));
  }
}

// ---------------------------------------------------------------------------------------------------------------------
// Touch
// ---------------------------------------------------------------------------------------------------------------------

void SettingsUi_Step(int dir)
{
  sel = constrain(sel + dir, 0, ITEM_COUNT - 1);
}

// Same path as holding BOOT for 5 s: notice, then forget the network and open the setup portal.
void SettingsUi_Hold()
{
  if (sel != WIFI) return;
  if (!wifiConfirming()) {
    wifi_confirm_until = millis() + 5000;
    return;
  }
  wifi_confirm_until = 0;
  board().setDisplayOn(true);
  board().showNotice(L("Resetting Wi-Fi", "Wi-Fi sıfırlanıyor", "Reset del Wi-Fi", "Réinit. Wi-Fi"), L("The setup network will open", "Kurulum ağı açılacak", "Si aprirà la rete di setup", "Le réseau de configuration va s'ouvrir"));
  delay(1500);
  Net_ResetWifi();
}

void SettingsUi_Select(int item, int page)
{
  sel = constrain(item, 0, ITEM_COUNT - 1);
  help_page = constrain(page, 0, HELP_COUNT - 1);
}

void SettingsUi_Tap(int x, int y)
{
  if (x < DIV_X + 8) {
    int r = constrain((y - ROW_Y + ROW_H / 4) / ROW_H, 0, ROWS - 1);
    sel = listTop() + r;
    Gadget_MarkTapConsumed();  // picking a row
    return;
  }
  if (sel == WIFI || sel == ABOUT) return;  // nothing there: the tap stays idle
  if (sel == HELP) {
    change(x < (PX0 + PX1) / 2 ? -1 : 1);
    Gadget_MarkTapConsumed();
    return;
  }
  if (x < ZONE_L) change(-1);
  else if (x > ZONE_R) change(1);
  else if (sel == CITY) startLookup();
  else if (sel == PAGES) Gadget_PageSetShown(page_sel, !Gadget_PageShown(page_sel));
  else change(1);
  Gadget_MarkTapConsumed();
}

#endif
