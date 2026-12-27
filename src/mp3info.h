#pragma once
// Info MP3 (bitrate, durasi) dan FFT untuk spektrum. Tanpa Arduino agar bisa dites.
#include <math.h>
#include <stdint.h>
#include <string.h>

struct Mp3Info {
  uint32_t dataStart = 0;   // awal frame pertama (setelah tag ID3)
  int kbps = 0, hz = 0, sec = 0;
  bool stereo = false, vbr = false;
};

// Ukuran tag ID3v2 di awal file (0 bila tidak ada). h = 10 byte pertama
static inline uint32_t id3Size(const uint8_t *h) {
  if (memcmp(h, "ID3", 3)) return 0;
  uint32_t n = (h[6] & 0x7F) << 21 | (h[7] & 0x7F) << 14 | (h[8] & 0x7F) << 7 | (h[9] & 0x7F);
  return n + 10 + ((h[5] & 0x10) ? 10 : 0);
}

// b = potongan file mulai dari offset `at`; size = ukuran file
static inline bool mp3Parse(const uint8_t *b, int n, uint32_t at, uint32_t size, Mp3Info &m) {
  static const int BR1[15] = {0,32,40,48,56,64,80,96,112,128,160,192,224,256,320};
  static const int BR2[15] = {0,8,16,24,32,40,48,56,64,80,96,112,128,144,160};
  static const int HZ[3] = {44100,48000,32000};
  for (int i = 0; i + 4 <= n; i++) {
    if (b[i] != 0xFF || (b[i + 1] & 0xE0) != 0xE0) continue;
    int ver = (b[i + 1] >> 3) & 3, layer = (b[i + 1] >> 1) & 3;
    int bi = b[i + 2] >> 4, si = (b[i + 2] >> 2) & 3;
    if (ver == 1 || layer != 1 || bi == 0 || bi == 15 || si == 3) continue;
    bool v1 = ver == 3, mono = (b[i + 3] >> 6) == 3;
    m.kbps = v1 ? BR1[bi] : BR2[bi];
    m.hz = HZ[si] >> (v1 ? 0 : ver == 2 ? 1 : 2);
    m.stereo = !mono;
    m.dataStart = at + i;
    m.sec = size > m.dataStart ? (size - m.dataStart) / (m.kbps * 125) : 0;
    int x = i + 4 + (v1 ? (mono ? 17 : 32) : (mono ? 9 : 17));   // header Xing/Info
    if (x + 12 <= n && (!memcmp(b + x, "Xing", 4) || !memcmp(b + x, "Info", 4)) && (b[x + 7] & 1)) {
      uint32_t frames = (uint32_t)b[x + 8] << 24 | b[x + 9] << 16 | b[x + 10] << 8 | b[x + 11];
      m.sec = (uint64_t)frames * (v1 ? 1152 : 576) / m.hz;
      m.vbr = b[x] == 'X';
    }
    return true;
  }
  return false;
}

#define SPEC_N 1024
#define SPEC_BARS 24
// pcm = SPEC_N sampel mono; out = tinggi batang 0..maxH
static inline void spectrum(const int16_t *pcm, int hz, uint8_t *out, int maxH) {
  static float re[SPEC_N], im[SPEC_N];
  const float PI_F = 3.14159265f;
  for (int i = 0, j = 0; i < SPEC_N; i++) {
    float w = 0.5f - 0.5f * cosf(2 * PI_F * i / (SPEC_N - 1));
    re[j] = pcm[i] * w / 32768.0f; im[j] = 0;
    int bit = SPEC_N >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j |= bit;
  }
  for (int len = 2; len <= SPEC_N; len <<= 1) {
    float a = -2 * PI_F / len, wr = cosf(a), wi = sinf(a);
    for (int i = 0; i < SPEC_N; i += len) {
      float cr = 1, ci = 0;
      for (int k = 0; k < len / 2; k++) {
        int p = i + k, q = p + len / 2;
        float tr = re[q] * cr - im[q] * ci, ti = re[q] * ci + im[q] * cr;
        re[q] = re[p] - tr; im[q] = im[p] - ti; re[p] += tr; im[p] += ti;
        float t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
      }
    }
  }
  float binHz = (float)hz / SPEC_N;
  for (int b = 0; b < SPEC_BARS; b++) {
    float f = 110.0f * powf(1.21f, b);   // skala logaritmik ~110 Hz .. 9 kHz
    int lo = (int)(f / 1.1f / binHz), hi = (int)(f * 1.1f / binHz);
    float peak = 0;
    for (int k = lo; k <= hi && k < SPEC_N / 2; k++) peak = fmaxf(peak, re[k] * re[k] + im[k] * im[k]);
    float db = 10 * log10f(peak / (SPEC_N / 4.0f * SPEC_N / 4.0f) + 1e-9f);   // 0 dB = sinus penuh
    int h = (int)((db + 60) * maxH / 54);
    out[b] = h < 0 ? 0 : h > maxH ? maxH : h;
  }
}
