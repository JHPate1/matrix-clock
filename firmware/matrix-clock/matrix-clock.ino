#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <time.h>
#include <math.h>
#include <driver/i2s.h>

#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <FastLED.h>
#include <SensirionI2cSht4x.h>
#include <ArduinoJson.h>

const char* WIFI_SSID = "";
const char* WIFI_PASS = "";
const char* TZ_INFO   = "EST5EDT,M3.2.0,M11.1.0";
const float LATITUDE  = 40.7128f;
const float LONGITUDE = -74.0060f;
const bool  USE_FAHRENHEIT = true;

#define PIN_R1      4
#define PIN_G1      5
#define PIN_B1      6
#define PIN_R2      7
#define PIN_G2      15
#define PIN_B2      16
#define PIN_A       17
#define PIN_B       18
#define PIN_C       8
#define PIN_D       10
#define PIN_E       11
#define PIN_CLK     41
#define PIN_LAT     40
#define PIN_OE      39

#define PIN_I2C_SDA 1
#define PIN_I2C_SCL 2
#define PIN_LED_STR 48
#define PIN_I2S_BCK 12
#define PIN_I2S_WS  13
#define PIN_SPK_DIN 14
#define PIN_MIC_SD  21

#define STRIP_LEDS  34
#define PANEL_W     64
#define PANEL_H     32

MatrixPanel_I2S_DMA* dma = nullptr;
CRGB strip[STRIP_LEDS];
SensirionI2cSht4x sht40;

bool hasSht = false;
bool wifiOk = false;

int   dispHour = 10, dispMin = 56;
float inTempF  = 72.0f, inHum  = 45.0f;
float outTempF = 58.0f, outHum = 62.0f;
int   wmoCode  = 61;

uint32_t lastSensorMs  = 0;
uint32_t lastWeatherMs = 0;
uint32_t lastDrawMs    = 0;
uint8_t  glowPhase     = 0;

struct Glyph { char c; uint8_t row[5]; };
const Glyph MINI_FONT[] = {
  {'0', {7,5,5,5,7}}, {'1', {2,6,2,2,7}}, {'2', {7,1,7,4,7}},
  {'3', {7,1,3,1,7}}, {'4', {5,5,7,1,1}}, {'5', {7,4,7,1,7}},
  {'6', {7,4,7,5,7}}, {'7', {7,1,2,2,2}}, {'8', {7,5,7,5,7}},
  {'9', {7,5,7,1,7}}, {'-', {0,0,7,0,0}}, {' ', {0,0,0,0,0}},
  {'I', {7,2,2,2,7}}, {'N', {5,7,7,5,5}}, {'O', {7,5,5,5,7}},
  {'U', {5,5,5,5,7}}, {'T', {7,2,2,2,2}}, {'%', {5,1,2,4,5}},
};

uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return dma->color565(r, g, b);
}

void drawMini(const char* s, int x, int y, uint16_t col) {
  for (; *s; s++) {
    if (*s == '*') {
      dma->drawPixel(x, y, col);
      x += 2;
      continue;
    }
    for (auto& g : MINI_FONT) {
      if (g.c == *s) {
        for (int r = 0; r < 5; r++)
          for (int b = 0; b < 3; b++)
            if (g.row[r] & (1 << (2 - b)))
              dma->drawPixel(x + b, y + r, col);
        break;
      }
    }
    x += 4;
  }
}

void drawBigDigit(int d, int x, int y, uint16_t col) {
  static const uint8_t bmp[10][7] = {
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
    {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F},
    {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E},
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},
    {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},
    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
  };
  for (int r = 0; r < 7; r++) {
    for (int c = 0; c < 5; c++) {
      if (bmp[d][r] & (1 << (4 - c))) {
        dma->drawPixel(x + c, y + r * 2,     col);
        dma->drawPixel(x + c, y + r * 2 + 1, col);
      }
    }
  }
}

void drawWeatherIcon(int code, int tick) {
  uint16_t sunCore = rgb(255, 235, 110);
  uint16_t sunGold = rgb(255, 195, 30);
  uint16_t cloudHi = rgb(235, 244, 255);
  uint16_t cloudLo = rgb(150, 180, 215);
  uint16_t rainCol = rgb(60, 175, 255);

  bool sunny  = (code <= 2);
  bool cloudy = (code >= 1);
  bool rainy  = (code >= 51 && code <= 67) || (code >= 80);

  if (sunny || code <= 67) {
    int cx = cloudy ? 51 : 49;
    int cy = cloudy ? 5  : 8;
    dma->fillCircle(cx, cy, 2, sunGold);
    dma->fillCircle(cx, cy, 1, sunCore);
    dma->drawPixel(cx, cy - 4, sunGold);
    dma->drawPixel(cx + 4, cy, sunGold);
    dma->drawPixel(cx + 3, cy - 3, sunGold);
    dma->drawPixel(cx - 3, cy - 3, sunGold);
  }
  if (cloudy) {
    dma->fillRoundRect(39, 7, 14, 4, 2, cloudHi);
    dma->fillCircle(44, 7, 2, cloudHi);
    dma->fillCircle(48, 8, 2, cloudHi);
    dma->drawFastHLine(39, 10, 14, cloudLo);
  }
  if (rainy) {
    int dy = (tick / 6) % 2;
    for (int i = 0; i < 3; i++) {
      int rx = 41 + i * 4;
      dma->drawPixel(rx, 13 + dy, rainCol);
      dma->drawPixel(rx - 1, 14 + dy, rainCol);
    }
  }
}

void drawHouseIcon(int x, int y, uint16_t col) {
  dma->drawPixel(x + 2, y, col);
  dma->drawPixel(x + 1, y + 1, col); dma->drawPixel(x + 3, y + 1, col);
  dma->drawFastVLine(x, y + 2, 3, col);
  dma->drawFastVLine(x + 4, y + 2, 3, col);
  dma->drawFastHLine(x, y + 4, 5, col);
}

void drawDropIcon(int x, int y, uint16_t col) {
  dma->drawPixel(x + 1, y, col);
  dma->fillRect(x, y + 1, 3, 3, col);
  dma->drawPixel(x + 1, y + 4, col);
}

void drawScreen(int tick) {
  dma->clearScreen();

  uint16_t tCol = rgb(95, 235, 255);
  uint16_t cCol = ((tick / 10) % 2 == 0) ? rgb(255, 210, 90) : rgb(45, 38, 18);
  drawBigDigit(dispHour / 10, 2,  2, tCol);
  drawBigDigit(dispHour % 10, 8,  2, tCol);
  dma->fillRect(15, 5, 1, 2, cCol);
  dma->fillRect(15, 10, 1, 2, cCol);
  drawBigDigit(dispMin / 10, 18, 2, tCol);
  drawBigDigit(dispMin % 10, 24, 2, tCol);

  drawWeatherIcon(wmoCode, tick);

  uint16_t divCol = rgb(35, 55, 90);
  dma->drawFastHLine(1, 17, 62, divCol);
  dma->drawFastVLine(31, 19, 12, divCol);

  char buf[16];
  drawHouseIcon(2, 19, rgb(70, 255, 145));
  drawMini("IN", 8, 19, rgb(70, 255, 145));
  snprintf(buf, sizeof(buf), "%d*", (int)roundf(inTempF));
  drawMini(buf, 19, 19, rgb(120, 255, 170));

  drawDropIcon(3, 25, rgb(65, 190, 255));
  snprintf(buf, sizeof(buf), "%d%%", (int)roundf(inHum));
  drawMini(buf, 14, 25, rgb(90, 205, 255));

  drawMini("OUT", 34, 19, rgb(255, 165, 55));
  snprintf(buf, sizeof(buf), "%d*", (int)roundf(outTempF));
  drawMini(buf, 49, 19, rgb(255, 195, 85));

  drawDropIcon(35, 25, rgb(75, 225, 235));
  snprintf(buf, sizeof(buf), "%d%%", (int)roundf(outHum));
  drawMini(buf, 45, 25, rgb(100, 235, 245));
}

void updateBackglow() {
  for (int i = 0; i < STRIP_LEDS; i++) {
    float u = (float)i / (float)(STRIP_LEDS - 1);
    uint8_t hue = 135 + (uint8_t)(u * 85.0f) + (sin8(glowPhase) >> 4);
    uint8_t val = 160 + (sin8(glowPhase + i * 7) >> 2);
    strip[i] = CHSV(hue, 235, val);
  }
  FastLED.show();
  glowPhase += 2;
}

void playBootChime() {
  i2s_config_t cfg = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate = 16000,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = 0,
    .dma_buf_count = 4,
    .dma_buf_len = 128,
    .use_apll = false,
  };
  i2s_pin_config_t pins = {
    .bck_io_num = PIN_I2S_BCK,
    .ws_io_num = PIN_I2S_WS,
    .data_out_num = PIN_SPK_DIN,
    .data_in_num = I2S_PIN_NO_CHANGE,
  };
  if (i2s_driver_install(I2S_NUM_1, &cfg, 0, nullptr) != ESP_OK) return;
  i2s_set_pin(I2S_NUM_1, &pins);

  const float notes[2] = { 523.25f, 659.25f };
  int16_t sample[2];
  size_t written = 0;
  for (int n = 0; n < 2; n++) {
    for (int i = 0; i < 1600; i++) {
      float env = 1.0f - ((float)i / 1600.0f);
      int16_t v = (int16_t)(sinf(2.0f * PI * notes[n] * i / 16000.0f) * 2800.0f * env);
      sample[0] = v; sample[1] = v;
      i2s_write(I2S_NUM_1, sample, sizeof(sample), &written, portMAX_DELAY);
    }
  }
  i2s_driver_uninstall(I2S_NUM_1);
}

void fetchWeather() {
  if (!wifiOk) return;
  HTTPClient http;
  char url[200];
  snprintf(url, sizeof(url),
    "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
    "&current=temperature_2m,relative_humidity_2m,weather_code&temperature_unit=%s",
    LATITUDE, LONGITUDE, USE_FAHRENHEIT ? "fahrenheit" : "celsius");
  http.begin(url);
  if (http.GET() == 200) {
    JsonDocument doc;
    if (!deserializeJson(doc, http.getString())) {
      outTempF = doc["current"]["temperature_2m"] | outTempF;
      outHum   = doc["current"]["relative_humidity_2m"] | outHum;
      wmoCode  = doc["current"]["weather_code"] | wmoCode;
    }
  }
  http.end();
}

void readIndoor() {
  if (hasSht) {
    float tC = 0, rh = 0;
    if (sht40.measureHighPrecision(tC, rh) == 0) {
      inTempF = USE_FAHRENHEIT ? (tC * 9.0f / 5.0f + 32.0f) : tC;
      inHum = rh;
    }
  }
  struct tm tmNow;
  if (wifiOk && getLocalTime(&tmNow, 10)) {
    dispHour = tmNow.tm_hour;
    dispMin  = tmNow.tm_min;
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);

  HUB75_I2S_CFG mx(PANEL_W, PANEL_H, 1);
  mx.gpio.r1 = PIN_R1; mx.gpio.g1 = PIN_G1; mx.gpio.b1 = PIN_B1;
  mx.gpio.r2 = PIN_R2; mx.gpio.g2 = PIN_G2; mx.gpio.b2 = PIN_B2;
  mx.gpio.a  = PIN_A;  mx.gpio.b  = PIN_B;  mx.gpio.c  = PIN_C;  mx.gpio.d = PIN_D;
  mx.gpio.e  = -1;
  mx.gpio.clk = PIN_CLK; mx.gpio.lat = PIN_LAT; mx.gpio.oe = PIN_OE;
  mx.clkphase = false;
  dma = new MatrixPanel_I2S_DMA(mx);
  dma->begin();
  dma->setBrightness8(110);

  FastLED.addLeds<WS2812B, PIN_LED_STR, GRB>(strip, STRIP_LEDS);
  FastLED.setBrightness(140);
  updateBackglow();

  sht40.begin(Wire, 0x44);
  float tC, rh;
  hasSht = (sht40.measureHighPrecision(tC, rh) == 0);

  playBootChime();

  if (strlen(WIFI_SSID) > 0) {
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 8000) delay(200);
    wifiOk = (WiFi.status() == WL_CONNECTED);
    if (wifiOk) {
      configTzTime(TZ_INFO, "pool.ntp.org", "time.nist.gov");
      fetchWeather();
    }
  }

  readIndoor();
  drawScreen(0);
}

void loop() {
  static int tick = 0;
  uint32_t now = millis();
  if (now - lastDrawMs >= 80) {
    lastDrawMs = now;
    updateBackglow();
    drawScreen(tick++);
  }
  if (now - lastSensorMs >= 5000) {
    lastSensorMs = now;
    readIndoor();
  }
  if (wifiOk && now - lastWeatherMs >= 600000) {
    lastWeatherMs = now;
    fetchWeather();
  }
}
