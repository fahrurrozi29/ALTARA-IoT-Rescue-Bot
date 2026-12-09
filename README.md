# ALTARA IoT Rescue Bot

**ALTARA IoT Rescue Bot** adalah robot bergerak pencarian dan penyelamatan berbasis ESP32 yang dikembangkan oleh **Tim ALTARA** untuk **GARUDA Operation Challenge** (Mata Kuliah Internet of Things `EEL11139`, Universitas Maritim Raja Ali Haji). Sistem ini mengintegrasikan navigasi nirkabel 4WD, video streaming langsung ESP32-CAM, deteksi titik panas (hotspot) termal non-kontak (MLX90614), evakuasi korban menggunakan dua servo (MG995), pencatatan data luring (offline) berpenanda waktu (DS3231 RTC & MicroSD), serta peringatan checkpoint real-time ke Firebase Realtime Database.

- **Video Demo:** [Tonton di YouTube](https://youtu.be/AE3K7eFd-5g?si=qNGfqNodutifkOYE)

---

## Anggota Tim
- **Muhammad Fahrur Rozi** (`2401010073`) — Ketua Proyek, Firmware & Integrasi IoT
- **Said Rinaldi Putra Sarlin** (`2401010065`) — Perakitan Perangkat Keras, Pengkabelan Daya & Pengujian Lapangan
- **Pirton Gading** (`2401010085`) — Dashboard IoT, Pencatatan Data & Dokumentasi

---

## Struktur Repositori
- `firmware/esp32_main_controller/` — Kode Arduino utama ESP32 DevKit (motor, servo, sensor, kartu SD, Firebase)
- `firmware/esp32_cam_stream/` — Kode video streaming langsung ESP32-CAM

---

## Komponen Perangkat Keras
- **Pengendali:** ESP32 DevKit & ESP32-CAM
- **Aktuator:** 4x Motor DC + Motor Driver (4WD), 2x Servo MG995 (Lengan & Capit)
- **Sensor & Penyimpanan:** Sensor Suhu Inframerah MLX90614, RTC DS3231, Modul MicroSD
- **Daya:** Battery Pack, 2x Konverter Step-Down DC-DC, 2x Saklar ON/OFF Terpisah

---

## Cara Menjalankan Sistem
1. **Instal Library:** Buka Arduino IDE yang sudah mendukung board ESP32, lalu instal `Adafruit MLX90614`, `RTClib`, `ESP32Servo`, dan `Firebase ESP Client`.
2. **Konfigurasi & Unggah:** Buka kedua file `.ino` di dalam folder `firmware/`, masukkan kredensial Wi-Fi (`SSID` & `Password`) serta Firebase milik Anda, lalu unggah ke **DOIT ESP32 DEVKIT V1** dan **AI Thinker ESP32-CAM**.
3. **Nyalakan Daya:** Masukkan kartu MicroSD berformat FAT32, nyalakan **Saklar 1** (jalur pengendali & penggerak) untuk terhubung ke Wi-Fi, kemudian nyalakan **Saklar 2** (jalur servo).
4. **Operasikan:** Buka **tampilan IP ESP32-CAM** dan **Dashboard IoT** untuk mengendalikan pergerakan, mengoperasikan capit, memantau suhu secara langsung, dan memverifikasi checkpoint hotspot di **Firebase Realtime Database**.
5.
