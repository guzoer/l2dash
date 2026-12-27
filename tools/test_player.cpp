// g++ -O2 -std=gnu++17 tools/test_player.cpp -o /tmp/test_player && /tmp/test_player file.mp3...
#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include "../src/mp3info.h"
int main(int argc, char **argv) {
  for (int a = 1; a < argc; a++) {
    FILE *f = fopen(argv[a], "rb"); if (!f) return 1;
    fseek(f, 0, SEEK_END); uint32_t size = ftell(f); rewind(f);
    uint8_t h[10], buf[2048]; Mp3Info m;
    uint32_t at = fread(h, 1, 10, f) == 10 ? id3Size(h) : 0;
    fseek(f, at, SEEK_SET); int n = fread(buf, 1, sizeof buf, f); fclose(f);
    bool ok = mp3Parse(buf, n, at, size, m);
    printf("%s: ok=%d %dk %dHz %s vbr=%d %ds start=%u\n", argv[a], ok, m.kbps, m.hz, m.stereo ? "stereo" : "mono", m.vbr, m.sec, m.dataStart);
  }
  for (int hz : {150, 1000, 6000}) {
    int16_t p[SPEC_N]; uint8_t o[SPEC_BARS];
    for (int i = 0; i < SPEC_N; i++) p[i] = 16000 * sin(2 * 3.14159265 * hz * i / 44100);
    spectrum(p, 44100, o, 94);
    int best = 0; for (int i = 1; i < SPEC_BARS; i++) if (o[i] > o[best]) best = i;
    printf("%d Hz -> batang %d (tinggi %d)\n", hz, best, o[best]);
  }
}
