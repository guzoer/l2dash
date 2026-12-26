#pragma once
// Logika kalkulator (gaya kalkulator saku: dihitung berurutan). Tanpa Arduino agar bisa dites.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Calc {
  char entry[24] = "0";   // angka yang tampil
  double acc = 0;         // hasil sementara
  char op = 0;            // operator tertunda: + - * /
  bool fresh = true;      // digit berikutnya memulai angka baru
  bool error = false;

  void clear() { *this = Calc(); }

  void show(double v) {
    if (!isfinite(v) || fabs(v) >= 1e10) { error = true; strcpy(entry, "Error"); return; }
    if (fabs(v) < 1e-9) v = 0;
    snprintf(entry, sizeof entry, "%.10g", v);
    // notasi pangkat hanya muncul untuk angka sangat kecil
    if (strchr(entry, 'e')) snprintf(entry, sizeof entry, "%.9f", v);
  }

  void apply() {
    double b = atof(entry), r = b;
    if (op == '+') r = acc + b;
    else if (op == '-') r = acc - b;
    else if (op == '*') r = acc * b;
    else if (op == '/') r = b == 0 ? INFINITY : acc / b;
    // buang sisa pembulatan biner, mis. 0.1 + 0.2 - 0.3 = 0
    if ((op == '+' || op == '-') && fabs(r) < 1e-12 * (fabs(acc) + fabs(b))) r = 0;
    acc = r;
    show(r);
  }

  // k: '0'..'9' '.' '+' '-' '*' '/' '=' '%' 'C' 'D' (hapus) 'N' (ganti tanda)
  void key(char k) {
    if (k == 'C') { clear(); return; }
    if (error) return;
    size_t n = strlen(entry);
    if ((k >= '0' && k <= '9') || k == '.') {
      if (fresh) { strcpy(entry, "0"); n = 1; fresh = false; }
      if (k == '.') { if (!strchr(entry, '.')) strcat(entry, "."); return; }
      size_t digits = 0;
      for (char *p = entry; *p; p++) digits += *p >= '0' && *p <= '9';
      if (!strcmp(entry, "0")) entry[0] = k;
      else if (!strcmp(entry, "-0")) entry[1] = k;
      else if (digits < 10) { entry[n] = k; entry[n + 1] = 0; }
    } else if (k == 'D') {
      if (fresh) return;
      if (n > 1) entry[n - 1] = 0; else strcpy(entry, "0");
      if (!strcmp(entry, "-")) strcpy(entry, "0");
    } else if (k == 'N') {
      if (op && fresh) { strcpy(entry, "-0"); fresh = false; }
      else if (entry[0] == '-') memmove(entry, entry + 1, n);
      else if (strcmp(entry, "0") && n + 1 < sizeof entry) { memmove(entry + 1, entry, n + 1); entry[0] = '-'; }
    } else if (k == '%') {
      // setelah + atau - persen dihitung dari angka pertama: 200 + 10% = 220
      double v = atof(entry) / 100;
      if (op == '+' || op == '-') v *= acc;
      show(v);
      fresh = false;
    } else if (k == '=') {
      if (op) apply();
      op = 0; fresh = true;
    } else if (strchr("+-*/", k)) {
      if (op && !fresh) apply();
      else if (!op) acc = atof(entry);
      op = k; fresh = true;
    }
  }
};
