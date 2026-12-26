#pragma once
// VERSI UJI deep sleep: tahan USER/BOOT 2 detik untuk tidur, tekan untuk bangun.
// Mengukur selisih jam internal terhadap jam internet (NTP) dan pemakaian baterai.
// Azan TIDAK berbunyi selama deep sleep.
#include "hw.h"
#include <Preferences.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include <driver/rtc_io.h>
#include <sys/time.h>

struct SleepRec {
  uint32_t secs;          // lama tidur
  float err;              // detik; positif = jam internal terlambat
  int8_t batt0, batt1;    // persen baterai sebelum dan sesudah
  uint8_t measured;
};
#define SLEEP_LOG 4
static SleepRec sleepLog[SLEEP_LOG];   // [0] = terbaru

RTC_DATA_ATTR static int64_t rtcSleepAt;   // detik UTC saat mulai tidur
RTC_DATA_ATTR static int8_t rtcBatt;

static bool fromSleep = false;
static int64_t wakeClockUs, wakeTimerUs;   // jam internal dan timer saat bangun

static int64_t clockUs() { timeval tv; gettimeofday(&tv, nullptr); return tv.tv_sec * 1000000LL + tv.tv_usec; }
static int battNow() { float v = batteryVolt(); return v > 2.5f ? batteryPercent(v) : -1; }

// Dipanggil paling awal di setup(), sebelum jam disinkronkan
static void sleepBoot() {
  fromSleep = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0;
  wakeClockUs = clockUs(); wakeTimerUs = esp_timer_get_time();
  if (fromSleep) rtc_gpio_deinit(GPIO_NUM_0);
}

static void sleepLoadLog(Preferences &p) {
  if (p.getBytesLength("slog") == sizeof(sleepLog)) p.getBytes("slog", sleepLog, sizeof(sleepLog));
}

// Catatan baru dibuat segera saat bangun; selisih diisi belakangan
static void sleepAddRecord(Preferences &p) {
  memmove(sleepLog + 1, sleepLog, sizeof(SleepRec) * (SLEEP_LOG - 1));
  int64_t s = wakeClockUs / 1000000 - rtcSleepAt;
  sleepLog[0] = {(uint32_t)(s > 0 ? s : 0), 0, rtcBatt, (int8_t)battNow(), 0};
  p.putBytes("slog", sleepLog, sizeof(sleepLog));
}

// trueUs = waktu dari NTP, atTimerUs = nilai esp_timer saat waktu itu diterima
static void sleepMeasured(Preferences &p, int64_t trueUs, int64_t atTimerUs) {
  if (!fromSleep || sleepLog[0].measured) return;
  sleepLog[0].err = (trueUs - (wakeClockUs + (atTimerUs - wakeTimerUs))) / 1e6f;
  sleepLog[0].measured = 1;
  p.putBytes("slog", sleepLog, sizeof(sleepLog));
}

// Semua penyimpanan dan audio harus sudah ditutup sebelum memanggil ini
static void sleepNow() {
  while (!digitalRead(0)) delay(20);   // tunggu tombol dilepas, kalau tidak langsung bangun lagi
  delay(100);
  rtcSleepAt = clockUs() / 1000000;
  rtcBatt = battNow();
  i2cReg(0x2C, 0x00, 0x00);                  // matikan pengendali lampu latar
  exOutput(EX_TP_INT, 0);
  i2cReg16(0x5D, 0x8040, 0x05);              // panel sentuh tidur
  exWrite(EX_PA, 0); exWrite(EX_LED, 0); exWrite(EX_GROVE, 0);
  exWrite(EX_GNSS_PWR, 0); exWrite(EX_SD_PWR, 0); exWrite(EX_LCD_PWR, 0);
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);   // pull-up GPIO0 tetap aktif
  rtc_gpio_pullup_en(GPIO_NUM_0); rtc_gpio_pulldown_dis(GPIO_NUM_0);
  esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);
  esp_deep_sleep_start();
}
