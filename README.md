# L2 Dash v0.1 (Wio Tracker L2 Pro)

Isi: jam, jadwal sholat, pilih kota, mute. Belum diuji di perangkat asli.

Pasang: salin l2dash-v0.1.factory.bin ke SD card, lalu install dari Launcher.

File opsional di akar SD card:
- wifi.txt         baris 1 SSID, baris 2 sandi (jam otomatis, hanya 2,4 GHz)
- azan.mp3         suara azan
- azan_subuh.mp3   azan khusus Subuh

Jam bisa juga dari GPS atau disetel manual di menu Pengaturan.

Build: pio run
Koordinat kota: github.com/yusufsyaifudin/wilayah-indonesia (ODbL).

v0.2: layar utama baru. Ketuk jam untuk Menu, ketuk strip sholat untuk jadwal lengkap,
ketuk cuaca untuk memperbarui. Cuaca butuh wifi.txt.
Cuaca: Open-Meteo (open-meteo.com).

v0.3: tampilan bahasa Inggris, perbaikan layar tidak menyala lagi, pilihan "Screen off".

v0.4: tombol wake juga mematikan layar.
v0.5: layar mati hanya bisa dinyalakan lewat tombol wake atau boot.
v0.6: tambah Calculator, Pomodoro (15/25 menit atau custom 1-90 lewat slider, istirahat 5 menit), dan Sudoku
(Easy/Medium/Hard menurut jumlah angka awal; permainan tersimpan).
v0.7: angka hasil Calculator lebih besar.
v0.8-test: uji deep sleep. Tahan USER/BOOT 2 detik untuk tidur, tekan untuk bangun.
Tidur lagi otomatis 10 detik bila tidak disentuh. Azan TIDAK berbunyi selama tidur. Jam dari internet yang terlambat kini tetap dipakai.
v0.8-test3: hemat daya saat tidur (LoRa tidur, semua keluaran expander dan jalur GPS dimatikan),
layar uji menampilkan tegangan baterai.

Contoh wifi.txt (dua baris, tanpa tanda kutip):

    NamaWiFiRumah
    sandiwifi123
