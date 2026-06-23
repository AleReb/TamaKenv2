#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <LittleFS.h>
#include <Arduino_GFX_Library.h>
#include <Adafruit_NeoPixel.h>
#include "driver/i2s.h"
#include "esp32-hal-psram.h"
#include <math.h>

#define TEST_VERSION "v1.3-128i80t-touch-read-first"

// =========================
// I80 GC9A01 display
// =========================
#define GFX_BL 42
#define LCD_DC 18
#define LCD_CS 2
#define LCD_WR 3
#define LCD_RD -1
#define LCD_RST 21
#define LCD_D0 10
#define LCD_D1 11
#define LCD_D2 12
#define LCD_D3 13
#define LCD_D4 14
#define LCD_D5 15
#define LCD_D6 16
#define LCD_D7 17

Arduino_DataBus *bus = new Arduino_ESP32PAR8(
  LCD_DC, LCD_CS, LCD_WR, LCD_RD,
  LCD_D0, LCD_D1, LCD_D2, LCD_D3, LCD_D4, LCD_D5, LCD_D6, LCD_D7
);
Arduino_GFX *gfx = new Arduino_GC9A01(bus, LCD_RST, 0, true);

// =========================
// I2C shared bus
// =========================
#define I2C_SDA 8
#define I2C_SCL 9

// TCA6408
#define TCA6408_INT 45
#define TCA6408_ADDR 0x20
#define TCA_REG_INPUT 0x00
#define TCA_REG_OUTPUT 0x01
#define TCA_REG_POLINV 0x02
#define TCA_REG_CONFIG 0x03

#define TCA_TOUCH_INT_BIT 0
#define TCA_IMU_INT1_BIT 1
#define TCA_IMU_INT2_BIT 2
#define TCA_BTN_UP_BIT 3
#define TCA_BTN_POWER_BIT 4
#define TCA_BTN_DOWN_BIT 5
#define TCA_USB_CHARGE_BIT 6
#define TCA_RTC_INT_BIT 7

// CST816 touch
#define TOUCH_RST 0
#define TOUCH_ADDR 0x15
#define TOUCH_CHIP_ID_REG 0xA7

// Battery ADC
#define BATTERY_ADC 1

// SD / TF card SPI
#define SD_CS 40
#define SD_SCK 41
#define SD_MOSI 47
#define SD_MISO 48

// I2S speaker output through MAX98357
#define I2S_WS 4
#define I2S_BCLK 5
#define I2S_DIN 7
#define I2S_MIC_DOUT 6
#define I2S_PORT I2S_NUM_0
#define AUDIO_SAMPLE_RATE 16000
#define RECORD_SECONDS 5
#define RECORD_MAX_SAMPLES (AUDIO_SAMPLE_RATE * RECORD_SECONDS)
#define SPEAKER_TONE_MAX_AMPLITUDE 32000
#define VOICE_PLAYBACK_GAIN 4

// Two onboard WS2812 RGB LEDs
#define RGB_PIN 46
#define RGB_COUNT 2
#define RGB_BRIGHTNESS 24
Adafruit_NeoPixel rgbLeds(RGB_COUNT, RGB_PIN, NEO_GRB + NEO_KHZ800);

// RGB565 sprites stored in LittleFS
#define SPRITE_W 120
#define SPRITE_H 130
#define SPRITE_COUNT 4
#define SPRITE_X 60
#define SPRITE_Y 52
#define TRANSPARENT_COLOR 0xF81F

// =========================
// Runtime state
// =========================
uint8_t lastTcaInput = 0xFF;
bool sdOk = false;
bool audioOk = false;
bool touchOk = false;
bool touchAwakeConfigured = false;
volatile bool tcaIrqPending = false;
bool littleFsOk = false;
bool spritesOk = false;
bool micOk = false;
bool i2sInstalled = false;
bool rgbOk = false;
uint32_t sdSpeedHz = 0;
uint32_t lastStatusMs = 0;
uint32_t frame = 0;
uint16_t lastTouchX = 0;
uint16_t lastTouchY = 0;
bool lastTouchPressed = false;
uint32_t lastTouchEventMs = 0;
uint32_t lastTouchPollMs = 0;
uint8_t lastTouchGesture = 0;
uint8_t lastTouchPoints = 0;
uint8_t lastTouchEvent = 3;
uint8_t currentSprite = 0;
uint16_t *spriteFrames[SPRITE_COUNT] = {nullptr, nullptr, nullptr, nullptr};
uint32_t lastMicMs = 0;
uint32_t micPeak = 0;
uint8_t micLevel = 0;
int16_t *recordBuffer = nullptr;
size_t recordedSamples = 0;
bool recording = false;
bool playingRecording = false;
uint32_t recordingStartedMs = 0;
uint32_t lastRgbMs = 0;
uint8_t rgbStep = 0;

enum ViewMode {
  VIEW_SPRITES,
  VIEW_STATUS,
  VIEW_MIC
};

ViewMode currentView = VIEW_STATUS;

struct Note {
  uint16_t frequency;
  uint16_t durationMs;
  uint8_t volume;
};

uint16_t colorBg;
uint16_t colorPanel;
uint16_t colorText;
uint16_t colorGreen;
uint16_t colorYellow;
uint16_t colorRed;
uint16_t colorCyan;

uint16_t rgb(uint8_t r, uint8_t g, uint8_t b)
{
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

bool tcaWriteReg(uint8_t reg, uint8_t value)
{
  Wire.beginTransmission(TCA6408_ADDR);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool tcaReadReg(uint8_t reg, uint8_t *value)
{
  Wire.beginTransmission(TCA6408_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }
  if (Wire.requestFrom(TCA6408_ADDR, (uint8_t)1) != 1) {
    return false;
  }
  *value = Wire.read();
  return true;
}

bool isTcaLow(uint8_t input, uint8_t bit)
{
  return (input & (1 << bit)) == 0;
}

void IRAM_ATTR handleTcaInterrupt()
{
  // Do not use Wire in the ISR. Preserve the short interrupt so the main loop
  // can read the CST816 even if reading TCA6408 clears its INT output first.
  tcaIrqPending = true;
}

bool readReg(uint8_t addr, uint8_t reg, uint8_t *value)
{
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }
  if (Wire.requestFrom(addr, (uint8_t)1) != 1) {
    return false;
  }
  *value = Wire.read();
  return true;
}

bool writeReg(uint8_t addr, uint8_t reg, uint8_t value)
{
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool readRegs(uint8_t addr, uint8_t reg, uint8_t *buffer, uint8_t length)
{
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }
  if (Wire.requestFrom(addr, length) != length) {
    return false;
  }
  for (uint8_t i = 0; i < length; i++) {
    buffer[i] = Wire.read();
  }
  return true;
}

bool i2cPresent(uint8_t addr)
{
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

float readBatteryVoltage()
{
  uint16_t raw = analogRead(BATTERY_ADC);
  return ((float)raw / 4095.0f) * 3.3f * 2.0f;
}

void drawStaticUi()
{
  gfx->fillScreen(colorBg);
  gfx->fillRoundRect(14, 10, 212, 36, 8, colorPanel);
  gfx->setTextColor(colorText, colorPanel);
  gfx->setTextSize(2);
  gfx->setCursor(28, 22);
  gfx->print("128I80T TEST");

  gfx->setTextSize(1);
  gfx->setTextColor(colorText, colorBg);
  gfx->setCursor(28, 58);
  gfx->print(TEST_VERSION);
}

void clearLine(int16_t y)
{
  gfx->fillRect(24, y - 2, 192, 12, colorBg);
}

void drawTouchStatus()
{
  clearLine(208);
  gfx->setTextSize(1);
  // Keep the complete line inside the visible area of the round display.
  gfx->setCursor(48, 208);
  gfx->setTextColor(lastTouchPressed ? colorGreen : colorText, colorBg);
  gfx->print(lastTouchPressed ? "T:P " : "T:R ");
  gfx->print("X");
  gfx->print(lastTouchX);
  gfx->print(" Y");
  gfx->print(lastTouchY);
}

void drawSpriteScreen()
{
  gfx->fillScreen(colorBg);
  gfx->setTextSize(2);
  gfx->setTextColor(colorCyan, colorBg);
  gfx->setCursor(45, 15);
  gfx->print("TAMAKEN ");
  gfx->print(currentSprite + 1);
  gfx->print("/");
  gfx->print(SPRITE_COUNT);

  if (spritesOk && spriteFrames[currentSprite] != nullptr) {
    gfx->draw16bitRGBBitmap(
      SPRITE_X, SPRITE_Y, spriteFrames[currentSprite], SPRITE_W, SPRITE_H
    );
  } else {
    gfx->setTextSize(1);
    gfx->setTextColor(colorRed, colorBg);
    gfx->setCursor(58, 112);
    gfx->print("SPRITES NOT LOADED");
  }

  gfx->setTextSize(1);
  gfx->setTextColor(colorYellow, colorBg);
  gfx->setCursor(38, 190);
  gfx->print("P3 PREV  P4 VIEW  P5 NEXT");
  drawTouchStatus();
}

void drawMicScreen()
{
  gfx->fillScreen(colorBg);
  gfx->setTextSize(2);
  gfx->setTextColor(colorCyan, colorBg);
  gfx->setCursor(42, 18);
  gfx->print("MIC ICS43434");

  gfx->setTextSize(1);
  gfx->setTextColor(micOk ? colorGreen : colorRed, colorBg);
  gfx->setCursor(55, 52);
  gfx->print(micOk ? "LISTENING GPIO6" : "MIC INIT FAILED");

  gfx->drawRect(35, 92, 170, 24, colorText);
  gfx->setTextColor(colorYellow, colorBg);
  gfx->setCursor(42, 128);
  gfx->print("P3 GRABAR / DETENER");
  gfx->setCursor(42, 144);
  gfx->print("P5 REPRODUCIR");
  gfx->setCursor(42, 185);
  gfx->print("P4 VOLVER");
}

void updateMicScreen()
{
  int16_t width = map(micLevel, 0, 100, 0, 166);
  uint16_t meterColor = micLevel > 80 ? colorRed :
    (micLevel > 45 ? colorYellow : colorGreen);

  gfx->fillRect(37, 94, 166, 20, colorPanel);
  if (width > 0) {
    gfx->fillRect(37, 94, width, 20, meterColor);
  }

  gfx->fillRect(35, 160, 170, 12, colorBg);
  gfx->setTextSize(1);
  gfx->setTextColor(recording ? colorRed :
    (playingRecording ? colorCyan : colorText), colorBg);
  gfx->setCursor(35, 160);
  if (recording) {
    gfx->print("GRABANDO ");
    gfx->print((millis() - recordingStartedMs) / 1000.0f, 1);
    gfx->print("s");
  } else if (playingRecording) {
    gfx->print("REPRODUCIENDO...");
  } else if (recordedSamples > 0) {
    gfx->print("LISTO ");
    gfx->print((float)recordedSamples / AUDIO_SAMPLE_RATE, 1);
    gfx->print("s  NIVEL ");
    gfx->print(micLevel);
    gfx->print("%");
  } else {
    gfx->print("SIN GRABACION  NIVEL ");
    gfx->print(micLevel);
    gfx->print("%");
  }
}

void drawStatus(uint8_t input, uint16_t touchX, uint16_t touchY, bool touchPressed)
{
  gfx->setTextSize(1);

  clearLine(76);
  gfx->setCursor(28, 76);
  gfx->setTextColor(sdOk ? colorGreen : colorRed, colorBg);
  gfx->print("SD: ");
  gfx->print(sdOk ? "OK" : "FAIL");
  if (sdOk) {
    gfx->print(" ");
    gfx->print(sdSpeedHz / 1000000);
    gfx->print("MHz");
  }

  gfx->setCursor(116, 76);
  gfx->setTextColor(audioOk ? colorGreen : colorRed, colorBg);
  gfx->print("I2S: ");
  gfx->print(audioOk ? "OK" : "FAIL");

  clearLine(94);
  gfx->setCursor(28, 94);
  gfx->setTextColor(touchOk ? colorGreen : colorRed, colorBg);
  gfx->print("CST816: ");
  gfx->print(touchOk ? "OK" : "FAIL");
  gfx->setCursor(132, 94);
  gfx->setTextColor(rgbOk ? colorGreen : colorRed, colorBg);
  gfx->print("RGB: ");
  gfx->print(rgbOk ? "OK" : "FAIL");

  clearLine(116);
  gfx->setCursor(28, 116);
  gfx->setTextColor(colorCyan, colorBg);
  gfx->print("UP P3: ");
  gfx->print(isTcaLow(input, TCA_BTN_UP_BIT) ? "LOW" : "HIGH");

  clearLine(132);
  gfx->setCursor(28, 132);
  gfx->print("PW P4: ");
  gfx->print(isTcaLow(input, TCA_BTN_POWER_BIT) ? "LOW" : "HIGH");

  clearLine(148);
  gfx->setCursor(28, 148);
  gfx->print("DN P5: ");
  gfx->print(isTcaLow(input, TCA_BTN_DOWN_BIT) ? "LOW" : "HIGH");

  clearLine(170);
  gfx->setCursor(28, 170);
  gfx->setTextColor(colorYellow, colorBg);
  gfx->print("BAT: ");
  gfx->print(readBatteryVoltage(), 2);
  gfx->print("V");

  clearLine(188);
  gfx->setCursor(28, 188);
  gfx->print("USB/CHG P6: ");
  gfx->print(isTcaLow(input, TCA_USB_CHARGE_BIT) ? "LOW" : "HIGH");

  lastTouchX = touchX;
  lastTouchY = touchY;
  lastTouchPressed = touchPressed;
  drawTouchStatus();
}

bool setupTca6408()
{
  bool ok = true;
  ok = ok && tcaWriteReg(TCA_REG_POLINV, 0x00);
  ok = ok && tcaWriteReg(TCA_REG_CONFIG, 0xFF);
  ok = ok && tcaReadReg(TCA_REG_INPUT, &lastTcaInput);
  return ok;
}

bool setupTouch()
{
  pinMode(TOUCH_RST, OUTPUT);
  digitalWrite(TOUCH_RST, LOW);
  delay(10);
  digitalWrite(TOUCH_RST, HIGH);
  delay(60);

  bool respondsAtBoot = i2cPresent(TOUCH_ADDR);

  uint8_t chipId = 0;
  if (respondsAtBoot && readReg(TOUCH_ADDR, TOUCH_CHIP_ID_REG, &chipId)) {
    Serial.print("Touch chip id: 0x");
    Serial.println(chipId, HEX);
  } else {
    Serial.println(
      "Touch does not answer at boot; event-triggered CST816 mode enabled"
    );
  }

  // CST816 can enter automatic sleep and then stop reporting coordinates.
  // 0xFE = DisAutoSleep, 0xFF keeps coordinate reporting active.
  if (respondsAtBoot) {
    touchAwakeConfigured = writeReg(TOUCH_ADDR, 0xFE, 0xFF);
    Serial.print("Touch auto-sleep disabled: ");
    Serial.println(touchAwakeConfigured ? "YES" : "NO");
  }

  // Some CST816S revisions only acknowledge I2C briefly after a touch event.
  // A missing boot-time ACK must not disable touch handling permanently.
  return true;
}

bool readTouch(
  uint16_t *x,
  uint16_t *y,
  bool *pressed,
  uint8_t *gesture,
  uint8_t *points,
  uint8_t *event
)
{
  uint8_t data[6] = {0};
  if (!readRegs(TOUCH_ADDR, 0x01, data, sizeof(data))) {
    return false;
  }

  if (!touchAwakeConfigured) {
    touchAwakeConfigured = writeReg(TOUCH_ADDR, 0xFE, 0xFF);
  }

  *gesture = data[0];
  *points = data[1] & 0x0F;
  *event = (data[2] >> 6) & 0x03;
  uint16_t rawX = ((uint16_t)(data[2] & 0x0F) << 8) | data[3];
  uint16_t rawY = ((uint16_t)(data[4] & 0x0F) << 8) | data[5];

  // The vendor sample mirrors X because of the panel mounting orientation.
  *x = rawX <= 255 ? 255 - rawX : rawX;
  *y = rawY;
  *pressed = *points > 0 && *x < 240 && *y < 240;

  return true;
}

bool setupSd()
{
  pinMode(SD_CS, INPUT_PULLUP);
  delay(10);
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  delay(10);

  const uint32_t speeds[] = {
    80000000,
    40000000,
    20000000,
    10000000,
    1000000
  };

  for (uint8_t i = 0; i < sizeof(speeds) / sizeof(speeds[0]); i++) {
    Serial.print("Trying SD at ");
    Serial.print(speeds[i] / 1000000);
    Serial.println(" MHz");

    SD.end();
    delay(20);

    if (SD.begin(SD_CS, SPI, speeds[i])) {
      sdSpeedHz = speeds[i];
      Serial.print("SD card size MB: ");
      Serial.println((uint32_t)(SD.cardSize() / (1024ULL * 1024ULL)));

      File file = SD.open("/tamaken_test.txt", FILE_WRITE);
      if (file) {
        file.println("TamaKen ESP32S3-128I80T SD test");
        file.close();
        Serial.println("SD write test: OK");
      } else {
        Serial.println("SD write test: FAIL");
      }

      return true;
    }
  }

  Serial.println("SD mount failed at all tested speeds");
  return false;
}

bool loadSprite(uint8_t index)
{
  char path[24];
  snprintf(path, sizeof(path), "/cat/cat%02u.raw", index);
  File file = LittleFS.open(path, "r");
  const size_t expectedBytes = (size_t)SPRITE_W * SPRITE_H * sizeof(uint16_t);

  if (!file) {
    Serial.print("Sprite missing: ");
    Serial.println(path);
    return false;
  }
  if (file.size() != expectedBytes) {
    Serial.print("Sprite invalid size: ");
    Serial.println(path);
    file.close();
    return false;
  }

  spriteFrames[index] = (uint16_t *)malloc(expectedBytes);
  if (spriteFrames[index] == nullptr) {
    Serial.print("Sprite RAM allocation failed: ");
    Serial.println(path);
    file.close();
    return false;
  }

  size_t bytesRead = file.read((uint8_t *)spriteFrames[index], expectedBytes);
  file.close();
  if (bytesRead != expectedBytes) {
    free(spriteFrames[index]);
    spriteFrames[index] = nullptr;
    Serial.print("Sprite incomplete read: ");
    Serial.println(path);
    return false;
  }

  for (size_t pixel = 0; pixel < (size_t)SPRITE_W * SPRITE_H; pixel++) {
    if (spriteFrames[index][pixel] == TRANSPARENT_COLOR) {
      spriteFrames[index][pixel] = colorBg;
    }
  }

  Serial.print("Sprite loaded to RAM: ");
  Serial.println(path);
  return true;
}

bool setupSprites()
{
  littleFsOk = LittleFS.begin(false);
  if (!littleFsOk) {
    Serial.println("LittleFS: FAIL - upload the sketch data folder");
    return false;
  }

  Serial.println("LittleFS: OK");
  bool allLoaded = true;
  for (uint8_t i = 0; i < SPRITE_COUNT; i++) {
    if (!loadSprite(i)) {
      allLoaded = false;
    }
  }
  return allLoaded;
}

void setRgbColor(uint8_t red, uint8_t green, uint8_t blue)
{
  for (uint8_t i = 0; i < RGB_COUNT; i++) {
    rgbLeds.setPixelColor(i, rgbLeds.Color(red, green, blue));
  }
  rgbLeds.show();
}

bool setupRgb()
{
  rgbLeds.begin();
  rgbLeds.setBrightness(RGB_BRIGHTNESS);
  rgbLeds.clear();
  rgbLeds.show();

  rgbLeds.setPixelColor(0, rgbLeds.Color(255, 0, 0));
  rgbLeds.setPixelColor(1, rgbLeds.Color(0, 255, 0));
  rgbLeds.show();
  Serial.println("WS2812 RGB: 2 LEDs on GPIO46");
  return true;
}

void updateRgb(uint32_t now)
{
  if (!rgbOk || recording || playingRecording || now - lastRgbMs < 650) {
    return;
  }

  static const uint8_t colors[][3] = {
    {255, 0, 0},
    {0, 255, 0},
    {0, 0, 255},
    {0, 255, 255},
    {255, 0, 255},
    {255, 180, 0}
  };
  const uint8_t colorCount = sizeof(colors) / sizeof(colors[0]);
  uint8_t secondStep = (rgbStep + 3) % colorCount;

  rgbLeds.setPixelColor(
    0, rgbLeds.Color(colors[rgbStep][0], colors[rgbStep][1], colors[rgbStep][2])
  );
  rgbLeds.setPixelColor(
    1, rgbLeds.Color(
      colors[secondStep][0], colors[secondStep][1], colors[secondStep][2]
    )
  );
  rgbLeds.show();

  rgbStep = (rgbStep + 1) % colorCount;
  lastRgbMs = now;
}

void stopI2s()
{
  if (i2sInstalled) {
    i2s_driver_uninstall(I2S_PORT);
    i2sInstalled = false;
    delay(20);
  }
}

bool setupSpeaker()
{
  stopI2s();

  i2s_config_t config = {};
  config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  config.sample_rate = 16000;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  config.communication_format = I2S_COMM_FORMAT_I2S;
  config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  config.dma_buf_count = 4;
  config.dma_buf_len = 128;
  config.use_apll = false;
  config.tx_desc_auto_clear = true;
  config.fixed_mclk = 0;

  i2s_pin_config_t pins = {};
  pins.bck_io_num = I2S_BCLK;
  pins.ws_io_num = I2S_WS;
  pins.data_out_num = I2S_DIN;
  pins.data_in_num = I2S_PIN_NO_CHANGE;

  if (i2s_driver_install(I2S_PORT, &config, 0, nullptr) != ESP_OK) {
    return false;
  }
  i2sInstalled = true;
  if (i2s_set_pin(I2S_PORT, &pins) != ESP_OK) {
    stopI2s();
    return false;
  }
  i2s_zero_dma_buffer(I2S_PORT);
  return true;
}

bool setupMicrophone()
{
  stopI2s();

  i2s_config_t config = {};
  config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX);
  config.sample_rate = 16000;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  // Capture both slots because the board may strap the ICS43434 L/R pin either way.
  config.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  config.communication_format = I2S_COMM_FORMAT_I2S;
  config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  config.dma_buf_count = 4;
  config.dma_buf_len = 128;
  config.use_apll = false;
  config.tx_desc_auto_clear = false;
  config.fixed_mclk = 0;

  i2s_pin_config_t pins = {};
  pins.bck_io_num = I2S_BCLK;
  pins.ws_io_num = I2S_WS;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num = I2S_MIC_DOUT;

  if (i2s_driver_install(I2S_PORT, &config, 0, nullptr) != ESP_OK) {
    return false;
  }
  i2sInstalled = true;
  if (i2s_set_pin(I2S_PORT, &pins) != ESP_OK) {
    stopI2s();
    return false;
  }

  int32_t discard[64];
  size_t bytesRead = 0;
  i2s_read(I2S_PORT, discard, sizeof(discard), &bytesRead, pdMS_TO_TICKS(50));
  return true;
}

bool allocateRecordBuffer()
{
  if (recordBuffer != nullptr) {
    return true;
  }

  size_t bytes = (size_t)RECORD_MAX_SAMPLES * sizeof(int16_t);
  if (psramFound()) {
    recordBuffer = (int16_t *)ps_malloc(bytes);
  }
  if (recordBuffer == nullptr) {
    recordBuffer = (int16_t *)malloc(bytes);
  }

  Serial.print("Voice record buffer: ");
  if (recordBuffer != nullptr) {
    Serial.print(bytes);
    Serial.println(" bytes OK");
    return true;
  }

  Serial.println("allocation FAILED");
  return false;
}

bool readMicrophoneBlock(bool saveRecording)
{
  int32_t samples[128];
  size_t bytesRead = 0;
  esp_err_t result = i2s_read(
    I2S_PORT, samples, sizeof(samples), &bytesRead, pdMS_TO_TICKS(20)
  );
  if (result != ESP_OK || bytesRead == 0) {
    return false;
  }

  size_t sampleCount = bytesRead / sizeof(samples[0]);
  if (sampleCount < 2) {
    return false;
  }

  uint64_t channelEnergy[2] = {0, 0};
  for (size_t i = 0; i < sampleCount; i++) {
    int32_t sample = samples[i] >> 8;
    channelEnergy[i & 1] += sample < 0 ? (uint32_t)(-sample) : (uint32_t)sample;
  }
  uint8_t activeChannel = channelEnergy[1] > channelEnergy[0] ? 1 : 0;

  uint64_t sum = 0;
  uint32_t peak = 0;
  size_t activeSamples = 0;
  for (size_t i = activeChannel; i < sampleCount; i += 2) {
    int32_t sample = samples[i] >> 8;
    uint32_t magnitude = sample < 0 ? (uint32_t)(-sample) : (uint32_t)sample;
    sum += magnitude;
    activeSamples++;
    if (magnitude > peak) {
      peak = magnitude;
    }

    if (saveRecording && recordBuffer != nullptr &&
        recordedSamples < RECORD_MAX_SAMPLES) {
      int32_t pcm = sample >> 7;
      pcm = constrain(pcm, -32768, 32767);
      recordBuffer[recordedSamples++] = (int16_t)pcm;
    }
  }

  uint32_t average = activeSamples > 0 ? sum / activeSamples : 0;
  micPeak = peak;
  micLevel = constrain(map(average, 100, 90000, 0, 100), 0, 100);
  return true;
}

void startRecording()
{
  if (!micOk || !allocateRecordBuffer()) {
    Serial.println("Cannot start recording");
    return;
  }

  recordedSamples = 0;
  recording = true;
  recordingStartedMs = millis();
  setRgbColor(255, 0, 0);
  Serial.println("Voice recording START");
  updateMicScreen();
}

void stopRecording()
{
  if (!recording) {
    return;
  }

  recording = false;
  Serial.print("Voice recording STOP samples=");
  Serial.print(recordedSamples);
  Serial.print(" duration=");
  Serial.print((float)recordedSamples / AUDIO_SAMPLE_RATE, 2);
  Serial.println("s");
  updateMicScreen();
}

void playRecording()
{
  if (recordBuffer == nullptr || recordedSamples == 0) {
    Serial.println("No voice recording to play");
    return;
  }

  stopRecording();
  playingRecording = true;
  micOk = false;
  setRgbColor(0, 180, 255);
  audioOk = setupSpeaker();
  Serial.print("Voice playback: ");
  Serial.println(audioOk ? "START" : "speaker init FAILED");
  updateMicScreen();

  if (audioOk) {
    size_t offset = 0;
    while (offset < recordedSamples) {
      int16_t amplified[256];
      size_t count = min((size_t)256, recordedSamples - offset);
      for (size_t i = 0; i < count; i++) {
        int32_t sample = (int32_t)recordBuffer[offset + i] * VOICE_PLAYBACK_GAIN;
        amplified[i] = (int16_t)constrain(sample, -32768, 32767);
      }

      size_t written = 0;
      if (i2s_write(
          I2S_PORT,
          amplified,
          count * sizeof(int16_t),
          &written,
          portMAX_DELAY
        ) != ESP_OK) {
        Serial.println("Voice playback write FAILED");
        break;
      }
      offset += written / sizeof(int16_t);
    }
    i2s_zero_dma_buffer(I2S_PORT);
  }

  playingRecording = false;
  micOk = setupMicrophone();
  lastRgbMs = 0;
  Serial.print("Voice playback END, microphone restored: ");
  Serial.println(micOk ? "OK" : "FAIL");
  drawMicScreen();
  updateMicScreen();
}

void showView(ViewMode view)
{
  if (currentView == VIEW_MIC && view != VIEW_MIC) {
    stopRecording();
    audioOk = setupSpeaker();
    Serial.print("I2S speaker restored: ");
    Serial.println(audioOk ? "OK" : "FAIL");
  }

  currentView = view;
  if (currentView == VIEW_MIC) {
    micOk = setupMicrophone();
    micPeak = 0;
    micLevel = 0;
    allocateRecordBuffer();
    Serial.print("ICS43434 microphone: ");
    Serial.println(micOk ? "OK" : "FAIL");
    drawMicScreen();
    updateMicScreen();
  } else if (currentView == VIEW_SPRITES && spritesOk) {
    drawSpriteScreen();
  } else {
    currentView = VIEW_STATUS;
    drawStaticUi();
    drawStatus(lastTcaInput, lastTouchX, lastTouchY, lastTouchPressed);
  }
}

void playTone(uint16_t freq, uint16_t durationMs, uint8_t volume = 90)
{
  if (!audioOk || freq == 0 || durationMs == 0) {
    return;
  }

  const uint16_t sampleRate = 16000;
  const uint16_t chunk = 128;
  int16_t samples[chunk];
  uint32_t totalSamples = ((uint32_t)sampleRate * durationMs) / 1000;
  uint32_t generated = 0;
  float phase = 0.0f;
  float phaseStep = 2.0f * PI * (float)freq / sampleRate;
  float amplitude =
    (SPEAKER_TONE_MAX_AMPLITUDE / 100.0f) * constrain(volume, 0, 100);

  while (totalSamples > 0) {
    uint16_t count = totalSamples > chunk ? chunk : totalSamples;
    for (uint16_t i = 0; i < count; i++) {
      float progress = (float)(generated + i) /
        max(1.0f, ((float)sampleRate * durationMs / 1000.0f) - 1.0f);
      float envelope = 1.0f;
      if (progress < 0.12f) {
        envelope = progress / 0.12f;
      } else if (progress > 0.72f) {
        envelope = (1.0f - progress) / 0.28f;
      }
      samples[i] = (int16_t)(sinf(phase) * amplitude * max(0.0f, envelope));
      phase += phaseStep;
      if (phase >= 2.0f * PI) {
        phase -= 2.0f * PI;
      }
    }
    size_t written = 0;
    i2s_write(I2S_PORT, samples, count * sizeof(int16_t), &written, portMAX_DELAY);
    generated += count;
    totalSamples -= count;
  }
  i2s_zero_dma_buffer(I2S_PORT);
}

void playMelody(const Note *notes, uint8_t count)
{
  for (uint8_t i = 0; i < count; i++) {
    playTone(notes[i].frequency, notes[i].durationMs, notes[i].volume);
    delay(18);
  }
}

void playPreviousSound()
{
  const Note notes[] = {{784, 70, 60}, {587, 110, 72}};
  playMelody(notes, sizeof(notes) / sizeof(notes[0]));
}

void playSelectSound()
{
  const Note notes[] = {{523, 65, 58}, {659, 65, 64}, {784, 130, 72}};
  playMelody(notes, sizeof(notes) / sizeof(notes[0]));
}

void playNextSound()
{
  const Note notes[] = {{587, 70, 60}, {784, 110, 72}};
  playMelody(notes, sizeof(notes) / sizeof(notes[0]));
}

void printTcaBits(uint8_t input)
{
  for (int bit = 7; bit >= 0; bit--) {
    Serial.print((input & (1 << bit)) ? '1' : '0');
  }
}

void setup()
{
  Serial.begin(115200);
  delay(1200);

  Serial.println();
  Serial.println("Starting ESP32S3-128I80T full hardware test");
  Serial.print("Version: ");
  Serial.println(TEST_VERSION);

  colorBg = rgb(5, 8, 20);
  colorPanel = rgb(20, 35, 70);
  colorText = rgb(245, 248, 255);
  colorGreen = rgb(60, 240, 120);
  colorYellow = rgb(255, 220, 70);
  colorRed = rgb(255, 60, 75);
  colorCyan = rgb(0, 220, 255);

  pinMode(GFX_BL, OUTPUT);
  digitalWrite(GFX_BL, HIGH);

  gfx->begin();
  gfx->fillScreen(colorBg);
  gfx->setTextColor(colorText, colorBg);
  gfx->setTextSize(2);
  gfx->setCursor(32, 104);
  gfx->print("Display OK");
  Serial.println("Display: initialized");

  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(100000);
  pinMode(TCA6408_INT, INPUT_PULLUP);
  attachInterrupt(
    digitalPinToInterrupt(TCA6408_INT),
    handleTcaInterrupt,
    FALLING
  );

  bool tcaOk = setupTca6408();
  Serial.print("TCA6408: ");
  Serial.println(tcaOk ? "OK" : "FAIL");

  touchOk = setupTouch();
  Serial.print("CST816 touch: ");
  Serial.println(touchOk ? "OK" : "FAIL");

  analogReadResolution(12);

  rgbOk = setupRgb();

  sdOk = setupSd();
  Serial.print("SD: ");
  Serial.println(sdOk ? "OK" : "FAIL");

  audioOk = setupSpeaker();
  Serial.print("I2S speaker: ");
  Serial.println(audioOk ? "OK" : "FAIL");
  playSelectSound();

  spritesOk = setupSprites();
  Serial.print("Sprites: ");
  Serial.println(spritesOk ? "OK" : "FAIL");
  showView(spritesOk ? VIEW_SPRITES : VIEW_STATUS);
}

void loop()
{
  // CST816S may expose its I2C report only briefly after IRQ. Read it before
  // accessing TCA6408, because reading the expander can clear the shared IRQ.
  bool sharedIrqPending = tcaIrqPending;
  tcaIrqPending = false;
  bool earlyTouchRead = false;
  uint16_t touchX = 0;
  uint16_t touchY = 0;
  bool touchPressed = false;
  uint8_t touchGesture = 0;
  uint8_t touchPoints = 0;
  uint8_t touchEvent = 3;

  if (touchOk && sharedIrqPending) {
    earlyTouchRead = readTouch(
      &touchX,
      &touchY,
      &touchPressed,
      &touchGesture,
      &touchPoints,
      &touchEvent
    );
  }

  bool touchP0Event = false;
  uint8_t input = 0xFF;
  if (tcaReadReg(TCA_REG_INPUT, &input)) {
    // GPIO45 is shared by every TCA6408 input. Only P0 belongs to touch.
    // Capture P0 before updating lastTcaInput; P3/P4/P5 are only buttons.
    touchP0Event =
      isTcaLow(input, TCA_TOUCH_INT_BIT) ||
      ((input ^ lastTcaInput) & (1 << TCA_TOUCH_INT_BIT));

    if (input != lastTcaInput) {
      uint8_t changed = input ^ lastTcaInput;

      Serial.print("TCA input=");
      printTcaBits(input);
      Serial.print(" changed=");
      printTcaBits(changed);
      Serial.println();

      if (changed & (1 << TCA_BTN_UP_BIT)) {
        Serial.println(isTcaLow(input, TCA_BTN_UP_BIT) ? "UP pressed" : "UP released");
        if (isTcaLow(input, TCA_BTN_UP_BIT)) {
          if (currentView == VIEW_MIC) {
            if (recording) {
              stopRecording();
            } else {
              startRecording();
            }
          } else {
            currentSprite = (currentSprite + SPRITE_COUNT - 1) % SPRITE_COUNT;
            playPreviousSound();
            if (spritesOk) {
              currentView = VIEW_SPRITES;
              drawSpriteScreen();
            }
          }
        }
      }
      if (changed & (1 << TCA_BTN_POWER_BIT)) {
        Serial.println(isTcaLow(input, TCA_BTN_POWER_BIT) ? "POWER/MIDDLE pressed" : "POWER/MIDDLE released");
        if (isTcaLow(input, TCA_BTN_POWER_BIT)) {
          if (currentView == VIEW_SPRITES) {
            playSelectSound();
            showView(VIEW_STATUS);
          } else if (currentView == VIEW_STATUS) {
            playSelectSound();
            showView(VIEW_MIC);
          } else {
            showView(spritesOk ? VIEW_SPRITES : VIEW_STATUS);
            playSelectSound();
          }
        }
      }
      if (changed & (1 << TCA_BTN_DOWN_BIT)) {
        Serial.println(isTcaLow(input, TCA_BTN_DOWN_BIT) ? "DOWN pressed" : "DOWN released");
        if (isTcaLow(input, TCA_BTN_DOWN_BIT)) {
          if (currentView == VIEW_MIC) {
            playRecording();
          } else {
            currentSprite = (currentSprite + 1) % SPRITE_COUNT;
            playNextSound();
            if (spritesOk) {
              currentView = VIEW_SPRITES;
              drawSpriteScreen();
            }
          }
        }
      }

      lastTcaInput = input;
    }
  }

  uint32_t now = millis();
  bool touchInterrupt =
    touchP0Event ||
    isTcaLow(lastTcaInput, TCA_TOUCH_INT_BIT);
  if (touchOk &&
      (earlyTouchRead || touchInterrupt || now - lastTouchPollMs >= 20)) {
    lastTouchPollMs = now;
    bool touchReadOk = earlyTouchRead;
    if (!touchReadOk) {
      touchReadOk = readTouch(
        &touchX,
        &touchY,
        &touchPressed,
        &touchGesture,
        &touchPoints,
        &touchEvent
      );
    }

    if (touchReadOk) {
      bool validCoordinate = touchX < 240 && touchY < 240;
      bool coordinateMoved =
        validCoordinate &&
        (abs((int)touchX - (int)lastTouchX) >= 2 ||
        abs((int)touchY - (int)lastTouchY) >= 2);

      // Some CST816 variants report valid coordinates while the finger-count
      // nibble remains zero. Accept the TCA interrupt or a DOWN/CONTACT event
      // with a changed coordinate as a fallback.
      if (!touchPressed && validCoordinate) {
        touchPressed =
          touchInterrupt ||
          (touchEvent != 1 && coordinateMoved);
      }

      bool coordinateChanged =
        touchPressed &&
        (!lastTouchPressed ||
        coordinateMoved);
      bool stateChanged = touchPressed != lastTouchPressed;

      if (touchPressed) {
        lastTouchX = touchX;
        lastTouchY = touchY;
        lastTouchEventMs = now;
      }
      lastTouchPressed = touchPressed;
      lastTouchGesture = touchGesture;
      lastTouchPoints = touchPoints;
      lastTouchEvent = touchEvent;

      if (coordinateChanged || stateChanged || touchP0Event || earlyTouchRead) {
        Serial.print("Touch ");
        Serial.print(touchPressed ? "PRESSED" : "RELEASED");
        Serial.print(" points=");
        Serial.print(lastTouchPoints);
        Serial.print(" X=");
        Serial.print(lastTouchX);
        Serial.print(" Y=");
        Serial.print(lastTouchY);
        Serial.print(" gesture=0x");
        Serial.print(lastTouchGesture, HEX);
        Serial.print(" event=");
        Serial.print(lastTouchEvent);
        Serial.print(" TCA_P0=");
        Serial.println(touchInterrupt ? "LOW" : "HIGH");
        drawTouchStatus();
      }
    } else if (touchP0Event) {
      Serial.println(
        "Touch P0 detected, but CST816 report 0x01..0x06 did not answer"
      );
    }
  }

  updateRgb(now);

  if (currentView == VIEW_MIC && micOk) {
    bool updateMeter = now - lastMicMs >= 100;
    bool blockRead = false;

    if (recording) {
      blockRead = readMicrophoneBlock(true);
    } else if (updateMeter) {
      blockRead = readMicrophoneBlock(false);
    }

    if (blockRead && updateMeter) {
      lastMicMs = now;
      Serial.print("MIC level=");
      Serial.print(micLevel);
      Serial.print("% peak=");
      Serial.print(micPeak);
      if (recording) {
        Serial.print(" recording_samples=");
        Serial.print(recordedSamples);
      }
      Serial.println();
      updateMicScreen();
    }
  }

  if (recording && recordedSamples >= RECORD_MAX_SAMPLES) {
    Serial.println("Maximum recording duration reached");
    stopRecording();
  }

  if (lastTouchPressed && now - lastTouchEventMs >= 250) {
    lastTouchPressed = false;
    Serial.print("Touch RELEASED X=");
    Serial.print(lastTouchX);
    Serial.print(" Y=");
    Serial.println(lastTouchY);
    drawTouchStatus();
  }

  if (currentView == VIEW_STATUS && now - lastStatusMs >= 500) {
    lastStatusMs = now;
    frame++;
    drawStatus(lastTcaInput, lastTouchX, lastTouchY, lastTouchPressed);
  }
}
