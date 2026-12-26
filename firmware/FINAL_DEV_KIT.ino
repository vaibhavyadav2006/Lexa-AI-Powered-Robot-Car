#include <WiFi.h>
#include <WiFiUdp.h>
#include <WebSocketsClient.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "BluetoothA2DPSink.h"
#include "driver/i2s.h"

// ---------------- USER CONFIG ----------------
const char* WIFI_SSID = "ESP32TEST";
const char* WIFI_PASS = "123456789";

#define DISCOVERY_PORT 37020
#define DISCOVERY_MSG "ESP32_DISCOVER"
#define DISCOVERY_RESP_PREFIX "ESP32_DISCOVER_ACK"

const char* WS_PATH = "/ws_audio";

String pythonIP = "";
int pythonPort = 8000;

// ---------------- A2DP / ring buffer ----------------
// change if memory is tight
#define PCM_BUFFER_BYTES (200 * 1024) // 200 KB ring buffer
static uint8_t *pcm_ring = nullptr;
static volatile size_t rb_write = 0;
static volatile size_t rb_read = 0;

BluetoothA2DPSink a2dp_sink;

// A2DP provides stereo 16-bit PCM (usually 44100 or 48000). We will upload what we have as WAV
// WAV header will reflect the sample rate reported by A2DP callback (we'll assume 44100 by default)
uint32_t a2dp_sample_rate = 44100;
uint16_t a2dp_channels = 2;
uint16_t a2dp_bits = 16;

// ---------------- I2S OUT (MAX98357A) pins ----------------
#define I2S_OUT_BCLK 26   // BCLK
#define I2S_OUT_LRCL 27   // LRC / WS
#define I2S_OUT_DATA 25   // DIN

// ---------------- Ultrasonic (HC-SR04) pins ----------------
#define ULTRASONIC_TRIG 13
#define ULTRASONIC_ECHO 34

// ---------------- Websocket ----------------
WebSocketsClient webSocket;
WiFiUDP udp;

// ---------------- thresholds ----------------
const size_t AUTO_UPLOAD_THRESHOLD = 32 * 1024; // upload when >32KB of PCM
unsigned long last_auto_upload_ms = 0;
const unsigned long AUTO_UPLOAD_INTERVAL_MS = 4000; // at most every 4s

// ---------------- helper: ring buffer ----------------
void rb_init() {
  pcm_ring = (uint8_t*)malloc(PCM_BUFFER_BYTES);
  rb_write = rb_read = 0;
}

size_t rb_available() {
  if (!pcm_ring) return 0;
  if (rb_write >= rb_read) return rb_write - rb_read;
  return (PCM_BUFFER_BYTES - rb_read) + rb_write;
}

size_t rb_free_space() {
  return PCM_BUFFER_BYTES - rb_available() - 1;
}

size_t rb_write_bytes(const uint8_t *data, size_t len) {
  if (!pcm_ring) return 0;
  size_t free = rb_free_space();
  if (len > free) len = free;
  if (len == 0) return 0;
  size_t first = min(len, PCM_BUFFER_BYTES - rb_write);
  memcpy(pcm_ring + rb_write, data, first);
  rb_write = (rb_write + first) % PCM_BUFFER_BYTES;
  size_t rem = len - first;
  if (rem) {
    memcpy(pcm_ring + rb_write, data + first, rem);
    rb_write = (rb_write + rem) % PCM_BUFFER_BYTES;
  }
  return len;
}

size_t rb_read_bytes(uint8_t *dest, size_t len) {
  if (!pcm_ring) return 0;
  size_t avail = rb_available();
  if (len > avail) len = avail;
  if (len == 0) return 0;
  size_t first = min(len, PCM_BUFFER_BYTES - rb_read);
  memcpy(dest, pcm_ring + rb_read, first);
  rb_read = (rb_read + first) % PCM_BUFFER_BYTES;
  size_t rem = len - first;
  if (rem) {
    memcpy(dest + first, pcm_ring + rb_read, rem);
    rb_read = (rb_read + rem) % PCM_BUFFER_BYTES;
  }
  return len;
}

// ---------------- A2DP callback ----------------
// Many BluetoothA2DPSink versions provide a callback signature like this:
void audio_data_callback(const uint8_t *data, uint32_t len) {
  // Data is PCM (16-bit little-endian interleaved stereo usually)
  rb_write_bytes(data, len);
}

// ---------------- discovery ----------------
bool discoverPythonServer(uint32_t timeout_ms = 3000) {
  udp.begin(0);
  udp.beginPacket("255.255.255.255", DISCOVERY_PORT);
  udp.print(DISCOVERY_MSG);
  udp.endPacket();

  unsigned long start = millis();
  while (millis() - start < timeout_ms) {
    int size = udp.parsePacket();
    if (size) {
      char buf[200];
      int len = udp.read(buf, sizeof(buf) - 1);
      buf[len] = 0;
      String resp = String(buf);
      Serial.println("[DISCOVERY] " + resp);
      if (resp.startsWith(DISCOVERY_RESP_PREFIX)) {
        int p1 = resp.indexOf(':');
        int p2 = resp.indexOf(':', p1 + 1);
        if (p1 > 0 && p2 > p1) {
          pythonIP = resp.substring(p1 + 1, p2);
          pythonPort = resp.substring(p2 + 1).toInt();
          udp.stop();
          return true;
        }
      }
    }
    delay(50);
  }
  udp.stop();
  return false;
}

// ---------------- WAV header to buffer ----------------
void write_wav_header_to_buf(uint8_t *buf, uint32_t pcm_bytes, uint32_t sampleRate, uint16_t bitsPerSample, uint16_t channels) {
  memcpy(buf + 0, "RIFF", 4);
  uint32_t chunkSize = 36 + pcm_bytes;
  memcpy(buf + 4, &chunkSize, 4);
  memcpy(buf + 8, "WAVE", 4);
  memcpy(buf + 12, "fmt ", 4);
  uint32_t subChunk1 = 16;
  memcpy(buf + 16, &subChunk1, 4);
  uint16_t audioFormat = 1; memcpy(buf + 20, &audioFormat, 2);
  memcpy(buf + 22, &channels, 2);
  memcpy(buf + 24, &sampleRate, 4);
  uint32_t byteRate = sampleRate * channels * (bitsPerSample / 8);
  memcpy(buf + 28, &byteRate, 4);
  uint16_t blockAlign = channels * (bitsPerSample / 8);
  memcpy(buf + 32, &blockAlign, 2);
  memcpy(buf + 34, &bitsPerSample, 2);
  memcpy(buf + 36, "data", 4);
  memcpy(buf + 40, &pcm_bytes, 4);
}

// ---------------- upload buffer as wav ----------------
bool upload_buffer_as_wav_and_clear(const char* serverIP, int serverPort) {
  size_t avail = rb_available();
  if (avail < 1024) return false;

  // limit upload size
  size_t pcm_to_send = min(avail, (size_t)(100 * 1024)); // send up to 100KB
  uint32_t wav_total = 44 + pcm_to_send;
  uint8_t *out = (uint8_t*)malloc(wav_total);
  if (!out) return false;

  write_wav_header_to_buf(out, pcm_to_send, a2dp_sample_rate, a2dp_bits, a2dp_channels);
  rb_read_bytes(out + 44, pcm_to_send);

  String url = String("http://") + serverIP + ":" + String(serverPort) + "/upload_audio";
  HTTPClient http;
  http.begin(url);
  http.addHeader("Content-Type", "audio/wav");
  int httpCode = http.sendRequest("POST", out, wav_total);
  free(out);
  http.end();

  Serial.printf("[UPLOAD] HTTP %d\n", httpCode);
  return (httpCode >= 200 && httpCode < 300);
}

// ---------------- I2S OUT setup (MAX98357A) ----------------
void setup_i2s_out() {
  i2s_config_t i2s_config_tx = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate = 44100, // playback sample rate (will match WAV header)
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
    .communication_format = I2S_COMM_FORMAT_I2S_MSB,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 4,
    .dma_buf_len = 256,
    .use_apll = false,
    .tx_desc_auto_clear = true,
    .fixed_mclk = 0
  };

  i2s_pin_config_t pin_config_out = {
    .bck_io_num = I2S_OUT_BCLK,
    .ws_io_num = I2S_OUT_LRCL,
    .data_out_num = I2S_OUT_DATA,
    .data_in_num = -1
  };

  i2s_driver_install(I2S_NUM_1, &i2s_config_tx, 0, NULL);
  i2s_set_pin(I2S_NUM_1, &pin_config_out);
}

// ---------------- stream WAV from url to I2S out ----------------
bool stream_wav_from_url(const char* server_ip, int server_port, const char* path) {
  String url = String("http://") + server_ip + ":" + String(server_port) + String(path);
  Serial.println("[TTS] GET " + url);

  HTTPClient http;
  http.begin(url);
  int code = http.GET();
  if (code != 200) {
    Serial.println("[TTS] HTTP GET failed: " + String(code));
    http.end();
    return false;
  }

  WiFiClient *stream = http.getStreamPtr();
  // Read header 44 bytes
  uint8_t header[44];
  int headerRead = 0;
  unsigned long start = millis();
  while (headerRead < 44 && (millis() - start) < 5000) {
    if (stream->available()) {
      int r = stream->read(header + headerRead, 44 - headerRead);
      if (r > 0) headerRead += r;
    }
  }
  if (headerRead < 44) {
    Serial.println("[TTS] Failed to read WAV header");
    http.end();
    return false;
  }

  uint32_t sampleRate = *((uint32_t*)&header[24]);
  uint16_t bitsPerSample = *((uint16_t*)&header[34]);
  uint16_t channels = *((uint16_t*)&header[22]);
  Serial.printf("[TTS] WAV sr=%u bits=%u ch=%u\n", sampleRate, bitsPerSample, channels);

  // If sampleRate differs from I2S, you may want to reconfigure i2s or accept mismatch.
  // We'll stream raw PCM to I2S_NUM_1. I2S driver configured for 44100.
  const int CHUNK = 1024;
  uint8_t buffer[CHUNK];
  while (stream->connected()) {
    int r = stream->read(buffer, CHUNK);
    if (r <= 0) break;
    size_t written = 0;
    i2s_write(I2S_NUM_1, buffer, r, &written, portMAX_DELAY);
  }

  http.end();
  return true;
}

// ---------------- WebSocket event ----------------
void webSocketEvent(WStype_t type, uint8_t * payload, size_t length) {
  switch (type) {
    case WStype_DISCONNECTED:
      Serial.println("[WS] Disconnected");
      break;
    case WStype_CONNECTED:
      Serial.println("[WS] Connected");
      break;
    case WStype_TEXT:
      {
        String msg = String((char*)payload);
        Serial.println("[WS] TXT: " + msg);
        StaticJsonDocument<512> doc;
        DeserializationError err = deserializeJson(doc, msg);
        if (err) {
          Serial.println("[WS] JSON parse err");
          return;
        }
        const char* t = doc["type"];
        if (!t) return;
        String typeStr = String(t);

        if (typeStr == "play_tts") {
          const char* fname = doc["file"];
          if (fname) {
            String path = "/get_tts/";
            path += String(fname);
            // Stream TTS to speaker (no auto pause of BT)
            stream_wav_from_url(pythonIP.c_str(), pythonPort, path.c_str());
          }
        } else if (typeStr == "record_now") {
          // immediate upload of current buffer
          upload_buffer_as_wav_and_clear(pythonIP.c_str(), pythonPort);
        } else if (typeStr == "status_request") {
          // reply with ultrasonic read
          long d = -1;
          // take a quick measurement
          digitalWrite(ULTRASONIC_TRIG, LOW);
          delayMicroseconds(2);
          digitalWrite(ULTRASONIC_TRIG, HIGH);
          delayMicroseconds(10);
          digitalWrite(ULTRASONIC_TRIG, LOW);
          long duration = pulseIn(ULTRASONIC_ECHO, HIGH, 30000);
          if (duration > 0) d = duration / 58;
          StaticJsonDocument<128> out;
          out["type"] = "status";
          out["distance_cm"] = d;
          String s; serializeJson(out, s);
          webSocket.sendTXT(s);
        }
      }
      break;
    case WStype_BIN:
      Serial.println("[WS] BIN message (ignored)");
      break;
  }
}

// ---------------- Ultrasonic setup and read ----------------
void ultrasonic_setup() {
  pinMode(ULTRASONIC_TRIG, OUTPUT);
  pinMode(ULTRASONIC_ECHO, INPUT);
  digitalWrite(ULTRASONIC_TRIG, LOW);
}

long read_ultrasonic_cm() {
  digitalWrite(ULTRASONIC_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(ULTRASONIC_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(ULTRASONIC_TRIG, LOW);
  long duration = pulseIn(ULTRASONIC_ECHO, HIGH, 30000);
  if (duration == 0) return -1;
  return duration / 58;
}

// ---------------- setup() ----------------
void setup() {
  Serial.begin(115200);
  delay(200);

  // WiFi
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Connecting WiFi");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - start) < 15000) {
    Serial.print(".");
    delay(300);
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) Serial.println("WiFi: " + WiFi.localIP().toString());
  else Serial.println("WiFi not connected");

  // initialize ring buffer
  rb_init();

  // start A2DP sink and set callback
  // Note: different library versions have different callback API.
  // This uses set_stream_reader(callback) style — adjust if your installed library differs.
  a2dp_sink.set_stream_reader(audio_data_callback);
  a2dp_sink.start("ESP32_Mic_Sink");

  // setup I2S OUT for MAX98357A
  setup_i2s_out();

  // ultrasonic
  ultrasonic_setup();

  // discovery
  bool found = false;
  for (int i=0;i<3;i++) {
    if (discoverPythonServer(2000)) { found = true; break; }
    delay(200);
  }
  if (!found) Serial.println("[DISCOVERY] server not found");
  else {
    webSocket.begin(pythonIP.c_str(), pythonPort, WS_PATH);
    webSocket.onEvent(webSocketEvent);
    webSocket.setReconnectInterval(3000);
    Serial.println("[WS] connecting to " + pythonIP + ":" + String(pythonPort));
  }
}

// ---------------- loop() ----------------
unsigned long last_ultra = 0;
void loop() {
  webSocket.loop();

  // auto upload logic
  if (rb_available() > AUTO_UPLOAD_THRESHOLD && millis() - last_auto_upload_ms > AUTO_UPLOAD_INTERVAL_MS) {
    Serial.println("[AUTO_UPLOAD] threshold reached");
    bool ok = upload_buffer_as_wav_and_clear(pythonIP.c_str(), pythonPort);
    Serial.println(ok ? "[AUTO_UPLOAD] OK" : "[AUTO_UPLOAD] FAIL");
    last_auto_upload_ms = millis();
  }

  // periodic ultrasonic and send over ws
  if (millis() - last_ultra > 500) {
    last_ultra = millis();
    long d = read_ultrasonic_cm();
    if (d > 0 && webSocket.isConnected()) {
      StaticJsonDocument<128> doc;
      doc["type"] = "safety";
      doc["event"] = "ultrasonic";
      doc["distance_cm"] = d;
      String out; serializeJson(doc, out);
      webSocket.sendTXT(out);
    }
  }

  delay(20);
}
