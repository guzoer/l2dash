#pragma once
// Deep sleep: tahan USER/BOOT 2 detik untuk tidur, tekan untuk bangun, atau bangun sendiri lewat timer.
// Mengukur selisih jam internal terhadap jam internet (NTP) dan pemakaian baterai.
#include "hw.h"
#include <Preferences.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <driver/rtc_io.h>
#include <driver/gpio.h>
#include <SPI.h>
#include <sys/time.h>

struct SleepRec {
  uint32_t secs;          // lama tidur
  float err;              // detik; positif = jam internal terlambat
  uint16_t mv0, mv1;      // tegangan baterai (mV) sebelum dan sesudah
  uint8_t measured, lora; // lora = chip LoRa menerima perintah tidur
};
#define SLEEP_LOG 4
static SleepRec sleepLog[SLEEP_LOG];   // [0] = terbaru

// Penanda tidur disimpan di flash: bila perangkat bangun lewat Launcher,
// penyebab bangun dan memori RTC bisa hilang sebelum aplikasi ini berjalan.
// timer = detik sampai bangun sendiri (0 = tidak ada), test = uji bangun
struct SleepMark { int64_t at; uint16_t mv; uint8_t lora, test; uint32_t timer; };
static SleepMark mark;
static bool fromSleep = false;
static int64_t wakeClockUs, wakeTimerUs;   // jam internal dan timer saat bangun

static int64_t clockUs() { timeval tv; gettimeofday(&tv, nullptr); return tv.tv_sec * 1000000LL + tv.tv_usec; }
static uint16_t mvNow() { float v = batteryVolt(); return v > 2.5f ? (uint16_t)(v * 1000) : 0; }
static int pctOf(uint16_t mv) { return mv ? batteryPercent(mv / 1000.0f) : -1; }

// SX1262: NSS 21, BUSY 8, SCK 4, MISO 5, MOSI 6
static bool loraWaitIdle() {
  for (int i = 0; i < 100 && digitalRead(8); i++) delay(1);
  return !digitalRead(8);
}
static bool loraSleep() {
  pinMode(8, INPUT);
  pinMode(21, OUTPUT); digitalWrite(21, HIGH);
  SPI.begin(4, 5, 6, -1);
  digitalWrite(21, LOW); delay(2); digitalWrite(21, HIGH);   // bangunkan bila sedang tidur
  bool idle = loraWaitIdle();
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
  digitalWrite(21, LOW); SPI.transfer(0x84); SPI.transfer(0x00); digitalWrite(21, HIGH);   // SetSleep, cold start
  SPI.endTransaction();
  delay(2);
  bool slept = idle && digitalRead(8);   // BUSY tetap HIGH selama tidur
  SPI.end();
  pinMode(21, OUTPUT); digitalWrite(21, HIGH);
  gpio_hold_en(GPIO_NUM_21);             // NSS jangan mengambang, agar LoRa tidak terbangun
  return slept;
}

// Dipanggil paling awal di setup(), sebelum jam disinkronkan
static void sleepBoot() {
  wakeClockUs = clockUs(); wakeTimerUs = esp_timer_get_time();
  rtc_gpio_deinit(GPIO_NUM_0);
  gpio_hold_dis(GPIO_NUM_21);
}
static bool wakeClockValid() { return wakeClockUs > 1750000000LL * 1000000LL; }

// Ada penanda = sebelumnya ditidurkan. Penanda dipakai sekali saja.
static void sleepCheck(Preferences &p) {
  fromSleep = p.getBytesLength("smark") == sizeof(mark) && p.getBytes("smark", &mark, sizeof(mark));
  if (fromSleep) p.remove("smark");
}
static void sleepMark(Preferences &p, bool lora, uint32_t timer, bool test) {
  uint16_t mv = mvNow();
  SleepMark m = {clockUs() / 1000000, mv, lora, test, timer};
  p.putBytes("smark", &m, sizeof(m));
}

// Penyebab bangun bisa hilang di Launcher, jadi timer dikenali dari lamanya tidur
static bool wokeByTimer() {
  return fromSleep && mark.timer && wakeClockValid() && wakeClockUs / 1000000 - mark.at + 10 >= (int64_t)mark.timer;
}

static void sleepLoadLog(Preferences &p) {
  if (p.getBytesLength("slog") == sizeof(sleepLog)) p.getBytes("slog", sleepLog, sizeof(sleepLog));
}

// Catatan baru dibuat segera saat bangun; selisih diisi belakangan
static void sleepAddRecord(Preferences &p) {
  memmove(sleepLog + 1, sleepLog, sizeof(SleepRec) * (SLEEP_LOG - 1));
  int64_t s = wakeClockValid() ? wakeClockUs / 1000000 - mark.at : 0;
  sleepLog[0] = {(uint32_t)(s > 0 ? s : 0), 0, mark.mv, mvNow(), 0, mark.lora};
  p.putBytes("slog", sleepLog, sizeof(sleepLog));
}

// trueUs = waktu dari NTP, atTimerUs = nilai esp_timer saat waktu itu diterima
static void sleepMeasured(Preferences &p, int64_t trueUs, int64_t atTimerUs) {
  if (!fromSleep || !wakeClockValid() || sleepLog[0].measured) return;
  sleepLog[0].err = (trueUs - (wakeClockUs + (atTimerUs - wakeTimerUs))) / 1e6f;
  sleepLog[0].measured = 1;
  p.putBytes("slog", sleepLog, sizeof(sleepLog));
}

// Semua penyimpanan dan audio harus sudah ditutup sebelum memanggil ini
static void sleepNow(uint32_t timer) {
  while (!digitalRead(0)) delay(20);   // tunggu tombol dilepas, kalau tidak langsung bangun lagi
  delay(100);
  for (int i = 0; i < 4; i++) i2cReg(0x2C, 0x18 + i, 0);   // lampu latar: PWM 0,
  i2cReg(0x2C, 0x02, 0x00); i2cReg(0x2C, 0x0F, 0x55);      // kanal mati,
  i2cReg(0x2C, 0x00, 0x00);                                // chip standby
  exOutput(EX_TP_INT, 0);
  i2cReg16(0x5D, 0x8040, 0x05);              // panel sentuh tidur
  // Semua keluaran expander LOW (seperti Meshtastic): port 1 lalu port 0 (LCD terakhir)
  Wire.beginTransmission(0x21); Wire.write(3); Wire.write(0); Wire.write(0); Wire.endTransmission();
  Wire.end();
  pinMode(PIN_SDA, INPUT); pinMode(PIN_SCL, INPUT);
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);   // pull-up GPIO0 tetap aktif
  rtc_gpio_pullup_en(GPIO_NUM_0); rtc_gpio_pulldown_dis(GPIO_NUM_0);
  esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);
  if (timer) esp_sleep_enable_timer_wakeup(timer * 1000000ULL);
  esp_deep_sleep_start();
}
