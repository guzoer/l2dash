// L2 Dash: menu, jadwal sholat, kalkulator, pomodoro, sudoku untuk Wio Tracker L2 Pro
#include "hw.h"
#include "audio.h"
#include "cities.h"
#include "prayer.h"
#include "home.h"
#include "apps.h"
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

enum Screen { HOME, MENU, PRAYER, PROV, CITY, SETTINGS, CLOCKSET, ALERT, CALC, POMO, SUDOKU, SDKMENU, POMOSET, SLEEPINFO };
static Screen scr = HOME;
static int page = 0, selProv = 0, alertIdx = 0;
static bool dirty = true, asleep = false, timeValid = false, sdOk = false;
static uint32_t lastTouch = 0, lastDraw = 0;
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

static void save() { prefs.putBytes("cfg", &cfg, sizeof(cfg)); }

static double curLat() { return cfg.city >= 0 ? CITIES[cfg.city].lat : cfg.city == -2 ? cfg.gpsLat : -6.1754; }
static double curLon() { return cfg.city >= 0 ? CITIES[cfg.city].lon : cfg.city == -2 ? cfg.gpsLon : 106.8272; }
static int curTz() { return cfg.city >= 0 ? CITIES[cfg.city].tz : cfg.city == -2 ? cfg.gpsTz : 7; }
static String cityName() { return cfg.city >= 0 ? CITIES[cfg.city].name : cfg.city == -2 ? "GPS location" : "Jakarta"; }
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
  if (cfg.city == -2 && (fabsf(la - cfg.gpsLat) > 0.05f || fabsf(lo - cfg.gpsLon) > 0.05f)) {
    cfg.gpsLat = la; cfg.gpsLon = lo;
    cfg.gpsTz = lo < 114.6f ? 7 : lo < 125.9f ? 8 : 9;   // perkiraan untuk Indonesia
    if (lo < 95 || lo > 142) cfg.gpsTz = lroundf(lo / 15);
    save(); dirty = true;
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
static void wifiBegin() {
  if (!sdOk) return;
  File f = SD_MMC.open("/wifi.txt");
  if (!f) return;
  netSsid = f.readStringUntil('\n'); netPass = f.readStringUntil('\n');
  f.close(); netSsid.trim(); netPass.trim();
}
static void wifiLoop() {
  if (net.synced) { net.synced = false; timeValid = true; dirty = true; }
  if (net.fresh) { net.fresh = false; dirty = true; }
  // tiap 30 menit; bila gagal coba lagi setelah 5 menit
  if (!net.busy && (netDue || millis() - lastNet > (net.failed ? 300000UL : 1800000UL))) {
    netDue = false; lastNet = millis(); netStart(curLat(), curLon());
  }
}
// Kota berganti: buang cuaca lama dan ambil ulang
static void cityChanged() { net.hasWx = false; netDue = true; save(); }

// ---------- Tampilan ----------
#define C_BG   0x0000
#define C_CARD 0x18E3
#define C_ACC  0x2D6B
#define C_DIM  0x8410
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
  text(title, 82, 20, &fonts::FreeSansBold9pt7b, C_TXT);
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
  d.wxNote = !netSsid.length() ? "add wifi.txt" : net.busy ? "loading..." : "failed";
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
  button(4, 156, 154, 34, "Test beep");  button(162, 156, 154, 34, "Test adhan");
  button(4, 194, 154, 34, "Set clock"); button(162, 194, 154, 34, String("Screen off: ") + OFF_NAME[offIdx]);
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

static void drawAlert() {
  text("Time for", 160, 40, &fonts::FreeSans12pt7b, C_DIM, middle_center);
  text(PNAME[alertIdx], 160, 90, &fonts::FreeSansBold24pt7b, C_TXT, middle_center);
  text(cityName(), 160, 130, &fonts::FreeSans9pt7b, C_DIM, middle_center);
  button(60, 170, 200, 50, "Stop", C_ACC);
}

static int pomoSec() { return (pomoLeft + 999) / 1000; }
static void drawPomo() {
  renderPomo(g, {pomoSec(), (int)(pomoTotal() / 1000), pomoRunning, pomoBreak, pomoFocus, pomoDone, pomoCustom});
}

static uint32_t peekSince = 0;

static void drawSleepInfo() {
  header("Sleep test");
  struct tm t = localNow(); char b[64];
  snprintf(b, sizeof b, "%02d:%02d", t.tm_hour, t.tm_min);
  text(timeValid ? b : "--:--", 160, 66, &fonts::FreeSansBold24pt7b, C_TXT, middle_center);
  const SleepRec &r = sleepLog[0];
  snprintf(b, sizeof b, "Slept %luh %lum   Batt %d%% > %d%%", (unsigned long)(r.secs / 3600), (unsigned long)(r.secs / 60 % 60), pctOf(r.mv0), pctOf(r.mv1));
  text(b, 160, 102, &fonts::FreeSans9pt7b, C_TXT, middle_center);
  snprintf(b, sizeof b, "%.2f V > %.2f V    LoRa sleep: %s", r.mv0 / 1000.0f, r.mv1 / 1000.0f, r.lora ? "yes" : "NO");
  text(b, 160, 121, &fonts::DejaVu12, C_DIM, middle_center);
  if (r.measured) snprintf(b, sizeof b, "Clock was %.1f s %s", fabsf(r.err), r.err >= 0 ? "slow" : "fast");
  else snprintf(b, sizeof b, netSsid.length() ? "Measuring via WiFi..." : "No wifi.txt: not measured");
  text(b, 160, 140, &fonts::FreeSansBold9pt7b, C_WARN, middle_center);
  // info diagnosis: penyebab reset dan penyebab bangun
  snprintf(b, sizeof b, "rst %d / wake %d", (int)esp_reset_reason(), (int)esp_sleep_get_wakeup_cause());
  text(b, 312, 20, &fonts::DejaVu12, C_DIM, middle_right);
  if (peek) text("Touch to stay awake", 312, 160, &fonts::DejaVu12, C_WARN, middle_right);
  text("Previous:", 8, 160, &fonts::FreeSans9pt7b, C_DIM);
  for (int i = 1; i < SLEEP_LOG; i++) {
    const SleepRec &p = sleepLog[i];
    if (!p.secs) continue;
    char e[24] = "not measured";
    if (p.measured) snprintf(e, sizeof e, "%.1f s %s", fabsf(p.err), p.err >= 0 ? "slow" : "fast");
    snprintf(b, sizeof b, "%luh %lum:  %s,  %.2f > %.2fV", (unsigned long)(p.secs / 3600), (unsigned long)(p.secs / 60 % 60), e, p.mv0 / 1000.0f, p.mv1 / 1000.0f);
    text(b, 8, 160 + i * 22, &fonts::FreeSans9pt7b, C_DIM);
  }
}

static void draw() {
  g.fillScreen(C_BG);
  switch (scr) {
    case HOME: drawHome(); break;
    case MENU: renderMenu(g, cfg.mute); break;
    case CALC: renderCalc(g, calc); break;
    case POMO: drawPomo(); break;
    case POMOSET: renderPomoSet(g, pomoEdit); break;
    case SLEEPINFO: drawSleepInfo(); break;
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
  bool calcScr = scr == CALC;   // tombol Home kalkulator lebih sempit dan tinggi
  if (scr != HOME && scr != SUDOKU && in(x, y, 0, 0, calcScr ? 60 : 76, calcScr ? 62 : 40)) { audioStop(); go(HOME); return; }
  switch (scr) {
    case HOME:
      if (y >= 140) go(PRAYER);
      else if (x >= 188 && y < 126) netDue = true;   // ketuk cuaca: perbarui
      else if (!timeValid) openClock();
      else go(MENU);
      break;
    case MENU: {
      if (y < 46 || y >= 238) break;
      int i = (y - 46) / 48 * 2 + (x >= 160);
      if (i >= 6) { cfg.mute = !cfg.mute; if (cfg.mute) audioStop(); save(); }
      else if (i == 0) go(PRAYER);
      else if (i == 1) go(PROV);
      else if (i == 2) go(CALC);
      else if (i == 3) go(POMO);
      else if (i == 4) go(sdk.ready && !sdkSolved(sdk) ? SUDOKU : SDKMENU);
      else go(SETTINGS);
    } break;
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
    case SETTINGS:
      if (in(x, y, 4, 42, 312, 34)) cfg.fajr = cfg.fajr == 20 ? 18 : 20;
      else if (y >= 80 && y < 114) { cfg.bright = constrain(cfg.bright + (x < 160 ? -30 : 30), 30, 240); lcd.backlight().setBrightness(cfg.bright); }
      else if (y >= 118 && y < 152) { cfg.volume = constrain(cfg.volume + (x < 160 ? -10 : 10), 0, 100); codec.setVolume(cfg.volume); }
      else if (y >= 156 && y < 190) { if (x < 160) startBeep(); else if (!startMp3("/azan.mp3")) startBeep(); }
      else if (y >= 194 && y < 228) {
        if (x < 160) { openClock(); break; }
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

static void goSleep() {
  audioStop(); codec.end();
  sleepMark(prefs, loraSleep());
  Serial1.end(); pinMode(17, INPUT);   // TX jangan menyuplai GPS yang sudah mati
  prefs.end(); SD_MMC.end();
  sleepNow();
}

// Setelah bangun, tidur lagi dalam 10 detik bila tidak disentuh.
// Bila WiFi masih mengukur selisih jam, ditunggu paling lama 25 detik.
static void peekLoop() {
  if (!peek) return;
  if (scr != SLEEPINFO) { peek = false; return; }
  uint32_t t = millis() - peekSince;
  bool measuring = netSsid.length() && !sleepLog[0].measured;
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
  if (pomoRunning) { notice("Pomodoro running", "Pause it before sleeping"); return; }
  if (!timeValid) { notice("Clock not set", "Cannot run sleep test"); return; }
  notice("Deep sleep test", "Adhan will NOT sound while asleep");
  goSleep();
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
  sleepLoadLog(prefs);
  sleepCheck(prefs);
  if (fromSleep) { sleepAddRecord(prefs); scr = SLEEPINFO; peek = true; }
  lastTouch = millis(); peekSince = millis();
}

void loop() {
  static bool down = false;
  static uint32_t lastPoll = 0, lastSec = 0;
  audioLoop();
  gpsLoop();
  if (millis() - lastPoll > 30) {
    lastPoll = millis();
    int x, y;
    bool t = readTouch(x, y);
    if (t && !down && !asleep) { lastTouch = millis(); tap(x, y); }   // layar mati: sentuhan diabaikan
    if (t) { lastTouch = millis(); peek = false; }
    if (!t || scr != POMOSET) sliding = false;
    else if (sliding && pomoFromX(x) != pomoEdit) { pomoEdit = pomoFromX(x); dirty = true; }   // geser slider
    down = t;
    buttonLoop();
    pomoLoop();
    sleepHoldLoop();
    peekLoop();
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
    alertLoop();
    if (!asleep && OFF_MS[offIdx] && millis() - lastTouch > OFF_MS[offIdx] && scr != ALERT) screenOff();
  }
  if (!asleep && (dirty || (scr == HOME && millis() - lastDraw > 10000))) draw();
  delay(playing ? 0 : 5);
}
