#pragma once
// Pemutar MP3 dari folder /music
#include "audio.h"
#include "player_ui.h"
#include <Preferences.h>
#include <algorithm>
#include <vector>

// Meneruskan sampel ke I2S sambil menyimpan salinan untuk spektrum
class TapOutput : public AudioOutput {
 public:
  int16_t ring[SPEC_N] = {0};
  int pos = 0, rate = 44100;
  uint32_t count = 0;
  bool SetRate(int hz) override { rate = hz; return out->SetRate(hz); }
  bool SetBitsPerSample(int b) override { return out->SetBitsPerSample(b); }
  bool SetChannels(int c) override { return out->SetChannels(c); }
  bool begin() override { out->SetRate(rate); return out->begin(); }
  bool stop() override { return out->stop(); }
  bool ConsumeSample(int16_t s[2]) override {
    if (!out->ConsumeSample(s)) return false;
    ring[pos] = (s[0] + s[1]) / 2; pos = (pos + 1) % SPEC_N; count++;
    return true;
  }
};

struct Player {
  std::vector<String> files;   // nama file di /music
  int cur = 0, sleepMin = 0;
  bool playing = false;
  Mp3Info info;
  uint8_t bars[SPEC_BARS] = {0}, peaks[SPEC_BARS] = {0};
  TapOutput tap;
  AudioGeneratorMP3 *gen = nullptr;
  AudioFileSourceFS *file = nullptr;
  int baseSec = 0;             // posisi saat decoder dibuka
  uint32_t sleepAt = 0;
  Preferences *prefs = nullptr;

  String title(int i) const {
    if (i < 0 || i >= (int)files.size()) return "";
    return files[i].substring(0, files[i].length() - 4);
  }
  int seconds() const {
    int s = baseSec + (gen ? tap.count / tap.rate : 0);
    return info.sec && s > info.sec ? info.sec : s;
  }

  // Baca ulang daftar lagu; lagu yang sedang dipilih dipertahankan
  void scan(Preferences &p) {
    prefs = &p;
    String keep = cur < (int)files.size() ? files[cur] : p.getString("mtrack", "");
    files.clear();
    File dir = SD_MMC.open("/music");
    if (dir && dir.isDirectory())
      for (File f = dir.openNextFile(); f && files.size() < 200; f = dir.openNextFile()) {
        String n = f.name(), low = n; low.toLowerCase();
        if (!f.isDirectory() && low.endsWith(".mp3") && !n.startsWith(".")) files.push_back(n);
      }
    std::sort(files.begin(), files.end());
    cur = 0;
    for (int i = 0; i < (int)files.size(); i++) if (files[i] == keep) cur = i;
    if (!gen) readInfo();
  }

  void readInfo() {
    info = Mp3Info(); baseSec = 0;
    if (files.empty()) return;
    File f = SD_MMC.open("/music/" + files[cur]);
    if (!f) return;
    static uint8_t buf[2048];
    uint32_t at = f.read(buf, 10) == 10 ? id3Size(buf) : 0;
    f.seek(at);
    int n = f.read(buf, sizeof buf);
    if (n > 0) mp3Parse(buf, n, at, f.size(), info);
    f.close();
  }

  void close() {
    if (gen) { if (gen->isRunning()) gen->stop(); delete gen; gen = nullptr; }
    if (file) { file->close(); delete file; file = nullptr; }
    if (playing) exWrite(EX_PA, 0);
    playing = false;
    memset(bars, 0, sizeof bars); memset(peaks, 0, sizeof peaks);
  }

  // Buka lagu `cur` mulai dari detik ke-sec
  bool open(int sec) {
    audioStop();
    close();
    if (files.empty()) return false;
    file = new AudioFileSourceFS(SD_MMC, ("/music/" + files[cur]).c_str());
    uint32_t size = file->getSize(), off = info.dataStart;
    if (info.sec > 0 && sec > 0 && size > off) off += (uint64_t)(size - off) * sec / info.sec;
    if (!file->isOpen() || !file->seek(off, SEEK_SET)) { close(); return false; }
    baseSec = sec; tap.count = 0; if (info.hz) tap.rate = info.hz;
    gen = new AudioGeneratorMP3();
    ampOn(); playing = true;
    if (!gen->begin(file, &tap)) { close(); return false; }
    if (prefs) prefs->putString("mtrack", files[cur]);
    return true;
  }

  void pause() {
    if (!playing) return;
    out->stop(); exWrite(EX_PA, 0); playing = false;
    memset(bars, 0, sizeof bars); memset(peaks, 0, sizeof peaks);
  }
  void toggle() {
    if (playing) { pause(); return; }
    audioStop();
    if (!gen) { open(baseSec); return; }
    tap.begin(); ampOn(); playing = true;
  }
  void stop() { close(); baseSec = 0; }
  void select(int i, bool play) {
    if (files.empty()) return;
    close();
    cur = (i + files.size()) % files.size();
    readInfo();
    if (play) open(0);
  }
  void seek(int sec) {
    if (!info.sec) return;
    sec = sec < 0 ? 0 : sec >= info.sec ? info.sec - 1 : sec;
    bool was = playing;
    close();
    if (was) open(sec); else baseSec = sec;
  }
  void nextSleep() {
    sleepMin = sleepMin == 0 ? 15 : sleepMin == 15 ? 30 : sleepMin == 30 ? 60 : 0;
    sleepAt = millis() + sleepMin * 60000UL;
  }

  // Mengembalikan true bila tampilan perlu digambar ulang penuh
  bool loop() {
    if (sleepMin && (int32_t)(millis() - sleepAt) >= 0) { sleepMin = 0; pause(); return true; }
    if (!playing || !gen) return false;
    if (gen->isRunning() && gen->loop()) return false;
    // lagu selesai: lanjut ke berikutnya, berhenti setelah lagu terakhir
    bool more = cur + 1 < (int)files.size();
    select(more ? cur + 1 : 0, more);
    return true;
  }

  void updateBars() {
    static int16_t pcm[SPEC_N];
    static uint8_t h[SPEC_BARS];
    for (int i = 0; i < SPEC_N; i++) pcm[i] = tap.ring[(tap.pos + i) % SPEC_N];
    spectrum(pcm, tap.rate, h, SPEC_H);
    for (int i = 0; i < SPEC_BARS; i++) {
      bars[i] = h[i] > bars[i] ? h[i] : bars[i] > 8 ? bars[i] - 8 : 0;   // turun perlahan
      peaks[i] = bars[i] >= peaks[i] ? bars[i] : peaks[i] - 2;
    }
  }
};
static Player player;
static void playerPauseForAlarm() { player.pause(); }
