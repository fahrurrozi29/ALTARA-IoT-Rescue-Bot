#include <Arduino.h>
#if defined(__has_include)
  #if __has_include(<Network.h>)
    #include <Network.h>
  #endif
#endif
#include <WiFi.h>
#include <esp_wifi.h>
#include <WiFiManager.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <Adafruit_MLX90614.h>
#include <RTClib.h>
#include <ESP32Servo.h>
#include <SPI.h>
#include <SD.h>
#include <time.h>

// ================= KONFIGURASI MQTT & FIREBASE (TEAM 17 - ALTARA v11) =================
const char* mqtt_server = "broker.hivemq.com";
String namaMobil = "altara_team17";

// URL Firebase Realtime Database Team 17 (sesuai format server dosen)
const char* firebaseUrl = "https://garudaoperationiot-default-rtdb.asia-southeast1.firebasedatabase.app/missions/team17.json";
const float SUHU_HOTSPOT        = 45.0;  // Kirim {"hotspot":true} ketika suhu objek >= 45 C
const float SUHU_RESET_HOTSPOT  = 40.0;  // Reset status siap kirim ulang jika suhu turun < 40 C
const unsigned long FB_RETRY_MS = 500;   // Jeda coba ulang 500 ms sampai HTTP 200 OK

// Konfigurasi NTP Waktu Indonesia Barat (WIB = GMT+7)
const long GMT_OFFSET_SEC      = 7 * 3600;
const int  DAYLIGHT_OFFSET_SEC = 0;

WiFiClient espClient;            // Koneksi TCP khusus MQTT dashboard
WiFiClientSecure fbClient;       // Koneksi HTTPS global khusus Firebase dosen (hemat RAM)
PubSubClient client(espClient);
WiFiManager wm;

// ================= KONFIGURASI PIN ESP32 ALTARA =================
// Motor Kiri (L298N)
const int ENA = 32;
const int IN1 = 26;
const int IN2 = 27;

// Motor Kanan (L298N)
const int ENB = 33;
const int IN3 = 14;
const int IN4 = 25;

// Servo Capit & Lengan
const int PIN_SERVO_CAPIT  = 16;
const int PIN_SERVO_LENGAN = 17;

// Jalur I2C (Sensor Suhu IR MLX90614 GY-906 & RTC DS3231)
const int I2C_SDA = 21;
const int I2C_SCL = 22;

// MicroSD Card (SPI)
const int SD_CS   = 5;
const int SD_SCK  = 18;
const int SD_MISO = 19;
const int SD_MOSI = 23;

// LED Indikator Onboard & Tombol BOOT
const int LED_PIN  = 2;
const int PIN_BOOT = 0;

// ================= OBJEK SENSOR & AKTUATOR =================
Adafruit_MLX90614 mlx = Adafruit_MLX90614();
RTC_DS3231 rtc;
Servo servoLengan;
Servo servoCapit;

bool mlxTersedia        = false;
bool rtcTersedia        = false;
bool rtcSudahSinkronNTP = false;
bool sdTersedia         = false;
String namaFileLog      = "";

// Status pengiriman hotspot ke Firebase dosen
bool hotspotPending  = false;
bool hotspotTerkirim = false;

// Rentang maksimum 1 file log = 12 jam (43.200.000 ms), lalu otomatis buat file baru
const unsigned long DURASI_LOG_MS = 12UL * 60UL * 60UL * 1000UL;
unsigned long waktuMulaiLog       = 0;

unsigned long lastSensorBaca     = 0;
unsigned long lastSD             = 0;
unsigned long lastFirebase       = 0;
unsigned long lastRetryNTP       = 0;
unsigned long lastTimerTelemetri = 0;
unsigned long lastMotorCmd       = 0;
unsigned long tombolBootDitekan  = 0;
const unsigned long FAILSAFE_MS  = 1500;

// Variabel kecepatan, arah, & status aktif (Sudut awal khusus mekanik Altara)
int kecepatanMotor    = 200;
String arahSekarang   = "STOP";
bool ledAktif         = false;
int sudutLengan       = 155;
int sudutCapit        = 160;

float suhuObjekTerkini      = 0.0;
float suhuLingkunganTerkini = 0.0;
char tanggalTerkini[20]     = "----/--/--";
char jamTerkini[20]         = "--:--:--";
char statusSDTerkini[28]    = "Memeriksa...";
String statusFirebaseChip   = "STANDBY (<45C)";

// ================= PROTOTIPE FUNGSI C++ =================
void berhenti();
void maju();
void mundur();
void belokKiri();
void belokKanan();
void kirimLog(String pesan);
void sinkronRTCdenganNTP();
bool inisialisasiSD();
void buatFileLogBaru();
void catatLogSD();
bool kirimHotspotFirebase();
String ambilNamaWiFi();
void kirimInfoWiFi();
void kirimSemuaTelemetri();
void callback(char* topic, byte* payload, unsigned int length);
void reconnectMQTT();

// ================= FUNGSI KONTROL MOTOR L298N (WIRING ALTARA) =================
void berhenti() {
  arahSekarang = "STOP";
  digitalWrite(IN1, LOW); digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW); digitalWrite(IN4, LOW);
  analogWrite(ENA, 0);
  analogWrite(ENB, 0);
}

void maju() {
  arahSekarang = "MAJU";
  lastMotorCmd = millis();
  digitalWrite(IN1, HIGH); digitalWrite(IN2, LOW);
  digitalWrite(IN3, HIGH); digitalWrite(IN4, LOW);
  analogWrite(ENA, kecepatanMotor);
  analogWrite(ENB, kecepatanMotor);
}

void mundur() {
  arahSekarang = "MUNDUR";
  lastMotorCmd = millis();
  digitalWrite(IN1, LOW); digitalWrite(IN2, HIGH);
  digitalWrite(IN3, LOW); digitalWrite(IN4, HIGH);
  analogWrite(ENA, kecepatanMotor);
  analogWrite(ENB, kecepatanMotor);
}

void belokKiri() {
  arahSekarang = "KIRI";
  lastMotorCmd = millis();
  digitalWrite(IN1, LOW);  digitalWrite(IN2, HIGH);
  digitalWrite(IN3, HIGH); digitalWrite(IN4, LOW);
  analogWrite(ENA, kecepatanMotor);
  analogWrite(ENB, kecepatanMotor);
}

void belokKanan() {
  arahSekarang = "KANAN";
  lastMotorCmd = millis();
  digitalWrite(IN1, HIGH); digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);  digitalWrite(IN4, HIGH);
  analogWrite(ENA, kecepatanMotor);
  analogWrite(ENB, kecepatanMotor);
}

// ================= LOGIKA SERIAL & MQTT LOG =================
void kirimLog(String pesan) {
  Serial.println(pesan);
  if (client.connected()) {
    client.publish((namaMobil + "/serial").c_str(), pesan.c_str());
  }
}

// ================= FIREBASE DOSEN: KIRIM {"hotspot":true} SAAT SUHU >= 45 C =================
bool kirimHotspotFirebase() {
  if (WiFi.status() != WL_CONNECTED) return false;

  HTTPClient http;
  http.setTimeout(5000);
  if (!http.begin(fbClient, firebaseUrl)) {
    Serial.println("[Firebase] Gagal memulai koneksi HTTPS");
    return false;
  }

  http.addHeader("Content-Type", "application/json");
  int httpResponseCode = http.PATCH("{\"hotspot\":true}");
  http.end();

  Serial.printf("[Firebase] Suhu %.1f C -> HTTP Code: %d\n", suhuObjekTerkini, httpResponseCode);
  return (httpResponseCode >= 200 && httpResponseCode < 300);
}

// ================= KALIBRASI OTOMATIS RTC DS3231 VIA NTP WIB =================
void sinkronRTCdenganNTP() {
  if (!rtcTersedia || WiFi.status() != WL_CONNECTED) return;

  Serial.println("[INFO] Sinkronisasi RTC DS3231 dengan NTP WIB (GMT+7)...");
  configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, "pool.ntp.org", "time.google.com", "id.pool.ntp.org");

  struct tm timeinfo;
  if (getLocalTime(&timeinfo, 4000)) {
    rtc.adjust(DateTime(
      timeinfo.tm_year + 1900,
      timeinfo.tm_mon + 1,
      timeinfo.tm_mday,
      timeinfo.tm_hour,
      timeinfo.tm_min,
      timeinfo.tm_sec
    ));
    rtcSudahSinkronNTP = true;

    DateTime now = rtc.now();
    snprintf(tanggalTerkini, sizeof(tanggalTerkini), "%04d-%02d-%02d", now.year(), now.month(), now.day());
    snprintf(jamTerkini, sizeof(jamTerkini), "%02d:%02d:%02d", now.hour(), now.minute(), now.second());
    Serial.println("[OK] RTC DS3231 akurat WIB: " + String(tanggalTerkini) + " " + String(jamTerkini));
  } else {
    Serial.println("[PERINGATAN] NTP timeout, memakai waktu internal baterai RTC.");
  }
}

// ================= BACA SSID WIFI DARI DRIVER ESP-IDF =================
String ambilNamaWiFi() {
  String ssid = WiFi.SSID();
  if (ssid.length() > 0) return ssid;

  wifi_ap_record_t ap_info;
  if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
    char buf[33];
    memcpy(buf, ap_info.ssid, 32);
    buf[32] = '\0';
    ssid = String(buf);
    if (ssid.length() > 0) return ssid;
  }
  return "WiFi-Aktif";
}

// ================= KIRIM INFO WIFI & TELEMETRI KE DASHBOARD =================
void kirimInfoWiFi() {
  if (!client.connected()) return;
  if (WiFi.status() == WL_CONNECTED) {
    String ssidAktif = ambilNamaWiFi();
    String ipAktif   = WiFi.localIP().toString();
    String rssiAktif = String(WiFi.RSSI()) + " dBm";
    client.publish((namaMobil + "/wifi_ssid").c_str(), ssidAktif.c_str(), true);
    client.publish((namaMobil + "/ip").c_str(), ipAktif.c_str(), true);
    client.publish((namaMobil + "/rssi").c_str(), rssiAktif.c_str(), true);
  } else {
    client.publish((namaMobil + "/wifi_ssid").c_str(), "Terputus", true);
    client.publish((namaMobil + "/ip").c_str(), "--", true);
    client.publish((namaMobil + "/rssi").c_str(), "--", true);
  }
}

void kirimSemuaTelemetri() {
  if (!client.connected()) return;
  client.publish((namaMobil + "/suhu").c_str(), mlxTersedia ? String(suhuObjekTerkini, 1).c_str() : "--");
  client.publish((namaMobil + "/suhu_ruang").c_str(), mlxTersedia ? String(suhuLingkunganTerkini, 1).c_str() : "--");
  client.publish((namaMobil + "/waktu").c_str(), rtcTersedia ? jamTerkini : "--:--:--");
  client.publish((namaMobil + "/sd").c_str(), statusSDTerkini, true);
  client.publish((namaMobil + "/firebase").c_str(), statusFirebaseChip.c_str(), true);
  kirimInfoWiFi();
}

// ================= INISIALISASI & AUTO-RECOVERY MICROSD =================
bool inisialisasiSD() {
  SD.end();
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (SD.begin(SD_CS, SPI) && SD.cardType() != CARD_NONE) {
    sdTersedia = true;
    return true;
  }
  sdTersedia = false;
  return false;
}

void buatFileLogBaru() {
  if (!sdTersedia) return;
  for (int nomor = 1; nomor <= 999; nomor++) {
    char nama[24];
    snprintf(nama, sizeof(nama), "/LogAltara%03d.txt", nomor);
    if (!SD.exists(nama)) {
      File file = SD.open(nama, FILE_WRITE);
      if (file) {
        file.println("Tanggal,Waktu,Suhu_Objek_C,Suhu_Lingkungan_C");
        file.close();
        namaFileLog = String(nama);
        snprintf(statusSDTerkini, sizeof(statusSDTerkini), "%s", nama + 1);
        waktuMulaiLog = millis();
        Serial.println("[OK] File log aktif (rotasi 12 jam): " + namaFileLog);
        return;
      }
    }
  }
}

void catatLogSD() {
  if (!sdTersedia) {
    if (inisialisasiSD()) {
      if (namaFileLog.length() == 0) buatFileLogBaru();
      else snprintf(statusSDTerkini, sizeof(statusSDTerkini), "%s", namaFileLog.c_str() + 1);
    } else {
      snprintf(statusSDTerkini, sizeof(statusSDTerkini), "Tidak Ada");
      return;
    }
  }

  if (sdTersedia) {
    if (namaFileLog.length() == 0 || (millis() - waktuMulaiLog >= DURASI_LOG_MS)) {
      buatFileLogBaru();
    }

    if (namaFileLog.length() > 0) {
      File file = SD.open(namaFileLog.c_str(), FILE_APPEND);
      if (!file && inisialisasiSD()) {
        file = SD.open(namaFileLog.c_str(), FILE_APPEND);
      }

      if (file) {
        file.println(
          String(tanggalTerkini) + "," +
          String(jamTerkini) + "," +
          String(suhuObjekTerkini, 1) + "," +
          String(suhuLingkunganTerkini, 1)
        );
        file.close();
        snprintf(statusSDTerkini, sizeof(statusSDTerkini), "%s", namaFileLog.c_str() + 1);
      } else {
        sdTersedia = false;
        snprintf(statusSDTerkini, sizeof(statusSDTerkini), "Memulihkan SD...");
      }
    }
  }
}

// ================= CALLBACK PESAN MQTT MASUK =================
void callback(char* topic, byte* payload, unsigned int length) {
  String topikStr = String(topic);
  String pesan = "";
  for (unsigned int i = 0; i < length; i++) {
    pesan += (char)payload[i];
  }
  pesan.trim();

  if (topikStr == (namaMobil + "/arah")) {
    String arahLama = arahSekarang;
    if (pesan == "MAJU") maju();
    else if (pesan == "MUNDUR") mundur();
    else if (pesan == "KIRI") belokKiri();
    else if (pesan == "KANAN") belokKanan();
    else berhenti();

    if (arahSekarang != arahLama) {
      kirimLog("Motor: " + arahSekarang + " (PWM " + String(kecepatanMotor) + ")");
    }
  }
  else if (topikStr == (namaMobil + "/kecepatan")) {
    kecepatanMotor = constrain(pesan.toInt(), 100, 255);
    if (arahSekarang != "STOP") {
      analogWrite(ENA, kecepatanMotor);
      analogWrite(ENB, kecepatanMotor);
    }
    kirimLog("Kecepatan PWM diatur: " + String(kecepatanMotor));
  }
  else if (topikStr == (namaMobil + "/lengan")) {
    sudutLengan = constrain(pesan.toInt(), 0, 180);
    int sudutLenganTerbalik = 180 - sudutLengan;
    servoLengan.write(sudutLenganTerbalik);
    kirimLog("Servo Lengan: " + String(sudutLengan) + " deg (aktual: " + String(sudutLenganTerbalik) + ")");
  }
  else if (topikStr == (namaMobil + "/capit")) {
    sudutCapit = constrain(pesan.toInt(), 0, 180);
    int sudutCapitTerbalik = 180 - sudutCapit;
    servoCapit.write(sudutCapitTerbalik);
    kirimLog("Servo Capit: " + String(sudutCapit) + " deg (aktual: " + String(sudutCapitTerbalik) + ")");
  }
  else if (topikStr == (namaMobil + "/led")) {
    ledAktif = (pesan == "ON" || pesan == "1");
    digitalWrite(LED_PIN, ledAktif ? HIGH : LOW);
    kirimLog(String("LED ESP32: ") + (ledAktif ? "MENYALA" : "MATI"));
  }
  else if (topikStr == (namaMobil + "/ping")) {
    kirimSemuaTelemetri();
    client.publish((namaMobil + "/lengan").c_str(), String(sudutLengan).c_str());
    client.publish((namaMobil + "/capit").c_str(), String(sudutCapit).c_str());
  }
  else if (topikStr == (namaMobil + "/wifi") && pesan == "RESET") {
    berhenti();
    kirimLog("Reset WiFi diterima! Membuka WiFiManager...");
    delay(500);
    wm.resetSettings();
    ESP.restart();
  }
}

// ================= KONEKSI ULANG MQTT =================
void reconnectMQTT() {
  static unsigned long terakhirCoba = 0;
  if (client.connected()) return;
  if (millis() - terakhirCoba < 3000) return;
  terakhirCoba = millis();

  String clientId = "ESP32_" + namaMobil + "_" + String(random(0xffff), HEX);
  if (client.connect(clientId.c_str())) {
    client.subscribe((namaMobil + "/arah").c_str());
    client.subscribe((namaMobil + "/kecepatan").c_str());
    client.subscribe((namaMobil + "/lengan").c_str());
    client.subscribe((namaMobil + "/capit").c_str());
    client.subscribe((namaMobil + "/led").c_str());
    client.subscribe((namaMobil + "/ping").c_str());
    client.subscribe((namaMobil + "/wifi").c_str());

    servoLengan.write(180 - sudutLengan);
    servoCapit.write(180 - sudutCapit);
    client.publish((namaMobil + "/lengan").c_str(), String(sudutLengan).c_str());
    client.publish((namaMobil + "/capit").c_str(), String(sudutCapit).c_str());

    kirimSemuaTelemetri();
    kirimLog("MQTT Terhubung (" + namaMobil + ") | WiFi: " + ambilNamaWiFi() + " | IP: " + WiFi.localIP().toString());
  }
}

// ================= SETUP =================
void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(PIN_BOOT, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  servoLengan.setPeriodHertz(50);
  servoCapit.setPeriodHertz(50);
  servoLengan.attach(PIN_SERVO_LENGAN, 500, 2400);
  servoCapit.attach(PIN_SERVO_CAPIT, 500, 2400);
  servoLengan.write(180 - sudutLengan);
  servoCapit.write(180 - sudutCapit);

  pinMode(ENA, OUTPUT); pinMode(IN1, OUTPUT); pinMode(IN2, OUTPUT);
  pinMode(ENB, OUTPUT); pinMode(IN3, OUTPUT); pinMode(IN4, OUTPUT);
  berhenti();

  Wire.begin(I2C_SDA, I2C_SCL);

  if (mlx.begin(0x5A, &Wire)) {
    mlxTersedia = true;
    suhuObjekTerkini = mlx.readObjectTempC();
    suhuLingkunganTerkini = mlx.readAmbientTempC();
    Serial.println("[OK] Sensor MLX90614 (GY-906) siap.");
  } else {
    mlxTersedia = false;
    Serial.println("[PERINGATAN] Sensor MLX90614 tidak terdeteksi di SDA(21)/SCL(22)!");
  }

  if (!rtc.begin()) {
    rtcTersedia = false;
    Serial.println("[PERINGATAN] RTC DS3231 tidak terdeteksi di SDA(21)/SCL(22)!");
  } else {
    rtcTersedia = true;
    Serial.println("[OK] RTC DS3231 siap.");
    if (rtc.lostPower()) {
      Serial.println("[INFO] RTC kehilangan daya, menyetel jam sesuai waktu compile...");
      rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }
    DateTime now = rtc.now();
    snprintf(tanggalTerkini, sizeof(tanggalTerkini), "%04d-%02d-%02d", now.year(), now.month(), now.day());
    snprintf(jamTerkini, sizeof(jamTerkini), "%02d:%02d:%02d", now.hour(), now.minute(), now.second());
  }

  if (inisialisasiSD()) {
    Serial.println("[OK] MicroSD Card siap.");
    buatFileLogBaru();
  } else {
    snprintf(statusSDTerkini, sizeof(statusSDTerkini), "Tidak Ada");
    Serial.println("[PERINGATAN] MicroSD Card gagal / tidak terpasang.");
  }

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);

  if (digitalRead(PIN_BOOT) == LOW) {
    Serial.println("[NOTIF] Tombol BOOT ditekan -> Mereset WiFi...");
    wm.resetSettings();
  }

  WiFi.begin();
  Serial.print("Menyambung ke WiFi tersimpan (maks 5 detik)");
  unsigned long mulaiKoneksi = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - mulaiKoneksi < 5000)) {
    delay(250);
    Serial.print(".");
  }

  if (WiFi.status() != WL_CONNECTED) {
    String portalAP = "ALTARA-Team17-Setup";
    Serial.println("\n[NOTIF] WiFi tidak menyambung dalam 5 detik!");
    Serial.println("[NOTIF] Membuka WiFiManager -> Sambungkan HP ke WiFi: " + portalAP);
    wm.setConfigPortalTimeout(180);
    if (!wm.startConfigPortal(portalAP.c_str(), "12345678")) {
      Serial.println("Gagal mengatur WiFi baru, merestart...");
      delay(1000);
      ESP.restart();
    }
  }

  WiFi.setSleep(false);
  fbClient.setInsecure(); // Konfigurasi HTTPS Firebase global sekali saat setup
  Serial.println("\n[OK] WiFi Terhubung! SSID: " + ambilNamaWiFi() + " | IP: " + WiFi.localIP().toString());

  sinkronRTCdenganNTP();

  espClient.setNoDelay(true);
  client.setServer(mqtt_server, 1883);
  client.setCallback(callback);
}

// ================= LOOP UTAMA (SINGLE-CORE NON-BLOCKING, ANTI BENTROK) =================
void loop() {
  unsigned long sekarang = millis();
  bool wifiOnline = (WiFi.status() == WL_CONNECTED);

  // 1. Tahan tombol BOOT 3 detik untuk reset pengaturan WiFi
  if (digitalRead(PIN_BOOT) == LOW) {
    if (tombolBootDitekan == 0) tombolBootDitekan = sekarang;
    if (sekarang - tombolBootDitekan >= 3000) {
      berhenti();
      Serial.println("[NOTIF] Reset WiFiManager via tombol BOOT!");
      wm.resetSettings();
      delay(500);
      ESP.restart();
    }
  } else {
    tombolBootDitekan = 0;
  }

  // 2. Fail-safe motor otomatis berhenti jika sinyal kendali terputus
  if (arahSekarang != "STOP" && (sekarang - lastMotorCmd > FAILSAFE_MS)) {
    berhenti();
    kirimLog("Fail-safe: motor berhenti otomatis");
  }

  // 3. Koneksi MQTT ke Dashboard
  if (wifiOnline && !client.connected()) {
    reconnectMQTT();
  }
  client.loop();

  // 4. Kirim {"hotspot":true} ke Firebase dosen saat suhu objek >= 45 C (retry tiap 500 ms sampai sukses)
  if (hotspotPending && !hotspotTerkirim && wifiOnline && (sekarang - lastFirebase >= FB_RETRY_MS)) {
    lastFirebase = sekarang;
    if (kirimHotspotFirebase()) {
      hotspotTerkirim = true;
      hotspotPending = false;
      statusFirebaseChip = "OK (HOTSPOT)";
      if (client.connected()) {
        client.publish((namaMobil + "/firebase").c_str(), statusFirebaseChip.c_str(), true);
      }
      kirimLog("[FIREBASE OK] Status {\"hotspot\":true} terkirim ke server dosen!");
    } else {
      statusFirebaseChip = "RETRYING...";
      Serial.println("[Firebase] Belum terkirim, mencoba lagi dalam 500 ms...");
    }
  }

  // 5. Sinkronisasi ulang NTP WIB bila saat boot belum terhubung
  if (rtcTersedia && !rtcSudahSinkronNTP && wifiOnline && (sekarang - lastRetryNTP >= 30000)) {
    lastRetryNTP = sekarang;
    sinkronRTCdenganNTP();
  }

  // 6. Baca Sensor MLX90614 & RTC setiap 500 ms
  if (sekarang - lastSensorBaca >= 500) {
    lastSensorBaca = sekarang;

    if (mlxTersedia) {
      float obj = mlx.readObjectTempC();
      float amb = mlx.readAmbientTempC();
      if (!isnan(obj) && obj > -70.0 && obj < 400.0) {
        suhuObjekTerkini = obj;

        // Suhu mencapai >= 45.0 C -> kunci status pengiriman hotspot ke Firebase dosen
        if (suhuObjekTerkini >= SUHU_HOTSPOT && !hotspotTerkirim && !hotspotPending) {
          hotspotPending = true;
          lastFirebase = 0;
          statusFirebaseChip = "KIRIM HOTSPOT...";
          kirimLog("Suhu objek " + String(suhuObjekTerkini, 1) + " C >= 45 C -> Kirim hotspot ke Firebase!");
        }
        // Reset otomatis jika suhu objek sudah didinginkan < 40 C (siap untuk tes ulang QC)
        else if (suhuObjekTerkini < SUHU_RESET_HOTSPOT && hotspotTerkirim) {
          hotspotTerkirim = false;
          hotspotPending = false;
          statusFirebaseChip = "STANDBY (<45C)";
          if (client.connected()) {
            client.publish((namaMobil + "/firebase").c_str(), statusFirebaseChip.c_str(), true);
          }
        }
      }
      if (!isnan(amb) && amb > -70.0 && amb < 150.0) {
        suhuLingkunganTerkini = amb;
      }
    }

    if (rtcTersedia) {
      DateTime now = rtc.now();
      snprintf(tanggalTerkini, sizeof(tanggalTerkini), "%04d-%02d-%02d", now.year(), now.month(), now.day());
      snprintf(jamTerkini, sizeof(jamTerkini), "%02d:%02d:%02d", now.hour(), now.minute(), now.second());
    }
  }

  // 7. Pencatatan MicroSD Card setiap 3 detik (atau cek ulang tiap 8 detik bila tidak terpasang)
  unsigned long intervalSD = sdTersedia ? 3000 : 8000;
  if (sekarang - lastSD >= intervalSD) {
    lastSD = sekarang;
    catatLogSD();
  }

  // 8. Kirim telemetri ke Dashboard Web setiap 2 detik
  if (sekarang - lastTimerTelemetri >= 2000) {
    lastTimerTelemetri = sekarang;
    kirimSemuaTelemetri();
  }
}
