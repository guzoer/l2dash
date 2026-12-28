// L2 Dash: menu, jadwal sholat, kalkulator, pomodoro, sudoku untuk Wio Tracker L2 Pro
#include "hw.h"
#include "audio.h"
#include "cities.h"
#include "prayer.h"
#include "home.h"
#include "apps.h"
#include "player.h"
#include "games_ui.h"
#include "chess_ui.h"
#include "weather_ui.h"
#include "nearest.h"
#include "sleeptest.h"
#include "net.h"
#include <Preferences.h>
#include <sys/time.h>
#include <time.h>

static LGFX lcd;
static LGFX_Sprite g(&lcd);
static Preferences prefs;

static const char *PNAME[NPRAY] = {"Imsak","Fajr","Sunrise","Dhuhr","Asr","Maghrib","Isha"};
static const char *MODE_NAME[3] = {"Silent","Beep","Adhan"};

struct Settings {
  int city = -1;             // -1 = Jakarta bawaan, -2 = GPS
  uint8_t mode[NPRAY] = {0,1,0,1,1,1,1};
  bool mute = false;
  uint8_t fajr = 20, bright = 150, volume = 70;
  float gpsLat = -6.1754f, gpsLon = 106.8272f;
  int8_t gpsTz = 7;
} cfg;

enum Screen { HOME, MENU, PRAYER, PROV, CITY, SETTINGS, CLOCKSET, ALERT, CALC, POMO, SUDOKU, SDKMENU, POMOSET, PLAYER, LIBRARY, GAMES, MINES, FOUR, TOE, CHESS, SLEEPINFO, WEATHER, WIFI, WIFISCAN, WIFIKEY };
static Screen scr = HOME;
static int page = 0, selProv = 0, alertIdx = 0;
static bool dirty = true, asleep = false, timeValid = false, sdOk = false;
static uint32_t lastTouch = 0, lastDraw = 0;
static bool nightWake = false;   // dibangunkan timer: tidur lagi setelah azan
static bool peek = false;   // baru bangun dan belum disentuh: tidur lagi otomatis
static uint8_t offIdx = 1;   // layar mati setelah: 1 menit, 5 menit, atau tidak pernah
static const uint32_t OFF_MS[3] = {60000, 300000, 0};
static const char *OFF_NAME[3] = {"1 min", "5 min", "Never"};
static int editY = 2026, editMo = 12, editD = 26, editH = 12, editMi = 0;

static Calc calc;
static Sudoku sdk;
static int sdkSel = -1;
// Pomodoro tetap berjalan walau pindah layar atau layar mati
static int pomoFocus = 25, pomoDone = 0;
static int pomoCustom = 50, pomoEdit = 50;   // menit custom tersimpan dan yang sedang diatur
static bool sliding = false;
static bool pomoRunning = false, pomoBreak = false;
static uint32_t pomoLeft = 25 * 60000UL, pomoTick = 0;
static uint32_t pomoTotal() { return (pomoBreak ? 5 : pomoFocus) * 60000UL; }
static void pomoReset() { pomoRunning = false; pomoLeft = pomoTotal(); }

static int libPage = 0;
static Mines mines;
static Four four;
static Toe toe;
static Tally fourTally, toeTally, duoTally;
static bool toeDuo = false, fourDuo = false;
static Tally duo4Tally;
static ChessGame chs;
static Tally chessTally, chessDuo;
static int chessLevel = 0;            // 0 Easy, 1 Medium, 2 Hard, 3 = 2 Players
static uint32_t chessDeadline = 0;
static bool chessTimeUp() { return (int32_t)(millis() - chessDeadline) >= 0; }
static uint32_t cpuAt = 0, mineTick = 0;
static void saveTally() { prefs.putBytes("tally4", &fourTally, sizeof(Tally)); prefs.putBytes("tally3", &toeTally, sizeof(Tally)); }
static void count(Tally &t, int winner) {
  if (!winner) return;
  if (winner == 1) t.you++; else if (winner == 2) t.cpu++; else t.draw++;
  saveTally();
}
static void save() { prefs.putBytes("cfg", &cfg, sizeof(cfg)); }

static double curLat() { return cfg.city >= 0 ? CITIES[cfg.city].lat : cfg.city == -2 ? cfg.gpsLat : -6.1754; }
static double curLon() { return cfg.city >= 0 ? CITIES[cfg.city].lon : cfg.city == -2 ? cfg.gpsLon : 106.8272; }
static int curTz() { return cfg.city >= 0 ? CITIES[cfg.city].tz : cfg.city == -2 ? cfg.gpsTz : 7; }
// Koordinat masih bawaan = GPS belum pernah mendapat posisi
static bool gpsHasFix() { return cfg.gpsLat != Settings().gpsLat || cfg.gpsLon != Settings().gpsLon; }
// Awalan "Kota " tidak ditampilkan; "Kab. " tetap, agar beda dengan kota yang senama
static const char *shortName(const char *n) { return strncmp(n, "Kota ", 5) ? n : n + 5; }
static String cityName() {
  if (cfg.city >= 0) return shortName(CITIES[cfg.city].name);
  if (cfg.city != -2) return "Jakarta";
  int i = gpsHasFix() ? nearestCity(cfg.gpsLat, cfg.gpsLon) : -1;
  return i >= 0 ? shortName(CITIES[i].name) : "GPS location";
}
static const char *tzName() { int t = curTz(); return t == 7 ? "WIB" : t == 8 ? "WITA" : t == 9 ? "WIT" : ""; }

// Jam sistem disimpan sebagai UTC
static struct tm localNow() {
  time_t t = time(nullptr) + curTz() * 3600;
  struct tm r; gmtime_r(&t, &r); return r;
}
static time_t utcFrom(int y, int mo, int d, int h, int mi, int s) {
  // jumlah hari sejak 1970-01-01
  y -= mo <= 2;
  int era = y / 400, yoe = y - era * 400;
  int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  long days = era * 146097L + doe - 719468;
  return (time_t)days * 86400 + h * 3600 + mi * 60 + s;
}
static void setClock(time_t utc) {
  timeval tv = {utc, 0}; settimeofday(&tv, nullptr);
  timeValid = true; dirty = true;
}
static void todayTimes(const struct tm &t, int out[NPRAY]) {
  prayerTimes(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, curLat(), curLon(), curTz(), cfg.fajr, out);
}

// ---------- GPS (NMEA RMC) ----------
static void cityChanged();
static String nmea;
static void gpsLine(const String &s) {
  if (s.length() < 20 || s.substring(3, 6) != "RMC") return;
  int star = s.indexOf('*');
  if (star < 0) return;
  uint8_t sum = 0;
  for (int i = 1; i < star; i++) sum ^= s[i];
  if (sum != strtol(s.c_str() + star + 1, nullptr, 16)) return;
  String f[12]; int n = 0, from = 0;
  while (n < 12) {
    int c = s.indexOf(',', from);
    f[n++] = s.substring(from, c < 0 ? s.length() : c);
    if (c < 0) break;
    from = c + 1;
  }
  if (n < 10 || f[2] != "A" || f[1].length() < 6 || f[9].length() != 6) return;
  static uint32_t lastSync = 0;
  if (!lastSync || millis() - lastSync > 600000UL) {
    lastSync = millis();
    setClock(utcFrom(2000 + f[9].substring(4, 6).toInt(), f[9].substring(2, 4).toInt(), f[9].substring(0, 2).toInt(),
                     f[1].substring(0, 2).toInt(), f[1].substring(2, 4).toInt(), f[1].substring(4, 6).toInt()));
  }
  auto coord = [](const String &v) { double x = v.toDouble(); int d = (int)(x / 100); return d + (x - d * 100) / 60; };
  float la = coord(f[3]) * (f[4] == "S" ? -1 : 1), lo = coord(f[5]) * (f[6] == "W" ? -1 : 1);
  if (cfg.city == -2 && (!gpsHasFix() || fabsf(la - cfg.gpsLat) > 0.05f || fabsf(lo - cfg.gpsLon) > 0.05f)) {
    cfg.gpsLat = la; cfg.gpsLon = lo;
    cfg.gpsTz = lo < 114.6f ? 7 : lo < 125.9f ? 8 : 9;   // perkiraan untuk Indonesia
    if (lo < 95 || lo > 142) cfg.gpsTz = lroundf(lo / 15);
    cityChanged(); dirty = true;   // posisi baru: ambil ulang cuaca
  }
}
static void gpsLoop() {
  while (Serial1.available()) {
    char c = Serial1.read();
    if (c == '\n') { nmea.trim(); gpsLine(nmea); nmea = ""; }
    else if (nmea.length() < 120) nmea += c;
  }
}

// ---------- WiFi (opsional): /wifi.txt berisi SSID di baris 1, sandi di baris 2 ----------
static uint32_t lastNet = 0;
static bool netDue = true;
static Keyboard kb;
static bool kbName = false;          // sedang mengetik nama jaringan (bukan sandi)
static char newSsid[33] = "";
static bool scanWanted = false;
static int wifiSure = -1;            // tombol Delete menunggu konfirmasi
static void wifiSave() { prefs.putBytes("wifi", &wifiSaved, sizeof(wifiSaved)); }
static void askScan() { scanWanted = true; scanN = 0; }
static void askPassword(const char *ssid) {
  snprintf(newSsid, sizeof newSsid, "%s", ssid);
  kbName = false; kb.start(63);
}
static void wifiBegin() {
  if (prefs.getBytesLength("wifi") == sizeof(wifiSaved)) prefs.getBytes("wifi", &wifiSaved, sizeof(wifiSaved));
  if (!sdOk) return;
  File f = SD_MMC.open("/wifi.txt");
  if (!f) return;
  String s = f.readStringUntil('\n'), p = f.readStringUntil('\n');
  f.close(); s.trim(); p.trim();
  snprintf(wifiFile.ssid, sizeof wifiFile.ssid, "%s", s.c_str());
  snprintf(wifiFile.pass, sizeof wifiFile.pass, "%s", p.c_str());
}
static void wifiLoop() {
  if (net.synced) { net.synced = false; timeValid = true; dirty = true; }
  if (net.fresh) { net.fresh = false; dirty = true; }
  if (scanWanted) { if (scanStart()) scanWanted = false; return; }
  // tiap 30 menit; bila gagal coba lagi setelah 5 menit
  if (!net.busy && (netDue || millis() - lastNet > (net.failed ? 300000UL : 1800000UL))) {
    netDue = false; lastNet = millis(); netStart(curLat(), curLon());
  }
}
// Kota berganti: buang cuaca lama dan ambil ulang
static void cityChanged() { net.hasWx = false; net.hN = 0; netDue = true; save(); }

// ---------- Tampilan ----------
#define C_BG   0x10A5
#define C_CARD 0x1928
#define C_ACC  0x2D6B
#define C_DIM  0x9D18
#define C_WARN 0xFD20
#define C_TXT  0xFFFF

static void button(int x, int y, int w, int h, const String &label, uint16_t col = C_CARD, uint16_t txt = C_TXT) {
  g.fillRoundRect(x, y, w, h, 6, col);
  g.setTextColor(txt); g.setTextDatum(middle_center); g.setFont(&fonts::FreeSans9pt7b);
  g.drawString(label, x + w / 2, y + h / 2);
}
static void text(const String &s, int x, int y, const lgfx::IFont *f, uint16_t col, textdatum_t d = middle_left) {
  g.setFont(f); g.setTextColor(col); g.setTextDatum(d); g.drawString(s, x, y);
}
static String hm(int m) { char b[6]; snprintf(b, sizeof b, "%02d:%02d", (m / 60) % 24, m % 60); return b; }
static void header(const String &title) {
  button(4, 4, 68, 32, "Home");
  g.setFont(&fonts::FreeSansBold9pt7b);
  text(fitText(g, title.c_str(), 234), 82, 20, &fonts::FreeSansBold9pt7b, H_YEL);
}

static void drawHome() {
  static const int IDX[5] = {SUBUH, DZUHUR, ASHAR, MAGHRIB, ISYA};
  static const char *DAY[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
  static const char *MON[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
  HomeData d = {};
  struct tm t = localNow();
  float v = batteryVolt();
  d.battPct = v > 2.5f ? batteryPercent(v) : -1;
  if (d.battPct >= 0) snprintf(d.batt, sizeof d.batt, "%d%%", d.battPct); else strcpy(d.batt, "--%");
  snprintf(d.city, sizeof d.city, "%s", cityName().c_str());
  d.timeValid = timeValid; d.mute = cfg.mute; d.next = -1;
  snprintf(d.date, sizeof d.date, "%s, %s %d, %d", DAY[t.tm_wday], MON[t.tm_mon], t.tm_mday, t.tm_year + 1900);
  snprintf(d.clock, sizeof d.clock, "%02d:%02d", t.tm_hour, t.tm_min);
  int p[NPRAY]; todayTimes(t, p);
  int now = t.tm_hour * 60 + t.tm_min;
  for (int i = 0; i < 5; i++) {
    snprintf(d.pt[i], sizeof d.pt[i], "%s", timeValid ? hm(p[IDX[i]]).c_str() : "--:--");
    if (timeValid && d.next < 0 && p[IDX[i]] >= now) d.next = i;
  }
  if (timeValid && d.next < 0) d.next = 0;   // lewat Isya: Subuh besok
  d.hasWx = net.hasWx && millis() - net.wxAt < 3UL * 3600000UL;
  d.temp = net.temp; d.code = net.code; d.rain = net.rain;
  d.wxNote = !haveNet() ? "set up WiFi" : net.busy ? "loading..." : "failed";
  renderHome(g, d);
}

static void drawPrayer() {
  header(cityName() + " " + tzName());
  struct tm t = localNow(); int p[NPRAY]; todayTimes(t, p);
  for (int i = 0; i < NPRAY; i++) {
    int y = 42 + i * 28;
    g.fillRoundRect(4, y, 312, 26, 4, C_CARD);
    text(PNAME[i], 14, y + 13, &fonts::FreeSans9pt7b, C_TXT);
    text(hm(p[i]), 150, y + 13, &fonts::FreeSansBold9pt7b, C_TXT, middle_center);
    text(MODE_NAME[cfg.mode[i]], 304, y + 13, &fonts::FreeSans9pt7b, cfg.mode[i] ? C_TXT : C_DIM, middle_right);
  }
}

#define ROWS 4
static void drawList(const String &title, int count, std::function<String(int)> name) {
  header(title);
  int pages = (count + ROWS - 1) / ROWS;
  for (int i = 0; i < ROWS && page * ROWS + i < count; i++)
    button(4, 42 + i * 39, 312, 36, name(page * ROWS + i));
  button(4, 202, 90, 34, "< Prev");
  text(String(page + 1) + " / " + pages, 160, 219, &fonts::FreeSans9pt7b, C_DIM, middle_center);
  button(226, 202, 90, 34, "Next >");
}

static void drawSettings() {
  header("Settings");
  button(4, 42, 312, 34, String("Fajr angle: -") + cfg.fajr + (cfg.fajr == 20 ? " (Kemenag)" : " (Muhammadiyah)"));
  button(4, 80, 154, 34, "Bright -"); button(162, 80, 154, 34, String("Bright + ") + cfg.bright * 100 / 255 + "%");
  button(4, 118, 154, 34, "Volume -");  button(162, 118, 154, 34, String("Volume + ") + cfg.volume + "%");
  button(4, 156, 102, 34, "Beep");  button(109, 156, 102, 34, "Adhan");  button(214, 156, 102, 34, "Test wake");
  button(4, 194, 102, 34, "Set clock"); button(109, 194, 102, 34, "WiFi"); button(214, 194, 102, 34, String("Off: ") + OFF_NAME[offIdx]);
}

static void drawClockSet() {
  header("Set clock");
  const char *lab[5] = {"Day","Mon","Year","Hour","Min"};
  int val[5] = {editD, editMo, editY, editH, editMi};
  for (int i = 0; i < 5; i++) {
    int x = 4 + i * 63;
    text(lab[i], x + 30, 52, &fonts::FreeSans9pt7b, C_DIM, middle_center);
    button(x, 66, 60, 40, "+");
    text(String(val[i]), x + 30, 130, &fonts::FreeSansBold12pt7b, C_TXT, middle_center);
    button(x, 154, 60, 40, "-");
  }
  button(80, 200, 160, 36, "Save", C_ACC);
}

static bool alertTest = false;
static void drawAlert() {
  text("Time for", 160, 40, &fonts::FreeSans12pt7b, C_DIM, middle_center);
  text(alertTest ? "Test" : PNAME[alertIdx], 160, 90, &fonts::FreeSansBold24pt7b, C_TXT, middle_center);
  text(cityName(), 160, 130, &fonts::FreeSans9pt7b, C_DIM, middle_center);
  button(60, 170, 200, 50, "Stop", C_ACC);
}

static int pomoSec() { return (pomoLeft + 999) / 1000; }
static void drawPomo() {
  renderPomo(g, {pomoSec(), (int)(pomoTotal() / 1000), pomoRunning, pomoBreak, pomoFocus, pomoDone, pomoCustom});
}

static void drawPlayer() {
  String t = player.title(player.cur);
  renderPlayer(g, {t.c_str(), player.cur, (int)player.files.size(), player.seconds(), player.info.sec, player.info.kbps,
                   player.info.hz, cfg.volume, player.info.stereo, player.info.vbr, player.playing, player.bars, player.peaks});
}
static int libPages() { return max(1, ((int)player.files.size() + LIB_ROWS - 1) / LIB_ROWS); }
static void drawLibrary() {
  String t[LIB_ROWS]; const char *names[LIB_ROWS];
  int first = libPage * LIB_ROWS, shown = min(LIB_ROWS, (int)player.files.size() - first);
  for (int i = 0; i < shown; i++) { t[i] = player.title(first + i); names[i] = t[i].c_str(); }
  renderLibrary(g, names, max(shown, 0), player.cur - first, libPage, libPages(), player.sleepMin);
}
// Hanya area grafik yang dikirim ke layar, supaya suara tidak tersendat
static void spectrumLoop() {
  static uint32_t last = 0;
  if (scr != PLAYER || asleep || dirty || !player.playing || millis() - last < 80) return;
  last = millis();
  player.updateBars();
  renderSpectrum(g, player.bars, player.peaks);
  lcd.setClipRect(0, SPEC_Y, 272, SPEC_H); g.pushSprite(0, 0); lcd.clearClipRect();
}

static void thinkTick() {
  audioLoop();
  if (player.loop()) dirty = true;
}
static void chessCount() {
  bool duo = chessLevel == 3;
  if (!chs.result) return;
  Tally &t = duo ? chessDuo : chessTally;
  if (chs.result > CH_BLACK) t.draw++;
  else if ((chs.result == CH_WHITE) == (duo || chs.playerWhite)) t.you++;
  else t.cpu++;
  prefs.putBytes(duo ? "chDuo" : "chTal", &t, sizeof(Tally));
}
// CPU melangkah sesaat setelah pemain, agar bidak pemain terlihat dulu
static void cpuLoop() {
  if (!cpuAt || (int32_t)(millis() - cpuAt) < 0) return;
  cpuAt = 0;
  if (four.cpuTurn) { four.play(four.cpuMove(fourTally.hard, esp_random), 2); count(fourTally, four.winner); }
  if (toe.cpuTurn) { toe.play(toe.cpuMove(toeTally.hard, esp_random), 2); count(toeTally, toe.winner); }
  if (chs.cpuTurn(chessLevel == 3) && !chs.picking) {
    chessDeadline = millis() + 6000;   // batas waktu berpikir
    chs.cpuMove(chessLevel, esp_random, thinkTick, chessTimeUp);
    chessCount();
    if (scr == CHESS) dirty = true;
  }
  if (scr == FOUR || scr == TOE) dirty = true;
}
// Waktu Minesweeper hanya berjalan selama papannya terlihat
static void mineLoop() {
  if (scr != MINES || asleep || !mines.placed || mines.won || mines.lost) { mineTick = millis(); return; }
  if (millis() - mineTick >= 1000) { mineTick += 1000; mines.sec++; dirty = true; }
}

static uint32_t peekSince = 0;

static void drawSleepInfo() {
  header("Deep sleep");
  struct tm t = localNow(); char b[64];
  snprintf(b, sizeof b, "%02d:%02d", t.tm_hour, t.tm_min);
  text(timeValid ? b : "--:--", 160, 66, &fonts::FreeSansBold24pt7b, C_TXT, middle_center);
  const SleepRec &r = sleepLog[0];
  snprintf(b, sizeof b, "Slept %luh %lum   Batt %d%% > %d%%", (unsigned long)(r.secs / 3600), (unsigned long)(r.secs / 60 % 60), pctOf(r.mv0), pctOf(r.mv1));
  text(b, 160, 102, &fonts::FreeSans9pt7b, C_TXT, middle_center);
  snprintf(b, sizeof b, "%.2f V > %.2f V    LoRa sleep: %s", r.mv0 / 1000.0f, r.mv1 / 1000.0f, r.lora ? "yes" : "NO");
  text(b, 160, 121, &fonts::DejaVu12, C_DIM, middle_center);
  if (r.measured) snprintf(b, sizeof b, "Clock was %.1f s %s", fabsf(r.err), r.err >= 0 ? "slow" : "fast");
  else snprintf(b, sizeof b, haveNet() ? "Measuring via WiFi..." : "No WiFi set: not measured");
  text(b, 160, 140, &fonts::FreeSansBold9pt7b, C_WARN, middle_center);
  // info diagnosis: penyebab reset dan penyebab bangun
  snprintf(b, sizeof b, "rst %d / wake %d", (int)esp_reset_reason(), (int)esp_sleep_get_wakeup_cause());
  text(b, 312, 20, &fonts::DejaVu12, C_DIM, middle_right);
  if (peek) text("Touch to stay awake", 312, 160, &fonts::DejaVu12, C_WARN, middle_right);
  text("Previous:", 8, 160, &fonts::FreeSans9pt7b, C_DIM);
  for (int i = 1; i < SLEEP_LOG; i++) {   // tiga catatan sebelumnya
    const SleepRec &p = sleepLog[i];
    if (!p.secs) continue;
    char e[24] = "not measured";
    if (p.measured) snprintf(e, sizeof e, "%.1f s %s", fabsf(p.err), p.err >= 0 ? "slow" : "fast");
    snprintf(b, sizeof b, "%luh %lum:  %s,  %.2f > %.2fV", (unsigned long)(p.secs / 3600), (unsigned long)(p.secs / 60 % 60), e, p.mv0 / 1000.0f, p.mv1 / 1000.0f);
    text(b, 8, 160 + i * 22, &fonts::FreeSans9pt7b, C_DIM);
  }
}

// Susun jam yang belum lewat (paling banyak 24)
static void drawWeather() {
  static HourWx h[24];
  int n = 0, count = net.hN;
  time_t now = time(nullptr);
  for (int i = 0; i < count && n < 24; i++) {
    if (timeValid && net.hAt[i] + 3600 <= (uint32_t)now) continue;
    time_t local = net.hAt[i] + curTz() * 3600;
    struct tm t; gmtime_r(&local, &t);
    h[n++] = {t.tm_hour, t.tm_wday, net.hTemp[i], net.hCode[i], net.hRain[i]};
  }
  page = constrain(page, 0, wxPages(n) - 1);
  String city = cityName();
  const char *note = !haveNet() ? "No WiFi set up (Settings)" : net.busy || netDue ? "Loading..."
                     : net.failed ? "No connection. Tap Refresh." : "No data. Tap Refresh.";
  renderHours(g, {h, n, page, city.c_str(), note, net.busy || (netDue && haveNet())});
}

static void draw() {
  g.fillScreen(C_BG);
  switch (scr) {
    case HOME: drawHome(); break;
    case MENU: renderMenu(g, cfg.mute); break;
    case CALC: renderCalc(g, calc); break;
    case POMO: drawPomo(); break;
    case POMOSET: renderPomoSet(g, pomoEdit); break;
    case PLAYER: drawPlayer(); break;
    case LIBRARY: drawLibrary(); break;
    case GAMES: renderGames(g); break;
    case MINES: renderMines(g, mines); break;
    case FOUR: renderFour(g, four, fourDuo ? duo4Tally : fourTally, fourDuo); break;
    case TOE: renderToe(g, toe, toeDuo ? duoTally : toeTally, toeDuo); break;
    case CHESS: renderChess(g, chs, chessLevel == 3 ? chessDuo : chessTally, chessLevel, chessLevel == 3); break;
    case SLEEPINFO: drawSleepInfo(); break;
    case WEATHER: drawWeather(); break;
    case WIFI: {
      const char *st = !haveNet() ? "Up to 4 networks. 2.4 GHz only." : net.busy || netDue ? "Connecting..."
                       : net.failed ? "Failed: check password or hotspot" : netUsed[0] ? "Time and weather updated" : "Up to 4 networks";
      renderWifi(g, wifiSaved, wifiFile.ssid, netUsed, wifiSure, st);
    } break;
    case WIFISCAN:
      page = constrain(page, 0, max(0, (scanN - 1) / SCAN_ROWS));
      renderScan(g, scanList, scanN, page, scanWanted || (net.busy && !scanN), wifiSaved);
      break;
    case WIFIKEY:
      renderKeyboard(g, kb, kbName ? "Network name" : newSsid, kbName ? "Next" : "Save",
                     kbName ? "type the WiFi name" : "password (empty if open)");
      break;
    case SUDOKU: renderSudoku(g, sdk, sdkSel); break;
    case SDKMENU: renderSudokuMenu(g, sdk); break;
    case PRAYER: drawPrayer(); break;
    case PROV: drawList("Select province", NPROV + 2, [](int i) {
        return i == 0 ? String("Jakarta (default)") : i == 1 ? String("Use GPS") : String(PROVINCES[i - 2].name); }); break;
    case CITY: drawList(PROVINCES[selProv].name, PROVINCES[selProv].count, [](int i) {
        return String(CITIES[PROVINCES[selProv].first + i].name); }); break;
    case SETTINGS: drawSettings(); break;
    case CLOCKSET: drawClockSet(); break;
    case ALERT: drawAlert(); break;
  }
  g.pushSprite(0, 0);
  dirty = false; lastDraw = millis();
}

// ---------- Sentuhan ----------
static void startSleep(bool test);
static void notice(const char *a, const char *b);
static void go(Screen s) { scr = s; page = 0; dirty = true; }
static bool in(int x, int y, int bx, int by, int bw, int bh) { return x >= bx && x < bx + bw && y >= by && y < by + bh; }
static void openClock() {
  if (timeValid) {
    struct tm t = localNow();
    editY = t.tm_year + 1900; editMo = t.tm_mon + 1; editD = t.tm_mday; editH = t.tm_hour; editMi = t.tm_min;
  }
  go(CLOCKSET);
}

static void tap(int x, int y) {
  dirty = true;
  if (scr == ALERT) { if (in(x, y, 60, 170, 200, 50)) { audioStop(); go(HOME); } return; }
  if (scr == POMOSET && in(x, y, 0, 0, 76, 40)) { go(POMO); return; }
  if (scr == WIFI && in(x, y, 0, 0, 76, 40)) { go(SETTINGS); return; }
  if ((scr == WIFISCAN || scr == WIFIKEY) && in(x, y, 0, 0, 76, 40)) { scanWanted = false; wifiSure = -1; go(WIFI); return; }
  bool calcScr = scr == CALC;   // tombol Home kalkulator lebih sempit dan tinggi
  if (scr == LIBRARY && in(x, y, 0, 0, 76, 40)) { go(PLAYER); return; }
  bool board = scr == MINES || scr == FOUR || scr == TOE || scr == CHESS;   // pojok kiri atas = papan
  if (board && x >= 240 && y < 40) { go(GAMES); return; }
  if (scr != HOME && scr != SUDOKU && !board && in(x, y, 0, 0, calcScr ? 60 : 76, calcScr ? 62 : 40)) { audioStop(); go(HOME); return; }
  switch (scr) {
    case HOME:
      if (y >= 140) go(PRAYER);
      else if (x >= 188 && y < 126) {   // ketuk cuaca: prediksi per jam
        go(WEATHER);
        if (!net.hN || millis() - net.wxAt > 1800000UL) netDue = true;
      }
      else if (!timeValid) openClock();
      else go(MENU);
      break;
    case MENU: {
      if (y < 46 || y >= 238) break;
      int i = (y - 46) / 48 * 2 + (x >= 160);
      if (i >= 7) { cfg.mute = !cfg.mute; if (cfg.mute) audioStop(); save(); }
      else if (i == 0) go(PRAYER);
      else if (i == 1) go(PROV);
      else if (i == 2) go(CALC);
      else if (i == 3) go(POMO);
      else if (i == 4) go(GAMES);
      else if (i == 5) { player.scan(prefs); go(PLAYER); }
      else go(SETTINGS);
    } break;
    case GAMES: {
      if (y < 46 || y >= 232) break;
      int row = (y - 46) / 64, i = row == 2 ? 4 : row * 2 + (x >= 160);
      if (i == 0) go(sdk.ready && !sdkSolved(sdk) ? SUDOKU : SDKMENU);
      else if (i == 4) {
        go(CHESS);
        if (chs.cpuTurn(chessLevel == 3)) cpuAt = (millis() + 600) | 1;
      } else go(i == 1 ? MINES : i == 2 ? FOUR : TOE);
    } break;
    case MINES:
      if (x < 240) {
        int c = (x - 3) / 26, r = (y - 3) / 26;
        if (x >= 3 && y >= 3 && c < 9 && r < 9) {
          if (!mines.placed) mineTick = millis();
          mines.tap(r * 9 + c, esp_random);
        }
      }
      else if (y >= 204) mines.reset();
      else if (y >= 94 && y < 140) mines.flagMode = false;
      else if (y >= 140 && y < 188) mines.flagMode = true;
      break;
    case FOUR:
      if (x < 240) {
        if (!four.cpuTurn && four.play(constrain((x - 2) * 7 / 236, 0, 6), fourDuo ? four.turn() : 1)) {
          if (fourDuo) four.cpuTurn = false;
          count(fourDuo ? duo4Tally : fourTally, four.winner);
          if (fourDuo) prefs.putBytes("duo4", &duo4Tally, sizeof(Tally));
          if (four.cpuTurn) cpuAt = (millis() + 350) | 1;
        }
      }
      else if (y >= 204) four.reset();
      else if (y >= 160 && y < 200) {   // Easy -> Hard -> 2 Players
        if (fourDuo) { fourDuo = false; fourTally.hard = false; four.reset(); }
        else if (fourTally.hard) { fourDuo = true; four.reset(); }
        else fourTally.hard = true;
        saveTally(); prefs.putBool("duoF", fourDuo);
      }
      break;
    case TOE:
      if (x < 234) {
        int c = (x - 6) / 76, r = (y - 6) / 76;
        if (!toe.cpuTurn && x >= 6 && y >= 6 && c < 3 && r < 3 && toe.play(r * 3 + c, toeDuo ? toe.turn() : 1)) {
          if (toeDuo) toe.cpuTurn = false;
          count(toeDuo ? duoTally : toeTally, toe.winner);
          if (toeDuo) prefs.putBytes("duo3", &duoTally, sizeof(Tally));
          if (toe.cpuTurn) cpuAt = (millis() + 350) | 1;
        }
      }
      else if (y >= 204) toe.reset();
      else if (y >= 162 && y < 200) {   // Easy -> Hard -> 2 Players
        if (toeDuo) { toeDuo = false; toeTally.hard = false; toe.reset(); }
        else if (toeTally.hard) { toeDuo = true; toe.reset(); }
        else toeTally.hard = true;
        saveTally(); prefs.putBool("duo", toeDuo);
      }
      break;
    case CHESS: {
      bool duo = chessLevel == 3;
      bool popup = x >= 36 && x < 208 && y >= 110 && y < 154;
      if (chs.picking) {   // pilih warna; ketuk di luar = batal
        if (popup) chs.reset(x < 122); else chs.picking = false;
      } else if (chs.promoFrom >= 0) {
        static const int P[4] = {chess::Queen, chess::Rook, chess::Bishop, chess::Knight};
        if (popup && chs.promote(P[min((x - 36) / 43, 3)])) chessCount();
        else chs.promoFrom = chs.promoTo = -1;
      } else if (x < 240) {
        if (!chs.cpuTurn(duo) && chs.touch(chessSquareAt(chs, x, y))) chessCount();
      }
      else if (y >= 204) chs.picking = true;
      else if (y >= 164 && y < 200) {   // Easy -> Medium -> Hard -> 2 Players, papan tetap
        chessLevel = (chessLevel + 1) % 4;
        chs.sel = -1;
        prefs.putInt("chLvl", chessLevel);
      }
      // jeda lebih lama setelah ganti level, agar masih bisa diganti lagi
      cpuAt = chs.cpuTurn(chessLevel == 3) ? (millis() + (x >= 240 ? 1500 : 350)) | 1 : cpuAt;
    } break;
    case PLAYER:
      if (y < 40) { if (x >= 232) { player.scan(prefs); libPage = player.cur / LIB_ROWS; go(LIBRARY); } }
      else if (x >= 272 && y >= 52 && y < 160 && (y < 96 || y >= 114)) {
        cfg.volume = constrain(cfg.volume + (y < 96 ? 10 : -10), 0, 100); codec.setVolume(cfg.volume); save();
      }
      else if (y >= 166 && y < 192 && x >= 40 && x < 280) player.seek((long)constrain(x - 48, 0, 224) * player.info.sec / 224);
      else if (y >= 194) {
        int k = constrain((x - 2) / 53, 0, 5);
        if (k == 0) player.select(player.cur - 1, player.playing);
        else if (k == 1) player.seek(player.seconds() - 10);
        else if (k == 2) player.toggle();
        else if (k == 3) player.seek(player.seconds() + 10);
        else if (k == 4) player.select(player.cur + 1, player.playing);
        else player.stop();
      }
      break;
    case LIBRARY:
      if (y < 40) { if (x >= 180) player.nextSleep(); }
      else if (y >= 200) {
        if (x < 110) libPage = (libPage + libPages() - 1) % libPages();
        else if (x >= 210) libPage = (libPage + 1) % libPages();
      } else if (y >= 42 && y < 42 + LIB_ROWS * 31) {
        int i = libPage * LIB_ROWS + (y - 42) / 31;
        if (i < (int)player.files.size()) { player.select(i, true); go(PLAYER); }
      }
      break;
    case CALC:
      if (y >= 64 && y < 239) calc.key(CALC_KEYS[min((y - 64) / 35, 4) * 4 + constrain((x - 4) / 79, 0, 3)]);
      break;
    case POMO:
      audioStop();
      if (x < 214) break;
      if (y >= 46 && y < 122) { pomoFocus = POMO_MIN[(y - 46) / 38]; pomoBreak = false; pomoReset(); prefs.putUChar("pomo", pomoFocus); }
      else if (y >= 122 && y < 160) { pomoEdit = pomoCustom; go(POMOSET); }
      else if (y >= 162 && y < 200) { pomoRunning = !pomoRunning; pomoTick = millis(); }
      else if (y >= 202) { pomoBreak = false; pomoReset(); }
      break;
    case POMOSET:
      if (y >= 130 && y < 188) {
        if (x < 58) pomoEdit = max(pomoEdit - 1, POMO_LO);
        else if (x >= 262) pomoEdit = min(pomoEdit + 1, POMO_HI);
        else { sliding = true; pomoEdit = pomoFromX(x); }
      } else if (y >= 194 && in(x, y, 60, 194, 200, 46)) {
        pomoCustom = pomoFocus = pomoEdit;
        pomoBreak = false; pomoReset();
        prefs.putUChar("pomo", pomoFocus); prefs.putUChar("pomoC", pomoCustom);
        go(POMO);
      }
      break;
    case SUDOKU:
      if (x < 240) {
        int c = (x - SDK_X) / SDK_C, r = (y - SDK_Y) / SDK_C;
        if (c >= 0 && c < 9 && r >= 0 && r < 9) sdkSel = r * 9 + c;
      } else if (y < 38) go(HOME);
      else if (y >= 204) go(SDKMENU);
      else if (y >= 40 && y < 200) {
        int i = (y - 40) / 32 * 2 + (x >= 279);
        if (sdkSel >= 0 && !sdk.given[sdkSel] && !sdkSolved(sdk)) {
          sdk.cell[sdkSel] = i < 9 ? i + 1 : 0;
          prefs.putBytes("sdk", &sdk, sizeof(sdk));
        }
      }
      break;
    case SDKMENU:
      if (x < 40 || x >= 280) break;
      if (y >= 48 && y < 186) {
        g.fillScreen(C_BG); text("Generating...", 160, 120, &fonts::FreeSans12pt7b, C_TXT, middle_center); g.pushSprite(0, 0);
        sdkNew(sdk, (y - 48) / 46, esp_random);
        sdkSel = -1; prefs.putBytes("sdk", &sdk, sizeof(sdk)); lastTouch = millis(); go(SUDOKU);
      } else if (y >= 188 && y < 228 && sdk.ready && !sdkSolved(sdk)) go(SUDOKU);
      break;
    case PRAYER: {
      int i = (y - 42) / 28;
      if (y >= 42 && i < NPRAY) { cfg.mode[i] = (cfg.mode[i] + 1) % 3; save(); }
    } break;
    case PROV: case CITY: {
      int count = scr == PROV ? NPROV + 2 : PROVINCES[selProv].count;
      int pages = (count + ROWS - 1) / ROWS;
      if (in(x, y, 0, 200, 110, 40)) page = (page + pages - 1) % pages;
      else if (in(x, y, 210, 200, 110, 40)) page = (page + 1) % pages;
      else if (y >= 42 && y < 42 + ROWS * 39) {
        int i = page * ROWS + (y - 42) / 39;
        if (i >= count) break;
        if (scr == CITY) { cfg.city = PROVINCES[selProv].first + i; cityChanged(); go(HOME); }
        else if (i < 2) { cfg.city = i == 0 ? -1 : -2; cityChanged(); go(HOME); }
        else { selProv = i - 2; go(CITY); }
      }
    } break;
    case WEATHER:
      if (y >= 200) {
        if (x < 106) page = max(page - 1, 0);
        else if (x < 214) netDue = true;
        else page++;   // dibatasi saat digambar
      }
      break;
    case WIFI: {
      int sure = wifiSure; wifiSure = -1;
      if (y >= 198) {
        if (x >= 160) netDue = true;
        else if (wifiSaved.n >= WIFI_MAX) notice("List is full", "Delete a network first");
        else { go(WIFISCAN); askScan(); }
      } else if (x >= 250 && y >= 42) {
        int i = (y - 42) / 36;
        if (i < wifiSaved.n) {
          if (sure == i) { wifiSaved.remove(i); wifiSave(); } else wifiSure = i;
        }
      }
    } break;
    case WIFISCAN:
      if (y >= 194) {
        if (x < 108) askScan();
        else if (x < 212) { kbName = true; kb.start(32); go(WIFIKEY); }
        else page = (page + 1) * SCAN_ROWS < scanN ? page + 1 : 0;
      } else if (y >= 42 && !net.busy && !scanWanted) {
        int i = page * SCAN_ROWS + (y - 42) / 38;
        if ((y - 42) / 38 < SCAN_ROWS && i < scanN) {
          askPassword(scanList[i].ssid);
          if (scanList[i].open && wifiSaved.add(newSsid, "")) { wifiSave(); netDue = true; go(WIFI); }
          else go(WIFIKEY);
        }
      }
      break;
    case WIFIKEY:
      if (in(x, y, 244, 0, 76, 40)) {
        if (kbName) { if (kb.text[0]) askPassword(kb.text); }
        else if (kb.text[0] && strlen(kb.text) < 8) notice("Password too short", "WiFi needs at least 8");
        else if (wifiSaved.add(newSsid, kb.text)) { wifiSave(); netUsed[0] = 0; netDue = true; go(WIFI); }
        else notice("List is full", "Delete a network first");
      } else kbTap(kb, x, y);
      break;
    case SETTINGS:
      if (in(x, y, 4, 42, 312, 34)) cfg.fajr = cfg.fajr == 20 ? 18 : 20;
      else if (y >= 80 && y < 114) { cfg.bright = constrain(cfg.bright + (x < 160 ? -30 : 30), 30, 240); lcd.backlight().setBrightness(cfg.bright); }
      else if (y >= 118 && y < 152) { cfg.volume = constrain(cfg.volume + (x < 160 ? -10 : 10), 0, 100); codec.setVolume(cfg.volume); }
      else if (y >= 156 && y < 190) {
        if (x < 108) startBeep();
        else if (x < 212) { if (!startMp3("/azan.mp3")) startBeep(); }
        else startSleep(true);
      }
      else if (y >= 194 && y < 228) {
        if (x < 108) { openClock(); break; }
        if (x < 212) { wifiSure = -1; go(WIFI); break; }
        offIdx = (offIdx + 1) % 3; prefs.putUChar("off", offIdx);
      }
      save(); break;
    case CLOCKSET: {
      int i = constrain((x - 4) / 63, 0, 4);
      int d = (y >= 66 && y < 106) ? 1 : (y >= 154 && y < 194) ? -1 : 0;
      auto wrap = [](int v, int lo, int hi) { return v > hi ? lo : v < lo ? hi : v; };
      if (d) {
        if (i == 0) editD = wrap(editD + d, 1, 31);
        if (i == 1) editMo = wrap(editMo + d, 1, 12);
        if (i == 2) editY = wrap(editY + d, 2026, 2040);
        if (i == 3) editH = wrap(editH + d, 0, 23);
        if (i == 4) editMi = wrap(editMi + d, 0, 59);
      } else if (in(x, y, 80, 200, 160, 36)) {
        setClock(utcFrom(editY, editMo, editD, editH, editMi, 0) - curTz() * 3600);
        go(HOME);
      }
    } break;
    default: break;
  }
}

static void wake() {
  lastTouch = millis();
  if (asleep) {
    asleep = false;
    Wire.end(); Wire.begin(PIN_SDA, PIN_SCL); Wire.setClock(100000);
    lcd.backlight().init(cfg.bright);   // siapkan ulang pengendali lampu latar
    dirty = true;
  }
}

// GT911 dibaca lewat Wire (bukan driver I2C kedua milik LovyanGFX); konversi koordinat tetap sama
static bool readTouch(int &x, int &y) {
  static bool held = false;
  static int hx = 0, hy = 0;
  Wire.beginTransmission(0x5D); Wire.write(0x81); Wire.write(0x4E);
  if (Wire.endTransmission(false) || Wire.requestFrom(0x5D, 1) != 1) return held = false;
  uint8_t st = Wire.read();
  if (!(st & 0x80)) { x = hx; y = hy; return held; }   // belum ada data baru
  held = false;
  if (st & 0x0F) {
    Wire.beginTransmission(0x5D); Wire.write(0x81); Wire.write(0x50);
    if (!Wire.endTransmission(false) && Wire.requestFrom(0x5D, 4) == 4) {
      lgfx::touch_point_t tp = {};
      tp.x = Wire.read(); tp.x |= Wire.read() << 8;
      tp.y = Wire.read(); tp.y |= Wire.read() << 8;
      tp.size = 1;
      lcd.convertRawXY(&tp, 1);
      hx = tp.x; hy = tp.y; held = true;
    }
  }
  i2cReg16(0x5D, 0x814E, 0);
  x = hx; y = hy; return held;
}

static void screenOff() { asleep = true; lcd.backlight().setBrightness(0); }

// Tombol wake: nyala/mati layar. Tombol boot: hanya menyalakan. Sentuhan tidak menyalakan layar.
static void buttonLoop() {
  static bool wakeDown = false, bootDown = false;
  static uint32_t lastPress = 0;
  bool w = !exRead(EX_BTN), b = !digitalRead(0);
  bool wp = w && !wakeDown && millis() - lastPress > 250, bp = b && !bootDown;
  wakeDown = w; bootDown = b;
  if (!wp && !bp) return;
  if (wp) peek = false;
  if (scr != ALERT) nightWake = false;   // tombol saat menunggu: tetap menyala
  lastPress = millis();
  bool alerting = scr == ALERT;
  audioStop();
  if (alerting) go(HOME);
  if (asleep || alerting || bp) wake(); else screenOff();
}

static void pomoLoop() {
  if (!pomoRunning) return;
  uint32_t now = millis(), step = now - pomoTick;
  int before = pomoSec();
  pomoTick = now;
  if (step < pomoLeft) {
    pomoLeft -= step;
    if (scr == POMO) {
      lastTouch = now;   // layar tidak mati sendiri saat timer dilihat
      if (pomoSec() != before) dirty = true;
    }
    return;
  }
  if (!pomoBreak) pomoDone++;
  pomoBreak = !pomoBreak;
  pomoReset();
  wake();
  if (scr != ALERT) { go(POMO); if (!cfg.mute) startBeep(); }
}

static void notice(const char *a, const char *b) {
  wake();
  g.fillScreen(C_BG);
  text(a, 160, 100, &fonts::FreeSansBold12pt7b, C_WARN, middle_center);
  text(b, 160, 140, &fonts::FreeSans9pt7b, C_TXT, middle_center);
  g.pushSprite(0, 0);
  delay(3000);
  lastTouch = millis(); dirty = true;
}

#define WAKE_LEAD 120        // bangun 2 menit sebelum waktu salat
#define TEST_WAKE 180        // uji bangun: 3 menit
static uint32_t firedAt = 0, nightSince = 0;

// Waktu salat berikutnya yang berbunyi: detik dari sekarang (0 = tidak ada)
static uint32_t nextAlarm(int &idx, int &minute) {
  if (!timeValid || cfg.mute) return 0;
  struct tm t = localNow();
  long now = t.tm_hour * 3600L + t.tm_min * 60 + t.tm_sec;
  for (int day = 0; day < 2; day++) {
    time_t at = time(nullptr) + curTz() * 3600 + day * 86400;
    struct tm d; gmtime_r(&at, &d);
    int p[NPRAY]; todayTimes(d, p);
    for (int i = 0; i < NPRAY; i++) {
      long s = day * 86400L + p[i] * 60L - now;
      if (cfg.mode[i] && s > 5) { idx = i; minute = p[i]; return s; }
    }
  }
  return 0;
}

static void goSleep(bool test = false) {
  int i, m;
  uint32_t s = nextAlarm(i, m), timer = 0;
  if (s) timer = s > WAKE_LEAD + 5 ? s - WAKE_LEAD : 5;
  if (test) timer = TEST_WAKE;
  audioStop(); codec.end();
  sleepMark(prefs, loraSleep(), timer, test);
  Serial1.end(); pinMode(17, INPUT);   // TX jangan menyuplai GPS yang sudah mati
  prefs.end(); SD_MMC.end();
  sleepNow(timer);
}

// Dipanggil pemakai: beri tahu kapan akan bangun, lalu tidur
static void startSleep(bool test) {
  if (pomoRunning) { notice("Pomodoro running", "Pause it before sleeping"); return; }
  if (!timeValid) { notice("Clock not set", "Set the clock first"); return; }
  int i, m;
  char b[48];
  if (test) notice("Wake test", "Wakes in 3 minutes and sounds");
  else if (nextAlarm(i, m)) {
    snprintf(b, sizeof b, "Wakes for %s at %02d:%02d", PNAME[i], m / 60, m % 60);
    notice("Deep sleep", b);
  } else notice("Deep sleep", "No adhan: muted or all off");
  goSleep(test);
}

// Setelah dibangunkan timer: tunggu azan selesai, lalu tidur lagi
static void nightLoop() {
  if (!nightWake) return;
  if (!firedAt) {
    if (millis() - nightSince > 300000) goSleep();   // azan tidak jadi berbunyi
    return;
  }
  if (!playing && millis() - firedAt > (scr == ALERT ? 60000u : 15000u)) goSleep();
}

// Setelah bangun, tidur lagi dalam 10 detik bila tidak disentuh.
// Bila WiFi masih mengukur selisih jam, ditunggu paling lama 25 detik.
static void peekLoop() {
  if (!peek) return;
  if (scr != SLEEPINFO) { peek = false; return; }
  uint32_t t = millis() - peekSince;
  bool measuring = haveNet() && !sleepLog[0].measured;
  if (t < 10000 || (measuring && t < 25000)) return;
  goSleep();
}

// Tahan USER/BOOT 2 detik untuk deep sleep
static void sleepHoldLoop() {
  static bool armed = false;   // tombol harus pernah dilepas sejak menyala
  static uint32_t since = 0;
  if (digitalRead(0)) { armed = true; since = 0; return; }
  if (!armed) return;
  if (!since) since = millis() | 1;
  if (millis() - since < 2000) return;
  since = 0; armed = false;
  nightWake = false;
  startSleep(false);
}

static void alertLoop() {
  static int lastKey = -1;
  if (!timeValid) return;
  struct tm t = localNow(); int p[NPRAY]; todayTimes(t, p);
  int now = t.tm_hour * 60 + t.tm_min;
  for (int i = 0; i < NPRAY; i++) {
    int key = t.tm_yday * 1440 + now;
    if (p[i] != now || key == lastKey) continue;
    lastKey = key;
    if (nightWake) firedAt = millis() | 1;
    alertTest = false;
    if (cfg.mute || cfg.mode[i] == 0) return;
    alertIdx = i; wake(); go(ALERT);
    bool ok = false;
    if (cfg.mode[i] == 2) ok = (i == SUBUH && startMp3("/azan_subuh.mp3")) || startMp3("/azan.mp3");
    if (!ok) startBeep();
    return;
  }
}

void setup() {
  sleepBoot();
  Serial.begin(115200);
  pinMode(0, INPUT_PULLUP);
  powerUp();
  lcd.init();
  Wire.end(); Wire.begin(PIN_SDA, PIN_SCL); Wire.setClock(100000);
  g.setPsram(true); g.setColorDepth(16); g.createSprite(320, 240);

  prefs.begin("l2dash");
  if (prefs.getBytesLength("cfg") == sizeof(cfg)) prefs.getBytes("cfg", &cfg, sizeof(cfg));
  if (cfg.city >= (int)(sizeof(CITIES) / sizeof(CITIES[0]))) cfg.city = -1;
  lcd.backlight().setBrightness(cfg.bright);
  offIdx = prefs.getUChar("off", 1) % 3;
  pomoFocus = constrain((int)prefs.getUChar("pomo", 25), POMO_LO, POMO_HI);
  pomoCustom = constrain((int)prefs.getUChar("pomoC", 50), POMO_LO, POMO_HI);
  pomoReset();
  if (prefs.getBytesLength("sdk") == sizeof(sdk)) prefs.getBytes("sdk", &sdk, sizeof(sdk));

  SD_MMC.setPins(2, 3, 1);
  sdOk = SD_MMC.begin("/sdcard", true);
  audioBegin(cfg.volume);
  Serial1.begin(9600, SERIAL_8N1, 18, 17);
  timeValid = time(nullptr) > 1750000000;   // jam bertahan setelah restart lunak
  wifiBegin();
  audioHook = playerPauseForAlarm;
  gameTick = thinkTick;
  chessLevel = constrain(prefs.getInt("chLvl", 0), 0, 3);
  if (prefs.getBytesLength("chTal") == sizeof(Tally)) prefs.getBytes("chTal", &chessTally, sizeof(Tally));
  if (prefs.getBytesLength("chDuo") == sizeof(Tally)) prefs.getBytes("chDuo", &chessDuo, sizeof(Tally));
  toeDuo = prefs.getBool("duo", false);
  fourDuo = prefs.getBool("duoF", false);
  if (prefs.getBytesLength("duo4") == sizeof(Tally)) prefs.getBytes("duo4", &duo4Tally, sizeof(Tally));
  if (prefs.getBytesLength("duo3") == sizeof(Tally)) prefs.getBytes("duo3", &duoTally, sizeof(Tally));
  if (prefs.getBytesLength("tally4") == sizeof(Tally)) prefs.getBytes("tally4", &fourTally, sizeof(Tally));
  if (prefs.getBytesLength("tally3") == sizeof(Tally)) prefs.getBytes("tally3", &toeTally, sizeof(Tally));
  sleepLoadLog(prefs);
  sleepCheck(prefs);
  if (fromSleep) {
    sleepAddRecord(prefs); scr = SLEEPINFO;
    if (wokeByTimer()) {
      nightWake = true; nightSince = millis();
      if (mark.test) {   // uji bangun: langsung bunyikan
        alertTest = true; scr = ALERT; firedAt = millis() | 1;
        if (!startMp3("/azan.mp3")) startBeep();
      }
    } else peek = true;
  }
  lastTouch = millis(); peekSince = millis();
}

void loop() {
  static bool down = false;
  static uint32_t lastPoll = 0, lastSec = 0;
  audioLoop();
  if (player.loop() && (scr == PLAYER || scr == LIBRARY)) dirty = true;
  spectrumLoop();
  cpuLoop();
  mineLoop();
  gpsLoop();
  if (millis() - lastPoll > 30) {
    lastPoll = millis();
    int x, y;
    bool t = readTouch(x, y);
    if (t && !down && scr != ALERT) nightWake = false;   // dipakai: tetap menyala
    if (t && !down && !asleep) { lastTouch = millis(); tap(x, y); }   // layar mati: sentuhan diabaikan
    if (t) { lastTouch = millis(); peek = false; }
    if (!t || scr != POMOSET) sliding = false;
    else if (sliding && pomoFromX(x) != pomoEdit) { pomoEdit = pomoFromX(x); dirty = true; }   // geser slider
    down = t;
    buttonLoop();
    pomoLoop();
    sleepHoldLoop();
    peekLoop();
    nightLoop();
  }
  static uint32_t seenNtp = 0;
  if (ntpCount != seenNtp) {
    seenNtp = ntpCount;
    sleepMeasured(prefs, ntpTimeUs, ntpAtUs);
    timeValid = true; dirty = true;
  }
  if (millis() - lastSec > 500) {
    lastSec = millis();
    wifiLoop();
    static int shownSec = -1;
    if (scr == PLAYER && player.playing && player.seconds() != shownSec) { shownSec = player.seconds(); dirty = true; }
    alertLoop();
    if (!asleep && OFF_MS[offIdx] && millis() - lastTouch > OFF_MS[offIdx] && scr != ALERT) screenOff();
  }
  if (!asleep && (dirty || (scr == HOME && millis() - lastDraw > 10000))) draw();
  delay(playing ? 0 : player.playing ? 1 : 5);
}
