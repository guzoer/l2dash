#pragma once
// Nama daerah terdekat dari koordinat GPS (tanpa internet)
#include <math.h>
#include "cities.h"

// Indeks kota/kabupaten dengan titik pusat terdekat; -1 bila semuanya lebih jauh dari 100 km
static inline int nearestCity(float lat, float lon) {
  const int n = sizeof CITIES / sizeof CITIES[0];
  float k = cosf(lat * 0.0174533f), best = 0.9f * 0.9f;   // 0,9 derajat ~ 100 km
  int idx = -1;
  for (int i = 0; i < n; i++) {
    float dy = CITIES[i].lat - lat, dx = (CITIES[i].lon - lon) * k, d = dx * dx + dy * dy;
    if (d < best) { best = d; idx = i; }
  }
  return idx;
}
