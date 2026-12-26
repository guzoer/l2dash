#pragma once
#include <math.h>
// Urutan: Imsak, Subuh, Terbit, Dzuhur, Ashar, Maghrib, Isya (menit sejak 00:00 lokal)
enum { IMSAK, SUBUH, TERBIT, DZUHUR, ASHAR, MAGHRIB, ISYA, NPRAY };

inline double pRad(double d){ return d * M_PI / 180.0; }
inline double pDeg(double r){ return r * 180.0 / M_PI; }

inline void sunPos(double jd, double &decl, double &eqt) {
  double D = jd - 2451545.0;
  double g = pRad(fmod(357.529 + 0.98560028 * D, 360.0));
  double q = fmod(280.459 + 0.98564736 * D, 360.0);
  double L = pRad(fmod(q + 1.915 * sin(g) + 0.020 * sin(2 * g), 360.0));
  double e = pRad(23.439 - 0.00000036 * D);
  double ra = pDeg(atan2(cos(e) * sin(L), cos(L))) / 15.0;
  decl = asin(sin(e) * sin(L));
  eqt = q / 15.0 - fmod(ra + 24.0, 24.0);
  if (eqt > 12) eqt -= 24;
  if (eqt < -12) eqt += 24;
}

inline double julian(int y, int m, int d) {
  if (m <= 2) { y--; m += 12; }
  int a = y / 100;
  return floor(365.25 * (y + 4716)) + floor(30.6001 * (m + 1)) + d + 2 - a + a / 4 - 1524.5;
}

// Kriteria Kemenag: Subuh -20 (bisa diubah), Isya -18, Ashar bayangan 1x, ihtiyat 2 menit
inline void prayerTimes(int y, int mo, int d, double lat, double lon, int tz, double fajrAng, int out[NPRAY]) {
  double base = julian(y, mo, d) - lon / 360.0;
  auto noonAt = [&](double h) { double dc, eq; sunPos(base + h / 24, dc, eq); return 12 - eq + tz - lon / 15.0; };
  auto atAlt = [&](double alt, double guess, int dir) {   // alt dalam derajat
    double t = guess;
    for (int i = 0; i < 3; i++) {
      double dc, eq; sunPos(base + (t - tz + lon / 15.0) / 24, dc, eq);
      double c = (sin(pRad(alt)) - sin(dc) * sin(pRad(lat))) / (cos(dc) * cos(pRad(lat)));
      if (c > 1) c = 1; if (c < -1) c = -1;
      t = 12 - eq + tz - lon / 15.0 + dir * pDeg(acos(c)) / 15.0;
    }
    return t;
  };
  double dc, eq; sunPos(base + 15.0 / 24, dc, eq);
  double asrAlt = pDeg(atan(1.0 / (1.0 + tan(fabs(pRad(lat) - dc)))));
  auto up = [](double h) { return (int)ceil(h * 60 - 0.01) + 2; };
  out[SUBUH]   = up(atAlt(-fajrAng, 5, -1));
  out[IMSAK]   = out[SUBUH] - 10;
  out[TERBIT]  = (int)floor(atAlt(-1.0, 6, -1) * 60) - 2;
  out[DZUHUR]  = up(noonAt(12)) + 1;  // ihtiyat Dzuhur 3 menit
  out[ASHAR]   = up(atAlt(asrAlt, 15, 1));
  out[MAGHRIB] = up(atAlt(-1.0, 18, 1));
  out[ISYA]    = up(atAlt(-18, 19, 1));
}
