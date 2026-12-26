// Render layar utama ke file PPM di komputer (butuh SDL2 dan LovyanGFX)
#include <LovyanGFX.hpp>
#include <stdio.h>
#include "../src/home.h"
int main() {
  static LGFX_Sprite g; g.setColorDepth(16); g.createSprite(320, 240);
  HomeData d = {"Sabtu, 26 Des 2026", "15:20", "76%", "Jakarta", 76, true, false, true, 28, 95, 91, "",
                {"04:16", "11:57", "15:23", "18:11", "19:26"}, 2};
  renderHome(g, d);
  FILE *f = fopen("/tmp/home.ppm", "wb"); fprintf(f, "P6 320 240 255\n");
  for (int y = 0; y < 240; y++) for (int x = 0; x < 320; x++) {
    auto c = g.readPixelRGB(x, y); unsigned char p[3] = {c.r, c.g, c.b}; fwrite(p, 1, 3, f); }
  fclose(f);
}
