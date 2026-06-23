#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

// ESP32 MiniSystem + 1.28 inch GC9A01 pins, inferred from vendor schematic.
#define TFT_MISO -1
#define TFT_MOSI 15
#define TFT_SCLK 14
#define TFT_CS   5
#define TFT_DC   27
#define TFT_RST  33
#define TFT_BL   32

// Optional pins to validate while testing the real board.
// The seller description says battery measurement goes to ESP32 port 0
// through a divider and must be enabled by shorting a jumper pad.
#define BATTERY_ADC_PIN 0

// Side buttons shown in the vendor pinout image.
#define TEST_BUTTON_A_PIN 19
#define TEST_BUTTON_B_PIN 4

#define SCREEN_W 240
#define SCREEN_H 240

#define TEST_VERSION "v0.2-minisystem-pinout"

Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

const uint16_t COLOR_ORANGE = 0xFD20;
const uint16_t COLOR_DARKGREY = 0x7BEF;

uint32_t lastFrameMs = 0;
uint32_t lastSerialMs = 0;
uint16_t frame = 0;

float readBatteryVoltage()
{
  if (BATTERY_ADC_PIN < 0) {
    return -1.0f;
  }

  uint16_t raw = analogRead(BATTERY_ADC_PIN);

  // Conservative 2:1 divider assumption. Adjust after measuring the board.
  return ((float)raw / 4095.0f) * 3.3f * 2.0f;
}

bool readOptionalButton(int8_t pin)
{
  if (pin < 0) {
    return false;
  }

  return digitalRead(pin) == LOW;
}

void printOptionalButtonLabel(int8_t pin)
{
  if (pin < 0) {
    tft.print("n/a");
  } else {
    tft.print(readOptionalButton(pin) ? "pressed" : "released");
  }
}

void drawColorBars()
{
  const uint16_t colors[] = {
    GC9A01A_RED,
    COLOR_ORANGE,
    GC9A01A_YELLOW,
    GC9A01A_GREEN,
    GC9A01A_CYAN,
    GC9A01A_BLUE,
    GC9A01A_MAGENTA,
    GC9A01A_WHITE
  };

  const int16_t barW = SCREEN_W / 8;

  for (uint8_t i = 0; i < 8; i++) {
    tft.fillRect(i * barW, 0, barW, 48, colors[i]);
  }
}

void drawDiagnostics()
{
  float batteryVoltage = readBatteryVoltage();

  tft.fillScreen(GC9A01A_BLACK);
  drawColorBars();

  tft.drawCircle(120, 122, 92, COLOR_DARKGREY);
  tft.drawCircle(120, 122, 68, GC9A01A_BLUE);
  tft.drawCircle(120, 122, 44, GC9A01A_GREEN);
  tft.fillCircle(120, 122, 20 + (frame % 18), GC9A01A_CYAN);

  tft.setTextWrap(false);
  tft.setTextSize(2);
  tft.setTextColor(GC9A01A_WHITE, GC9A01A_BLACK);
  tft.setCursor(34, 62);
  tft.print("TamaKen GC9A01");

  tft.setTextSize(1);
  tft.setCursor(46, 176);
  tft.print(TEST_VERSION);

  tft.setCursor(58, 188);
  tft.print("Frame: ");
  tft.print(frame);

  tft.setCursor(58, 202);
  tft.print("BTN A: ");
  printOptionalButtonLabel(TEST_BUTTON_A_PIN);

  tft.setCursor(58, 216);
  tft.print("BTN B: ");
  printOptionalButtonLabel(TEST_BUTTON_B_PIN);

  tft.setCursor(58, 230);
  tft.print("BAT: ");
  if (batteryVoltage < 0.0f) {
    tft.print("n/a");
  } else {
    tft.print(batteryVoltage, 2);
    tft.print(" V");
  }
}

void setup()
{
  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("Starting ESP32 MiniSystem GC9A01 hardware test...");
  Serial.print("Test version: ");
  Serial.println(TEST_VERSION);

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  if (TEST_BUTTON_A_PIN >= 0) {
    pinMode(TEST_BUTTON_A_PIN, INPUT_PULLUP);
  }

  if (TEST_BUTTON_B_PIN >= 0) {
    pinMode(TEST_BUTTON_B_PIN, INPUT_PULLUP);
  }

  analogReadResolution(12);

  SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, TFT_CS);

  tft.begin();
  tft.setRotation(0);
  tft.setSPISpeed(40000000);

  Serial.println("Display initialized.");
  Serial.println("Backlight enabled.");

  drawDiagnostics();
}

void loop()
{
  uint32_t now = millis();

  if (now - lastFrameMs >= 1000) {
    lastFrameMs = now;
    frame++;
    drawDiagnostics();
  }

  if (now - lastSerialMs >= 2000) {
    lastSerialMs = now;

    Serial.print("Display OK: yes");
    Serial.print(" | Button A: ");
    if (TEST_BUTTON_A_PIN < 0) {
      Serial.print("n/a");
    } else {
      Serial.print(readOptionalButton(TEST_BUTTON_A_PIN) ? "pressed" : "released");
    }
    Serial.print(" | Button B: ");
    if (TEST_BUTTON_B_PIN < 0) {
      Serial.print("n/a");
    } else {
      Serial.print(readOptionalButton(TEST_BUTTON_B_PIN) ? "pressed" : "released");
    }
    Serial.print(" | Battery ADC: ");
    if (BATTERY_ADC_PIN < 0) {
      Serial.print("n/a");
    } else {
      Serial.print(analogRead(BATTERY_ADC_PIN));
    }
    Serial.print(" | Battery V approx: ");
    float batteryVoltage = readBatteryVoltage();
    if (batteryVoltage < 0.0f) {
      Serial.print("n/a");
    } else {
      Serial.print(batteryVoltage, 2);
    }
    Serial.print(" | Frame: ");
    Serial.println(frame);
  }
}
