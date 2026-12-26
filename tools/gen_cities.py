# Membuat src/cities.h dari regencies.json dan provinces.json
# (https://github.com/yusufsyaifudin/wilayah-indonesia, data ODbL)
import json, sys
d = sys.argv[1]
prov = json.load(open(d + "/provinces.json"))
reg = json.load(open(d + "/regencies.json"))
WITA = {"51","52","53","63","64","65","71","72","73","74","75","76"}
WIT = {"81","82","91","92","93","94","95","96"}
def tz(p): return 9 if p in WIT else 8 if p in WITA else 7
def nice(n):
    n = n.strip().title().replace("Dki ", "DKI ").replace("Di Yogyakarta", "DI Yogyakarta")
    return n.replace("Kabupaten ", "Kab. ")
out = ["// Dibuat otomatis oleh tools/gen_cities.py", "#pragma once",
       "struct City { const char* name; float lat, lon; signed char tz; };",
       "struct Province { const char* name; unsigned short first, count; };"]
# Koreksi koordinat yang jelas salah di data sumber
FIX = {"KOTA BINJAI": (3.60, 98.49), "KABUPATEN KEPULAUAN MENTAWAI": (-2.10, 99.70),
       "KABUPATEN BENGKULU TENGAH": (-3.72, 102.40), "KABUPATEN LUWU": (-3.30, 120.25),
       "KABUPATEN TOLIKARA": (-3.48, 138.48)}
for r in reg:
    if r["name"] in FIX: r["latitude"], r["longitude"] = FIX[r["name"]]
cities, provs = [], []
for p in sorted(prov, key=lambda x: x["name"]):
    rs = [r for r in reg if r["province_id"] == p["id"]]
    rs.sort(key=lambda r: (not r["name"].startswith("KOTA"), r["name"]))
    if not rs: continue
    provs.append('  {"%s",%d,%d},' % (nice(p["name"]), len(cities), len(rs)))
    for r in rs:
        cities.append('  {"%s",%.4ff,%.4ff,%d},' % (nice(r["name"]), r["latitude"], r["longitude"], tz(p["id"])))
out += ["static const City CITIES[] = {"] + cities + ["};", "static const Province PROVINCES[] = {"] + provs + ["};",
        "static const int NPROV = sizeof(PROVINCES)/sizeof(PROVINCES[0]);"]
open("src/cities.h", "w").write("\n".join(out) + "\n")
print(len(cities), "kota/kabupaten,", len(provs), "provinsi")
