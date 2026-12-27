#pragma once
// ES8311 + speaker: bip atau file MP3 azan dari SD card
#include "hw.h"
#include <SD_MMC.h>
#include <AudioBoard.h>
#include <AudioFileSourceFS.h>
#include <AudioGeneratorMP3.h>
#include <AudioOutputI2S.h>

static DriverPins audioPins;
static AudioBoard codec(AudioDriverES8311, audioPins);
static AudioOutputI2S *out = nullptr;
static AudioGeneratorMP3 *mp3 = nullptr;
static AudioFileSourceFS *src = nullptr;
static int beepLeft = 0, beepSample = 0;
static bool playing = false;
static void (*audioHook)() = nullptr;   // menjeda musik sebelum alarm/azan

inline void audioBegin(int volume) {
  audioPins.addI2C(PinFunction::CODEC, Wire);
  audioPins.addI2S(PinFunction::CODEC, 10, 11, 12, 16, -1);  // mclk, bck, ws, dout, din
  CodecConfig cfg;
  cfg.input_device = ADC_INPUT_LINE1;
  cfg.output_device = DAC_OUTPUT_ALL;
  cfg.i2s.bits = BIT_LENGTH_16BITS;
  cfg.i2s.rate = RATE_44K;
  codec.begin(cfg);
  codec.setVolume(volume);
  out = new AudioOutputI2S(0, AudioOutputI2S::EXTERNAL_I2S, 32);   // buffer besar agar musik tidak putus
  out->SetPinout(11, 12, 16, 10);
}

inline void audioStop() {
  if (!playing) return;
  if (mp3) { mp3->stop(); delete mp3; mp3 = nullptr; }
  if (src) { src->close(); delete src; src = nullptr; }
  out->stop();
  exWrite(EX_PA, 0);
  beepLeft = 0; playing = false;
}

inline void ampOn() { exWrite(EX_PA, 1); delay(250); }

inline void startBeep() {
  if (audioHook) audioHook();
  audioStop(); ampOn();
  out->SetRate(44100); out->SetChannels(2); out->SetBitsPerSample(16); out->begin();
  beepSample = 0; beepLeft = 44100 * 3; playing = true;
}

inline bool startMp3(const char *path) {
  audioStop();
  if (!SD_MMC.exists(path)) return false;
  if (audioHook) audioHook();
  src = new AudioFileSourceFS(SD_MMC, path);
  mp3 = new AudioGeneratorMP3();
  ampOn(); playing = true;
  if (!mp3->begin(src, out)) { audioStop(); return false; }
  return true;
}

inline void audioLoop() {
  if (!playing) return;
  if (mp3) { if (!mp3->isRunning() || !mp3->loop()) audioStop(); return; }
  for (int i = 0; i < 512 && beepLeft > 0; i++) {
    // pola: 3 bip pendek per detik
    int ms = (beepSample % 44100) / 44;
    bool on = ms < 600 && (ms % 200) < 120;
    int16_t v = on ? ((beepSample / 22) % 2 ? 7000 : -7000) : 0;
    int16_t s[2] = {v, v};
    if (!out->ConsumeSample(s)) return;
    beepSample++; beepLeft--;
  }
  if (beepLeft <= 0) audioStop();
}
