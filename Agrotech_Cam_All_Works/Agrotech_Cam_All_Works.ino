#include "esp_camera.h"
#include <WiFi.h>
#include <WebServer.h>
#include "FS.h"
#include "SD_MMC.h"
#include <HTTPClient.h>        // ⬅ Untuk n8n
#include <WiFiClientSecure.h>  // Untuk Telegram

// ================== PINOUT KAMERA (AI THINKER) ==================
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
// ================================================================

// WiFi
const char* ssid = "Cryptozen";
const char* password = "290208XX";

// n8n Configuration - DIUBAH SESUAI WORKFLOW
const char* n8n_webhook_url = "https://n8n.srv1029043.hstgr.cloud/webhook/plant-detector";

WebServer server(80);

// ================================================================
// FUNGSI KIRIM FOTO KE n8n - DIPERBAIKI LOGIKA SUKSES
// ================================================================
bool sendToN8N(camera_fb_t * fb) {
  if (!fb || fb->len == 0) {
    Serial.println("❌ Frame buffer kosong untuk n8n");
    return false;
  }

  HTTPClient http;
  
  Serial.printf("📤 Mengirim %d bytes ke n8n...\n", fb->len);
  Serial.printf("📤 URL n8n: %s\n", n8n_webhook_url);
  
  http.setTimeout(15000);
  http.setReuse(true);
  
  bool beginSuccess = http.begin(String(n8n_webhook_url));
  if (!beginSuccess) {
    Serial.println("❌ Gagal mulai koneksi HTTP ke n8n");
    return false;
  }
  
  http.addHeader("Content-Type", "image/jpeg");
  http.addHeader("X-Device-ID", "ESP32-CAM-Plant");
  http.addHeader("X-Timestamp", String(millis()));
  
  Serial.println("🔄 POST ke n8n...");
  int httpResponseCode = http.POST(fb->buf, fb->len);
  
  bool success = false;
  if (httpResponseCode > 0) {
    String response = http.getString();
    Serial.printf("✅ n8n Response: %d\n", httpResponseCode);
    Serial.printf("✅ Pesan: %s\n", response.c_str());
    
    // PERBAIKAN: Hanya anggap sukses jika response code 200
    if (httpResponseCode == 200) {
      success = true;
      Serial.println("🟢 n8n menerima foto dengan sukses!");
    } else {
      Serial.printf("🔴 n8n merespons dengan error: %d\n", httpResponseCode);
      success = false;
    }
  } else {
    Serial.printf("❌ Gagal kirim ke n8n: %d\n", httpResponseCode);
    if (httpResponseCode == -1) Serial.println("  - Connection failed");
    if (httpResponseCode == -2) Serial.println("  - Send header failed");
    if (httpResponseCode == -3) Serial.println("  - Send payload failed");
    if (httpResponseCode == -4) Serial.println("  - Not connected");
    if (httpResponseCode == -5) Serial.println("  - Connection lost");
    if (httpResponseCode == -6) Serial.println("  - No stream");
    if (httpResponseCode == -7) Serial.println("  - No HTTP server");
    success = false;
  }
  
  http.end();
  return success;
}

// ================================================================
// FUNGSI SIMPAN FOTO KE SD CARD - TETAP SAMA
// ================================================================
String savePhotoSD(camera_fb_t * fb) {
  if (!fb) return "No frame buffer";

  String path = "/photo_" + String(millis()) + ".jpg";
  File file = SD_MMC.open(path, FILE_WRITE);
  if (!file) {
    Serial.println("Gagal buka file di SD Card");
    return "Gagal simpan foto";
  }

  file.write(fb->buf, fb->len);
  file.close();

  Serial.printf("📸 Foto tersimpan: %s (%u bytes)\n", path.c_str(), fb->len);
  return path;
}

// ================================================================
// HANDLER UNTUK n8n CAPTURE - DIPERBAIKI
// ================================================================
void handle_n8n_capture() {
  Serial.println("🌐 /n8n-capture endpoint DIAKSES!");
  
  camera_fb_t * fb = esp_camera_fb_get();
  if (!fb) {
    Serial.println("❌ Kamera gagal ambil foto");
    server.send(503, "application/json", "{\"status\":\"error\",\"message\":\"Camera failed\"}");
    return;
  }

  Serial.printf("📸 Foto diambil: %d bytes\n", fb->len);
  
  // Simpan ke SD Card
  String path = savePhotoSD(fb);

  // Kirim ke n8n
  Serial.println("🔄 Mengirim ke n8n...");
  bool n8nSuccess = sendToN8N(fb);
  
  // Response ke client
  String response = "{";
  response += "\"status\":\"" + String(n8nSuccess ? "success" : "error") + "\"";
  response += ",\"bytes_sent\":" + String(fb->len);
  response += ",\"sd_path\":\"" + path + "\"";
  response += ",\"timestamp\":\"" + String(millis()) + "\"";
  response += ",\"n8n_success\":" + String(n8nSuccess ? "true" : "false");
  response += "}";

  Serial.println("📨 Mengirim response ke browser: " + response);
  
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", response);
  
  esp_camera_fb_return(fb);
  Serial.println("✅ /n8n-capture SELESAI");
}

// ================================================================
// HANDLER UNTUK FOTO /jpg - DIPERBAIKI
// ================================================================
void handle_jpg() {
  Serial.println("🌐 /jpg endpoint DIAKSES!");
  
  camera_fb_t * fb = esp_camera_fb_get();
  if (!fb) {
    Serial.println("❌ Kamera gagal ambil foto");
    server.send(503, "text/plain", "Gagal ambil gambar dari kamera");
    return;
  }

  Serial.printf("📸 Foto diambil: %d bytes\n", fb->len);

  // Simpan ke SD Card
  String path = savePhotoSD(fb);

  // Kirim ke n8n
  Serial.println("🔄 Juga mengirim ke n8n...");
  bool n8nSuccess = sendToN8N(fb);

  // Kirim ke browser
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Content-Type", "image/jpeg");
  server.sendHeader("X-n8n-Success", n8nSuccess ? "true" : "false");
  server.send_P(200, "image/jpeg", (const char *)fb->buf, fb->len);
  
  esp_camera_fb_return(fb);
  Serial.println("✅ /jpg SELESAI");
}

// ================================================================
// HANDLER UNTUK STREAM VIDEO /stream - TETAP SAMA
// ================================================================
void handle_stream() {
  Serial.println("🌐 /stream endpoint DIAKSES!");
  
  WiFiClient client = server.client();
  String response = "HTTP/1.1 200 OK\r\n"
                    "Content-Type: multipart/x-mixed-replace; boundary=frame\r\n\r\n";
  client.print(response);

  while (client.connected()) {
    camera_fb_t * fb = esp_camera_fb_get();
    if (!fb) {
      Serial.println("Gagal ambil frame");
      continue;
    }

    client.printf("--frame\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", fb->len);
    client.write(fb->buf, fb->len);
    client.print("\r\n");

    esp_camera_fb_return(fb);
    delay(80);
  }
  Serial.println("✅ /stream SELESAI");
}

// ================================================================
// WEBSERVER SETUP - TETAP SAMA
// ================================================================
void startCameraServer() {
  server.on("/", []() {
    Serial.println("🌐 / endpoint DIAKSES!");
    server.send(200, "text/html",
      "<html><head><title>ESP32-CAM Stream SD + n8n</title></head>"
      "<body style='text-align:center;background:#111;color:white;'>"
      "<h2>📷 ESP32-CAM Stream + SD Card + n8n</h2>"
      "<p>"
      "<a href=\"/jpg\">📸 Ambil & Simpan Foto</a> | "
      "<a href=\"/n8n-capture\">🤖 Capture for n8n</a> | "
      "<a href=\"/stream\">🎥 Live Stream</a>"
      "</p>"
      "<img src=\"/stream\" width=\"100%\">"
      "</body></html>");
  });

  server.on("/jpg", HTTP_GET, handle_jpg);
  server.on("/stream", HTTP_GET, handle_stream);
  server.on("/n8n-capture", HTTP_GET, handle_n8n_capture);

  server.begin();
  Serial.println("✅ HTTP server started");
}

// ================================================================
// SETUP - DIPERBAIKI TEST KONEKSI
// ================================================================
void setup() {
  Serial.begin(115200);
  Serial.println();
  Serial.println("🚀 ESP32-CAM Plant Monitor + n8n");
  Serial.println("Menghubungkan ke WiFi...");

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500); 
    Serial.print(".");
  }

  Serial.println();
  Serial.print("✅ WiFi Connected! IP: ");
  Serial.println(WiFi.localIP());

  // 🆕 TEST KONEKSI n8n DI SETUP - DIPERBAIKI
  Serial.println("🔍 Testing koneksi ke n8n...");
  HTTPClient testHttp;
  testHttp.begin("https://n8n.srv1029043.hstgr.cloud/webhook/plant-detector");
  testHttp.addHeader("Content-Type", "text/plain");
  testHttp.addHeader("X-Test", "connection_test");

  int testCode = testHttp.POST("TEST_CONNECTION");
  Serial.printf("📡 n8n Test Response Code: %d\n", testCode);

  if (testCode == 200) {
    String response = testHttp.getString();
    Serial.printf("✅ n8n Response: %s\n", response.c_str());
    Serial.println("🎯 n8n siap menerima gambar!");
  } else {
    Serial.printf("❌ n8n Connection FAILED: %d\n", testCode);
    Serial.println("⚠ PERINGATAN: n8n mungkin tidak aktif atau path salah!");
    Serial.println("   - Pastikan workflow n8n AKTIF (toggle hijau)");
    Serial.println("   - Pastikan webhook method = POST");
    Serial.println("   - Pastikan path: /webhook/plant-detector");
  }
  testHttp.end();

  // ======= Inisialisasi SD CARD =======
  if (!SD_MMC.begin("/sdcard", true)) {
    Serial.println("❌ Gagal inisialisasi SD Card!");
  } else {
    uint8_t cardType = SD_MMC.cardType();
    if (cardType == CARD_NONE) {
      Serial.println("❌ Tidak ada SD card yang terdeteksi.");
    } else {
      Serial.println("✅ SD Card terdeteksi!");
      Serial.printf("Kapasitas: %llu MB\n", SD_MMC.cardSize() / (1024 * 1024));
    }
  }

  // ======= Konfigurasi Kamera =======
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 10000000;
  config.pixel_format = PIXFORMAT_JPEG;

  config.frame_size = FRAMESIZE_QVGA;
  config.jpeg_quality = 12;
  config.fb_count = 1;
  config.fb_location = CAMERA_FB_IN_DRAM;
  config.grab_mode = CAMERA_GRAB_LATEST;

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("❌ Gagal inisialisasi kamera! Error 0x%x\n", err);
    return;
  }

  Serial.println("✅ Kamera siap digunakan!");
  startCameraServer();

  Serial.println("🌐 Endpoints available:");
  Serial.println("   http://" + WiFi.localIP().toString() + "/");
  Serial.println("   http://" + WiFi.localIP().toString() + "/n8n-capture");
  Serial.println("   http://" + WiFi.localIP().toString() + "/jpg"); 
  Serial.println("   http://" + WiFi.localIP().toString() + "/stream");
  Serial.println("🔗 n8n Webhook URL: " + String(n8n_webhook_url));
  Serial.println("🎯 Sistem siap! Test dengan http://" + WiFi.localIP().toString() + "/n8n-capture");
}

// ================================================================
// LOOP - DIPERBAIKI LOGIKA SUKSES/GAGAL
// ================================================================
void loop() {
  server.handleClient();
  delay(10);

  static unsigned long lastSend = 0;
  unsigned long interval = 60000; // 1 menit

  if (millis() - lastSend > interval) {
    lastSend = millis();

    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("⚠ WiFi terputus, mencoba reconnect...");
      WiFi.reconnect();
      delay(5000);
      return;
    }

    Serial.println("\n\n🎯 ===== MULAI SIKLUS BARU =====");
    Serial.println("🕐 Menyiapkan foto untuk n8n DAN Telegram...");
    delay(2000);

    camera_fb_t * fb = esp_camera_fb_get();
    if (!fb) {
      Serial.println("❌ Gagal ambil foto");
      return;
    }

    // 🆕 KIRIM KE n8n - DENGAN LOGIKA YANG BENAR
    Serial.println("🔵 STEP 1: Kirim ke n8n");
    bool n8nSuccess = sendToN8N(fb);
    
    // PERBAIKAN: Hanya tampilkan berhasil jika benar-benar 200
    if (n8nSuccess) {
      Serial.println("🟢 STEP 1: BERHASIL - n8n menerima foto!");
    } else {
      Serial.println("🔴 STEP 1: GAGAL - n8n tidak merespons dengan sukses");
      Serial.println("💡 Tips: Pastikan workflow n8n AKTIF dan webhook method = POST");
    }

    // Simpan ke SD
    savePhotoSD(fb);

    // KIRIM KE TELEGRAM - TETAP BERJALAN MESKI n8n GAGAL
    Serial.println("🔵 STEP 2: Kirim ke Telegram");
    WiFiClientSecure client;
    client.setInsecure();
    client.setTimeout(15000);

    const char* host = "api.telegram.org";
    String botToken = "8132764929:AAEP1nQwGRnFrzpQuAt0uLFIwHEtQSkYdIo";
    String chatID = "6958717515";
    String url = "/bot" + botToken + "/sendPhoto?chat_id=" + chatID;

    Serial.println("📤 Menghubungkan ke Telegram API...");
    if (!client.connect(host, 443)) {
      Serial.println("❌ Gagal konek ke Telegram");
      client.stop();
      esp_camera_fb_return(fb);
      return;
    }

    Serial.println("✅ Terhubung ke Telegram, mengirim foto...");

    String head = "--RandomString\r\nContent-Disposition: form-data; name=\"photo\"; filename=\"esp32cam.jpg\"\r\nContent-Type: image/jpeg\r\n\r\n";
    String tail = "\r\n--RandomString--\r\n";
    uint32_t imageLen = fb->len;
    uint32_t totalLen = head.length() + imageLen + tail.length();

    client.printf("POST %s HTTP/1.1\r\n", url.c_str());
    client.println("Host: api.telegram.org");
    client.println("Content-Type: multipart/form-data; boundary=RandomString");
    client.print("Content-Length: ");
    client.println(totalLen);
    client.println();
    client.print(head);
    client.write(fb->buf, fb->len);
    client.print(tail);

    bool telegramSuccess = false;
    unsigned long timeout = millis();
    while (millis() - timeout < 15000) {
      while (client.available()) {
        String line = client.readStringUntil('\n');
        if (line.indexOf("\"ok\":true") != -1) {
          telegramSuccess = true;
          break;
        }
      }
      if (telegramSuccess) break;
      delay(10);
    }

    if (telegramSuccess) {
      Serial.println("🟢 STEP 2: BERHASIL - Telegram menerima foto!");
    } else {
      Serial.println("🔴 STEP 2: GAGAL - Telegram tidak merespons");
    }

    client.stop();
    esp_camera_fb_return(fb);
    
    Serial.println("⏰ Selesai siklus, tunggu 1 menit...");
    Serial.println("🎯 ===== AKHIR SIKLUS =====\n\n");
    delay(1000);
  }
}