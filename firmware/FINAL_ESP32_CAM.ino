#include "esp_camera.h"
#include <WiFi.h>
#include <WebSocketsClient.h>
#include <Arduino_JSON.h>
#include <WiFiUdp.h>

// =====================================================================
// 1. CONFIGURATION
// =====================================================================
const char* WIFI_SSID = "ESP32TEST";
const char* WIFI_PASS = "123456789";

#define DISCOVERY_PORT 4210
#define DISCOVERY_MSG "ESP32_DISCOVER"
#define CAMERA_WS_PATH "/ws_cam"

String pythonIP = "";
int pythonPort = 8000;

WiFiUDP udp;
WebSocketsClient ws;

// =====================================================================
// 2. MOTOR DRIVER (L298N) — USING SAFE ESP32-CAM GPIOs
// =====================================================================
// GPIO 14, 15, 13, 2 are SAFE for motor control.
#define IN1 14   // Motor input 1
#define IN2 15   // Motor input 2
#define IN3 13   // Motor input 3
#define IN4 2    // Motor input 4  (GPIO2 is safe output)

void stopMotor() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, LOW);
}

void forwardMotor() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);
}

void backMotor() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);
}

void leftMotor() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);
}

void rightMotor() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);
}

// =====================================================================
// 3. CAMERA SETUP (AI Thinker)
// =====================================================================
#define CAMERA_MODEL_AI_THINKER
#include "esp_camera.h"

// For AI Thinker ESP32-CAM module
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


void startCamera() {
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
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;

  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;

  config.frame_size = FRAMESIZE_QVGA;
  config.jpeg_quality = 12;
  config.fb_count = 2;

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed: 0x%x\n", err);
    delay(2000);
    ESP.restart();
  }
}

// =====================================================================
// 4. AUTO-DISCOVERY
// =====================================================================
bool discoverPythonServer() {
  Serial.println("[DISCOVERY] Sending broadcast...");

  udp.beginPacket("255.255.255.255", DISCOVERY_PORT);
  udp.print(DISCOVERY_MSG);
  udp.endPacket();

  unsigned long start = millis();
  while (millis() - start < 3000) {
    int size = udp.parsePacket();
    if (size) {
      char buf[100];
      udp.read(buf, 100);
      String resp = String(buf);

      Serial.println("[DISCOVERY] Received: " + resp);

      if (resp.startsWith("ESP32_DISCOVER_ACK")) {
        int p1 = resp.indexOf(":");
        int p2 = resp.indexOf(":", p1 + 1);

        pythonIP = resp.substring(p1 + 1, p2);
        pythonPort = resp.substring(p2 + 1).toInt();
        Serial.println("[DISCOVERY] Python IP = " + pythonIP);
        Serial.println("[DISCOVERY] Python Port = " + String(pythonPort));
        return true;
      }
    }
  }
  return false;
}

// =====================================================================
// 5. HANDLE JSON COMMANDS FROM PYTHON
// =====================================================================
void handleCommand(String msg) {
  JSONVar d = JSON.parse(msg);
  if (!d.hasOwnProperty("type")) return;

  String type = (const char*)d["type"];

  if (type == "motor") {
    String action = (const char*)d["action"];

    if (action == "forward") forwardMotor();
    else if (action == "back") backMotor();
    else if (action == "left") leftMotor();
    else if (action == "right") rightMotor();
    else stopMotor();
  }

  if (type == "camera") {
    String cmd = (const char*)d["cmd"];
    if (cmd == "capture") {
      camera_fb_t *fb = esp_camera_fb_get();
      if (!fb) return;

      ws.sendBIN(fb->buf, fb->len);
      esp_camera_fb_return(fb);
    }
  }
}

// =====================================================================
// 6. WEBSOCKET CALLBACK HANDLER
// =====================================================================
void wsEvent(WStype_t type, uint8_t * payload, size_t len) {
  if (type == WStype_TEXT) {
    handleCommand(String((char*)payload));
  }
  if (type == WStype_CONNECTED) {
    Serial.println("[WS] Connected!");
  }
  if (type == WStype_DISCONNECTED) {
    Serial.println("[WS] Disconnected!");
  }
}

// =====================================================================
// 7. CAMERA HTTP STREAM SERVER
// =====================================================================
WiFiServer server(80);

void handleClient() {
  WiFiClient client = server.available();
  if (!client) return;

  String req = client.readStringUntil('\r');
  client.readStringUntil('\n');

  if (req.indexOf("GET /stream") >= 0) {
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: multipart/x-mixed-replace; boundary=frame");
    client.println();

    while (client.connected()) {
      camera_fb_t *fb = esp_camera_fb_get();
      if (!fb) continue;

      client.printf("--frame\r\n");
      client.printf("Content-Type: image/jpeg\r\n");
      client.printf("Content-Length: %u\r\n\r\n", fb->len);
      client.write(fb->buf, fb->len);
      client.printf("\r\n");

      esp_camera_fb_return(fb);
      delay(50);
    }

  } else if (req.indexOf("GET /capture.jpg") >= 0) {
    camera_fb_t *fb = esp_camera_fb_get();
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: image/jpeg");
    client.println("Content-Length: " + String(fb->len));
    client.println();
    client.write(fb->buf, fb->len);
    esp_camera_fb_return(fb);
  }

  client.stop();
}

// =====================================================================
// 8. SETUP
// =====================================================================
void setup() {
  Serial.begin(115200);

  // Motor GPIO setup
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  stopMotor();

  // WiFi
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.println("Connecting...");
  while (WiFi.status() != WL_CONNECTED) { delay(300); Serial.print("."); }
  Serial.println("\nConnected!");

  // Camera
  startCamera();

  // HTTP server
  server.begin();

  // Auto-discovery
  if (!discoverPythonServer()) {
    Serial.println("[ERROR] No Python server found!");
    delay(2000);
  }

  // WebSocket
  ws.begin(pythonIP.c_str(), pythonPort, CAMERA_WS_PATH);
  ws.onEvent(wsEvent);
  ws.setReconnectInterval(3000);
}

// =====================================================================
// 9. LOOP
// =====================================================================
void loop() {
  ws.loop();
  handleClient();
}
