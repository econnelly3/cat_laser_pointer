#include <WiFi.h>
#include "esp_camera.h"

// =====================
// WiFi credentials
// =====================
const char* ssid     = "Ethans iPhone 16";
const char* password = "ethansturtle";

// =====================
// XIAO ESP32S3 Sense camera pins
// (OV2640 / OV3660 / OV5640 compatible PIN MAP)
// =====================
// From Espressif / community mapping for CAMERA_MODEL_XIAO_ESP32S3
// https://github.com/espressif/arduino-esp32/blob/master/libraries/ESP32/examples/Camera/CameraWebServer/camera_pins.h
// plus Seeed docs / community threads
#define PWDN_GPIO_NUM    -1
#define RESET_GPIO_NUM   -1
#define XCLK_GPIO_NUM    10
#define SIOD_GPIO_NUM    40
#define SIOC_GPIO_NUM    39

#define Y9_GPIO_NUM      48
#define Y8_GPIO_NUM      11
#define Y7_GPIO_NUM      12
#define Y6_GPIO_NUM      14
#define Y5_GPIO_NUM      16
#define Y4_GPIO_NUM      18
#define Y3_GPIO_NUM      17
#define Y2_GPIO_NUM      15

#define VSYNC_GPIO_NUM   38
#define HREF_GPIO_NUM    47
#define PCLK_GPIO_NUM    13

// =====================
// HTTP server
// =====================
WiFiServer server(80);

void initCamera() {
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
  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn     = PWDN_GPIO_NUM;
  config.pin_reset    = RESET_GPIO_NUM;

  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;   // streaming = JPEG

  // For PSRAM boards we can use larger frame sizes and multiple frame buffers
  if (psramFound()) {
    config.frame_size   = FRAMESIZE_VGA;  // 640x480 (good compromise)
    config.jpeg_quality = 12;            // 0-63 (lower = better quality)
    config.fb_count     = 2;
    config.fb_location  = CAMERA_FB_IN_PSRAM;
    config.grab_mode    = CAMERA_GRAB_LATEST;
  } else {
    config.frame_size   = FRAMESIZE_QVGA; // 320x240
    config.jpeg_quality = 15;
    config.fb_count     = 1;
    config.fb_location  = CAMERA_FB_IN_DRAM;
    config.grab_mode    = CAMERA_GRAB_WHEN_EMPTY;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed with error 0x%x\n", err);
    while (true) {
      delay(1000);
    }
  }

  Serial.println("Camera init OK");
}

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  WiFi.setSleep(false);

  Serial.printf("Connecting to %s", ssid);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.print("WiFi connected, IP address: ");
  Serial.println(WiFi.localIP());
  Serial.println("Open this in your browser: http://");
  Serial.println(WiFi.localIP());
  Serial.println("/stream");
}

// Very simple request parser: just look for "GET /stream"
bool isStreamRequest(const String& req) {
  return req.startsWith("GET /stream ");
}

void handleClient(WiFiClient& client) {
  // Wait for request line
  String req = client.readStringUntil('\r');
  client.readStringUntil('\n'); // consume '\n'

  if (!isStreamRequest(req)) {
    // Respond with a simple info page
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: text/html");
    client.println("Connection: close");
    client.println();
    client.println("<html><body>");
    client.println("<h1>XIAO ESP32S3 Sense Camera</h1>");
    client.println("<p><a href=\"/stream\">Click here for stream</a></p>");
    client.println("</body></html>");
    return;
  }

  Serial.println("Client requested stream");

  // Send MJPEG header
  const char* boundary = "frame";
  client.println("HTTP/1.1 200 OK");
  client.println("Content-Type: multipart/x-mixed-replace; boundary=frame");
  client.println("Connection: close");
  client.println();

  while (client.connected()) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) {
      Serial.println("Camera capture failed");
      break;
    }

    client.printf("--%s\r\n", boundary);
    client.println("Content-Type: image/jpeg");
    client.printf("Content-Length: %u\r\n\r\n", fb->len);
    client.write(fb->buf, fb->len);
    client.println("\r\n");

    esp_camera_fb_return(fb);

    // Tune this delay for performance vs. CPU temp / WiFi load
    delay(30);  // ~30–35 fps target at low res
  }

  Serial.println("Client disconnected from stream");
}

void setup() {
  Serial.begin(115200);
  delay(3000);
  Serial.println("\nXIAO ESP32S3 Sense Camera Streamer");

  initCamera();
  connectWiFi();

  server.begin();
  Serial.println("HTTP server started");
}

void loop() {
  WiFiClient client = server.available();
  if (!client) {
    delay(10);
    return;
  }

  Serial.println("New client connected");
  // Simple keep-alive: give client up to ~1s to send request
  client.setTimeout(1000);
  handleClient(client);

  client.stop();
  Serial.println("Client connection closed");
}
