#include "esp_camera.h"
#include "esp_http_server.h"
#include <WiFi.h>

// ================= KONFIGURASI HOTSPOT ESP32-CAM ALTARA =================
const char* ssid = "ESP32-Cam Altara";
const char* password = "espcamaltara";

// Pemetaan pin kamera AI-Thinker
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22
#define LED_FLASH_PIN      4

#define STREAM_BOUNDARY "123456789000000000000987654321"
static const char* STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" STREAM_BOUNDARY;
static const char* STREAM_PART_HEADER = "\r\n--" STREAM_BOUNDARY "\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

httpd_handle_t webServer = NULL;
httpd_handle_t streamServer = NULL;
bool flashAktif = false;
bool kameraTerbalik = true; // Default true karena modul dipasang terbalik

static esp_err_t indexHandler(httpd_req_t *req) {
  const char* halamanHtml = R"rawliteral(
<!DOCTYPE html>
<html lang="id">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
  <title>Altara Vision Live - Team 17</title>
  <style>
    :root {
      --biru-utama: #0284c7;
      --biru-gelap: #0c4a6e;
      --biru-muda: #f0f9ff;
      --putih: #ffffff;
      --teks-gelap: #0f172a;
      --teks-abu: #475569;
      --border-biru: #bae6fd;
      --merah-live: #dc2626;
    }

    * { box-sizing: border-box; margin: 0; padding: 0; }

    body {
      font-family: 'Segoe UI', system-ui, -apple-system, sans-serif;
      background: linear-gradient(145deg, #ffffff 0%, #f0f9ff 55%, #e0f2fe 100%);
      color: var(--teks-gelap);
      min-height: 100dvh;
      display: flex;
      flex-direction: column;
      overflow-x: hidden;
      position: relative;
    }

    /* Watermark latar belakang Altara */
    .watermark {
      position: fixed;
      inset: 0;
      pointer-events: none;
      display: flex;
      align-items: center;
      justify-content: center;
      opacity: 0.06;
      z-index: 0;
    }

    /* Header Cyber Blue */
    header {
      background: linear-gradient(90deg, var(--biru-utama) 0%, var(--biru-gelap) 100%);
      color: var(--putih);
      padding: 12px 18px;
      display: flex;
      align-items: center;
      justify-content: space-between;
      box-shadow: 0 3px 12px rgba(2, 132, 199, 0.28);
      border-bottom: 3px solid var(--border-biru);
      z-index: 10;
    }

    .brand {
      display: flex;
      align-items: center;
      gap: 10px;
    }

    .brand-icon {
      width: 34px;
      height: 34px;
      background: var(--putih);
      color: var(--biru-utama);
      border-radius: 8px;
      display: grid;
      place-items: center;
      font-weight: 900;
      font-size: 16px;
      letter-spacing: -0.5px;
      box-shadow: 0 2px 6px rgba(0,0,0,0.15);
    }

    .brand-text h1 {
      font-size: 16px;
      font-weight: 800;
      letter-spacing: 0.6px;
      text-transform: uppercase;
    }

    .brand-text span {
      font-size: 11px;
      opacity: 0.9;
      display: block;
    }

    .badge-ap {
      background: rgba(255, 255, 255, 0.18);
      border: 1px solid rgba(255, 255, 255, 0.4);
      padding: 4px 10px;
      border-radius: 999px;
      font-size: 11px;
      font-weight: 600;
      font-family: monospace;
    }

    /* Layout Utama: Vertikal (Portrait) Default */
    main {
      position: relative;
      z-index: 1;
      flex: 1;
      width: 100%;
      max-width: 1200px;
      margin: 0 auto;
      padding: 14px;
      display: flex;
      flex-direction: column;
      gap: 14px;
    }

    /* Player Video */
    .player-card {
      background: var(--putih);
      border: 1.5px solid var(--border-biru);
      border-radius: 14px;
      padding: 10px;
      box-shadow: 0 8px 24px rgba(2, 132, 199, 0.10);
      display: flex;
      flex-direction: column;
      gap: 8px;
    }

    .video-wrapper {
      position: relative;
      width: 100%;
      aspect-ratio: 16 / 9;
      max-height: 62dvh;
      background: #090d16;
      border-radius: 10px;
      overflow: hidden;
      display: flex;
      align-items: center;
      justify-content: center;
    }

    .video-wrapper img {
      width: 100%;
      height: 100%;
      object-fit: contain;
      display: block;
    }

    /* Overlay Atas Player */
    .yt-top-bar {
      position: absolute;
      top: 0;
      left: 0;
      right: 0;
      padding: 10px 12px;
      background: linear-gradient(180deg, rgba(0,0,0,0.72) 0%, transparent 100%);
      display: flex;
      justify-content: space-between;
      align-items: center;
      pointer-events: none;
    }

    .live-pill {
      display: inline-flex;
      align-items: center;
      gap: 6px;
      background: var(--merah-live);
      color: #fff;
      font-size: 11px;
      font-weight: 800;
      padding: 3px 9px;
      border-radius: 4px;
      letter-spacing: 0.6px;
    }

    .live-dot {
      width: 7px;
      height: 7px;
      background: #fff;
      border-radius: 50%;
      animation: kedip 1.2s infinite;
    }

    @keyframes kedip {
      0%, 100% { opacity: 1; }
      50% { opacity: 0.25; }
    }

    .res-tag {
      background: rgba(15, 23, 42, 0.78);
      color: #f8fafc;
      border: 1px solid rgba(186, 230, 253, 0.35);
      font-size: 11px;
      font-weight: 700;
      padding: 3px 8px;
      border-radius: 4px;
      font-family: monospace;
    }

    /* Overlay Bawah Player */
    .yt-bottom-bar {
      position: absolute;
      bottom: 0;
      left: 0;
      right: 0;
      padding: 18px 12px 10px;
      background: linear-gradient(0deg, rgba(0,0,0,0.85) 0%, transparent 100%);
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 8px;
    }

    .stream-info {
      color: #e2e8f0;
      font-size: 12px;
      display: flex;
      align-items: center;
      gap: 6px;
    }

    .yt-actions {
      display: flex;
      align-items: center;
      gap: 6px;
    }

    .btn-yt {
      background: rgba(255, 255, 255, 0.16);
      color: #fff;
      border: 1px solid rgba(255, 255, 255, 0.25);
      border-radius: 6px;
      padding: 5px 9px;
      font-size: 11px;
      font-weight: 700;
      cursor: pointer;
      display: inline-flex;
      align-items: center;
      gap: 4px;
      transition: 0.2s;
    }

    .btn-yt:hover { background: rgba(255, 255, 255, 0.28); }
    .btn-yt:active { transform: scale(0.95); }
    .btn-yt.active {
      background: var(--biru-utama);
      border-color: #7dd3fc;
    }

    /* Mode Fullscreen / Layar Penuh */
    .video-wrapper.is-fullscreen {
      position: fixed !important;
      inset: 0 !important;
      width: 100vw !important;
      height: 100dvh !important;
      max-height: 100dvh !important;
      border-radius: 0 !important;
      z-index: 9999 !important;
      background: #000 !important;
    }

    /* Panel Kontrol Altara */
    .control-panel {
      background: var(--putih);
      border: 1.5px solid var(--border-biru);
      border-radius: 14px;
      padding: 14px;
      box-shadow: 0 8px 24px rgba(2, 132, 199, 0.10);
      display: flex;
      flex-direction: column;
      gap: 12px;
    }

    .panel-title {
      font-size: 12px;
      font-weight: 800;
      text-transform: uppercase;
      letter-spacing: 0.6px;
      color: var(--biru-utama);
      border-bottom: 1px solid var(--border-biru);
      padding-bottom: 6px;
    }

    .btn-grid {
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 10px;
    }

    .ctrl-btn {
      background: var(--putih);
      color: var(--teks-gelap);
      border: 1.5px solid #e2e8f0;
      border-radius: 10px;
      padding: 12px 10px;
      font-size: 13px;
      font-weight: 700;
      cursor: pointer;
      display: flex;
      flex-direction: column;
      align-items: center;
      justify-content: center;
      gap: 5px;
      transition: all 0.2s ease;
    }

    .ctrl-btn small {
      font-size: 11px;
      font-weight: 500;
      color: var(--teks-abu);
    }

    .ctrl-btn.on {
      background: var(--biru-utama);
      color: var(--putih);
      border-color: var(--biru-gelap);
      box-shadow: 0 4px 12px rgba(2, 132, 199, 0.28);
    }

    .ctrl-btn.on small { color: #e0f2fe; }

    .res-group {
      display: grid;
      grid-template-columns: repeat(3, 1fr);
      gap: 8px;
    }

    .res-btn {
      padding: 9px 6px;
      border-radius: 8px;
      border: 1.5px solid var(--border-biru);
      background: var(--biru-muda);
      color: var(--biru-gelap);
      font-size: 12px;
      font-weight: 700;
      cursor: pointer;
      transition: 0.2s;
    }

    .res-btn.selected {
      background: var(--biru-utama);
      color: var(--putih);
      border-color: var(--biru-utama);
    }

    /* Responsif Horizontal (Landscape HP / Tablet / Desktop) */
    @media (orientation: landscape) and (min-width: 560px) {
      header { padding: 8px 18px; }
      main {
        flex-direction: row;
        align-items: stretch;
        padding: 10px 14px;
        height: calc(100dvh - 56px);
      }
      .player-card {
        flex: 1;
        justify-content: center;
      }
      .video-wrapper {
        height: 100%;
        max-height: none;
        aspect-ratio: auto;
      }
      .control-panel {
        width: 270px;
        flex-shrink: 0;
        justify-content: space-between;
        overflow-y: auto;
      }
      .btn-grid {
        grid-template-columns: 1fr;
      }
    }
  </style>
</head>
<body>

  <!-- Watermark Altara -->
  <div class="watermark">
    <svg width="340" height="340" viewBox="0 0 24 24" fill="#0284c7">
      <path d="M21 3L3 10.53v.98l6.84 2.65L12.48 21h.98L21 3z"/>
    </svg>
  </div>

  <header>
    <div class="brand">
      <div class="brand-icon">AL</div>
      <div class="brand-text">
        <h1>Altara Cam</h1>
        <span>Team 17 // FPV Optical Feed</span>
      </div>
    </div>
    <div class="badge-ap">192.168.4.1</div>
  </header>

  <main>
    <!-- Area Pemutar Video -->
    <section class="player-card">
      <div class="video-wrapper" id="videoBox">
        <img id="videoStream" alt="Menghubungkan stream kamera..." />

        <div class="yt-top-bar">
          <div class="live-pill"><span class="live-dot"></span> LIVE</div>
          <div class="res-tag" id="badgeRes">CIF • 180°</div>
        </div>

        <div class="yt-bottom-bar">
          <div class="stream-info" id="statusText">Menghubungkan kamera...</div>
          <div class="yt-actions">
            <button class="btn-yt" onclick="muatStream()" title="Muat Ulang Stream">↻ Reload</button>
            <button class="btn-yt active" id="btnFs" onclick="toggleFullscreen()" title="Layar Penuh">⛶ Full</button>
          </div>
        </div>
      </div>
    </section>

    <!-- Panel Kontrol Samping / Bawah -->
    <aside class="control-panel">
      <div>
        <div class="panel-title">Kontrol Perangkat Altara</div>
        <div class="btn-grid" style="margin-top: 10px;">
          <button class="ctrl-btn" id="btnFlash" onclick="toggleFlash()">
            <span>💡 Lampu Flash</span>
            <small id="txtFlash">Status: MATI</small>
          </button>

          <button class="ctrl-btn on" id="btnFlip" onclick="toggleFlip()">
            <span>🔄 Orientasi 180°</span>
            <small id="txtFlip">Mode: TERBALIK (AKTIF)</small>
          </button>
        </div>
      </div>

      <div>
        <div class="panel-title">Resolusi Video</div>
        <div class="res-group" style="margin-top: 10px;">
          <button class="res-btn selected" id="res-cif" onclick="setResolusi('cif', this)">CIF<br><small style="font-size:10px">Cepat</small></button>
          <button class="res-btn" id="res-vga" onclick="setResolusi('vga', this)">VGA<br><small style="font-size:10px">Sedang</small></button>
          <button class="res-btn" id="res-hd" onclick="setResolusi('hd', this)">HD<br><small style="font-size:10px">Full Res</small></button>
        </div>
      </div>
    </aside>
  </main>

  <script>
    const img = document.getElementById('videoStream');
    const statusText = document.getElementById('statusText');
    const videoBox = document.getElementById('videoBox');
    const btnFs = document.getElementById('btnFs');
    const badgeRes = document.getElementById('badgeRes');
    const streamUrl = 'http://' + window.location.hostname + ':81/stream';

    let currentRes = 'CIF';
    let isFlipped = true;

    function updateBadge() {
      badgeRes.innerText = currentRes + (isFlipped ? ' • 180°' : ' • NORMAL');
    }

    function muatStream() {
      statusText.innerText = 'Menghubungkan stream...';
      img.src = streamUrl + '?t=' + Date.now();
    }

    img.onload = () => {
      statusText.innerText = '● Stream Aktif';
      statusText.style.color = '#4ade80';
    };

    img.onerror = () => {
      statusText.innerText = 'Koneksi terputus, menyambung ulang...';
      statusText.style.color = '#fbbf24';
      setTimeout(muatStream, 1500);
    };

    function toggleFullscreen() {
      const sedangFull = videoBox.classList.contains('is-fullscreen') || document.fullscreenElement;
      if (!sedangFull) {
        videoBox.classList.add('is-fullscreen');
        btnFs.innerHTML = '✕ Keluar';
        if (videoBox.requestFullscreen) {
          videoBox.requestFullscreen().catch(() => {});
        } else if (videoBox.webkitRequestFullscreen) {
          videoBox.webkitRequestFullscreen();
        }
      } else {
        videoBox.classList.remove('is-fullscreen');
        btnFs.innerHTML = '⛶ Full';
        if (document.fullscreenElement && document.exitFullscreen) {
          document.exitFullscreen().catch(() => {});
        }
      }
    }

    document.addEventListener('fullscreenchange', () => {
      if (!document.fullscreenElement) {
        videoBox.classList.remove('is-fullscreen');
        btnFs.innerHTML = '⛶ Full';
      }
    });

    function toggleFlash() {
      fetch('/flash').then(r => r.text()).then(state => {
        const btn = document.getElementById('btnFlash');
        const txt = document.getElementById('txtFlash');
        if (state === 'ON') {
          btn.classList.add('on');
          txt.innerText = 'Status: MENYALA';
        } else {
          btn.classList.remove('on');
          txt.innerText = 'Status: MATI';
        }
      });
    }

    function toggleFlip() {
      fetch('/flip').then(r => r.text()).then(state => {
        const btn = document.getElementById('btnFlip');
        const txt = document.getElementById('txtFlip');
        isFlipped = (state === 'FLIP');
        if (isFlipped) {
          btn.classList.add('on');
          txt.innerText = 'Mode: TERBALIK (AKTIF)';
        } else {
          btn.classList.remove('on');
          txt.innerText = 'Mode: NORMAL';
        }
        updateBadge();
      });
    }

    function setResolusi(val, el) {
      fetch('/resolution?val=' + val).then(r => r.text()).then(res => {
        document.querySelectorAll('.res-btn').forEach(b => b.classList.remove('selected'));
        el.classList.add('selected');
        currentRes = res;
        updateBadge();
      });
    }

    muatStream();
  </script>
</body>
</html>
)rawliteral";

  httpd_resp_set_type(req, "text/html");
  return httpd_resp_send(req, halamanHtml, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t streamHandler(httpd_req_t *req) {
  camera_fb_t *fb = NULL;
  esp_err_t res = ESP_OK;
  char partBuf[128];

  res = httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
  if (res != ESP_OK) return res;
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

  while (true) {
    fb = esp_camera_fb_get();
    if (!fb) {
      vTaskDelay(pdMS_TO_TICKS(30));
      continue;
    }

    size_t hlen = snprintf(partBuf, sizeof(partBuf), STREAM_PART_HEADER, fb->len);
    res = httpd_resp_send_chunk(req, partBuf, hlen);
    if (res == ESP_OK) {
      res = httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);
    }
    esp_camera_fb_return(fb);

    if (res != ESP_OK) break;
    vTaskDelay(pdMS_TO_TICKS(15));
  }

  return res;
}

static esp_err_t flashHandler(httpd_req_t *req) {
  flashAktif = !flashAktif;
  digitalWrite(LED_FLASH_PIN, flashAktif ? HIGH : LOW);
  httpd_resp_set_type(req, "text/plain");
  return httpd_resp_send(req, flashAktif ? "ON" : "OFF", HTTPD_RESP_USE_STRLEN);
}

static esp_err_t flipHandler(httpd_req_t *req) {
  kameraTerbalik = !kameraTerbalik;
  sensor_t *s = esp_camera_sensor_get();
  if (s != NULL) {
    s->set_vflip(s, kameraTerbalik ? 1 : 0);
    s->set_hmirror(s, kameraTerbalik ? 1 : 0);
  }
  httpd_resp_set_type(req, "text/plain");
  return httpd_resp_send(req, kameraTerbalik ? "FLIP" : "NORMAL", HTTPD_RESP_USE_STRLEN);
}

static esp_err_t resHandler(httpd_req_t *req) {
  char query[32];
  char val[16] = "cif";
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK) {
    httpd_query_key_value(query, "val", val, sizeof(val));
  }

  sensor_t *s = esp_camera_sensor_get();
  const char* label = "CIF";
  if (s != NULL) {
    if (strcmp(val, "hd") == 0 && psramFound()) {
      s->set_framesize(s, FRAMESIZE_HD);
      label = "HD";
    } else if (strcmp(val, "vga") == 0) {
      s->set_framesize(s, FRAMESIZE_VGA);
      label = "VGA";
    } else {
      s->set_framesize(s, FRAMESIZE_CIF);
      label = "CIF";
    }
  }

  httpd_resp_set_type(req, "text/plain");
  return httpd_resp_send(req, label, HTTPD_RESP_USE_STRLEN);
}

void mulaiServerKamera() {
  httpd_config_t configWeb = HTTPD_DEFAULT_CONFIG();
  configWeb.server_port = 80;
  configWeb.max_open_sockets = 4;
  configWeb.lru_purge_enable = true;

  httpd_uri_t uriIndex = { .uri = "/",           .method = HTTP_GET, .handler = indexHandler, .user_ctx = NULL };
  httpd_uri_t uriFlash = { .uri = "/flash",      .method = HTTP_GET, .handler = flashHandler, .user_ctx = NULL };
  httpd_uri_t uriFlip  = { .uri = "/flip",       .method = HTTP_GET, .handler = flipHandler,  .user_ctx = NULL };
  httpd_uri_t uriRes   = { .uri = "/resolution", .method = HTTP_GET, .handler = resHandler,   .user_ctx = NULL };

  if (httpd_start(&webServer, &configWeb) == ESP_OK) {
    httpd_register_uri_handler(webServer, &uriIndex);
    httpd_register_uri_handler(webServer, &uriFlash);
    httpd_register_uri_handler(webServer, &uriFlip);
    httpd_register_uri_handler(webServer, &uriRes);
  }

  httpd_config_t configStream = HTTPD_DEFAULT_CONFIG();
  configStream.server_port = 81;
  configStream.ctrl_port = 32769;
  configStream.max_open_sockets = 3;
  configStream.core_id = 1;
  httpd_uri_t uriStream = { .uri = "/stream", .method = HTTP_GET, .handler = streamHandler, .user_ctx = NULL };

  if (httpd_start(&streamServer, &configStream) == ESP_OK) {
    httpd_register_uri_handler(streamServer, &uriStream);
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_FLASH_PIN, OUTPUT);
  digitalWrite(LED_FLASH_PIN, LOW);

  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;
  config.pin_d0       = Y2_GPIO_NUM;
  config.pin_d1       = Y3_GPIO_NUM;
  config.pin_d2       = Y4_GPIO_NUM;
  config.pin_d3       = Y5_GPIO_NUM;
  config.pin_d4       = Y6_GPIO_NUM;
  config.pin_d5       = Y7_GPIO_NUM;
  config.pin_d6       = Y8_GPIO_NUM;
  config.pin_d7       = Y9_GPIO_NUM;
  config.pin_xclk     = XCLK_GPIO_NUM;
  config.pin_pclk     = PCLK_GPIO_NUM;
  config.pin_vsync    = VSYNC_GPIO_NUM;
  config.pin_href     = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn     = PWDN_GPIO_NUM;
  config.pin_reset    = RESET_GPIO_NUM;
  config.xclk_freq_hz = 16000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.grab_mode    = CAMERA_GRAB_WHEN_EMPTY;

  // Alokasikan buffer PSRAM hingga HD agar pergantian resolusi saat live aman
  if (psramFound()) {
    config.frame_size   = FRAMESIZE_HD;
    config.jpeg_quality = 14;
    config.fb_count     = 2;
  } else {
    config.frame_size   = FRAMESIZE_VGA;
    config.jpeg_quality = 16;
    config.fb_count     = 1;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("[GAGAL] Inisialisasi kamera error: 0x%x\n", err);
    return;
  }

  sensor_t *s = esp_camera_sensor_get();
  if (s != NULL) {
    // Mulai dengan resolusi CIF agar FPS tinggi & latensi rendah
    s->set_framesize(s, FRAMESIZE_CIF);

    // Putar gambar 180 derajat (vflip + hmirror) karena kamera dipasang terbalik
    s->set_vflip(s, 1);
    s->set_hmirror(s, 1);

    // Kalibrasi eksposur & warna OV2640
    s->set_brightness(s, 1);
    s->set_contrast(s, 0);
    s->set_saturation(s, 0);
    s->set_whitebal(s, 1);
    s->set_awb_gain(s, 1);
    s->set_exposure_ctrl(s, 1);
    s->set_aec2(s, 1);
    s->set_ae_level(s, 1);
    s->set_gain_ctrl(s, 1);
    s->set_gainceiling(s, (gainceiling_t)6);
  }

  for (int i = 0; i < 3; i++) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (fb) esp_camera_fb_return(fb);
    delay(50);
  }

  WiFi.mode(WIFI_AP);
  WiFi.softAP(ssid, password, 1, 0, 2);
  WiFi.setSleep(false);
  WiFi.setTxPower(WIFI_POWER_15dBm);

  mulaiServerKamera();
}

void loop() {
  delay(1000);
}
