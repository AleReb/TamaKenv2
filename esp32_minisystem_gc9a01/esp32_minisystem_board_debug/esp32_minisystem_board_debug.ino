#include <Arduino.h>
#include <SPI.h>
#include <SD.h>

#define DEBUG_VERSION "v0.2-safe-board-debug"

// Start safe. Enable these one at a time after Serial + buttons are stable.
#define ENABLE_BACKLIGHT_BLINK 0
#define ENABLE_BATTERY_ADC    0
#define ENABLE_SD_TEST        0

// Pinout from the vendor image.
#define TFT_BL       32
#define TFT_CS        5
#define TFT_DC       27
#define TFT_RST      33
#define TFT_MOSI     15
#define TFT_SCLK     14

#define SD_CS        13
#define SD_MOSI      15
#define SD_MISO       2
#define SD_SCLK      14

#define BUTTON_A     19
#define BUTTON_B      4
#define BATTERY_ADC   0

uint32_t lastStatusMs = 0;
uint32_t lastBlinkMs = 0;
bool backlightState = false;
bool lastButtonA = HIGH;
bool lastButtonB = HIGH;

float readBatteryVoltage()
{
#if ENABLE_BATTERY_ADC
  uint16_t raw = analogRead(BATTERY_ADC);

  // Seller text says battery reaches ESP32 port 0 through a resistor divider.
  // Divider ratio is not specified in the shared material.
  return ((float)raw / 4095.0f) * 3.3f * 2.0f;
#else
  return -1.0f;
#endif
}

void printPinState(const char *label, uint8_t pin)
{
  Serial.print(label);
  Serial.print(" GPIO");
  Serial.print(pin);
  Serial.print("=");
  Serial.print(digitalRead(pin) == HIGH ? "HIGH" : "LOW");
  Serial.print(" ");
}

void testSdCard()
{
#if ENABLE_SD_TEST
  Serial.println("Testing microSD on SPI SCLK=14 MISO=2 MOSI=15 CS=13...");

  pinMode(TFT_CS, OUTPUT);
  digitalWrite(TFT_CS, HIGH);

  SPI.begin(SD_SCLK, SD_MISO, SD_MOSI, SD_CS);

  if (!SD.begin(SD_CS, SPI, 1000000)) {
    Serial.println("microSD: not detected or init failed");
    return;
  }

  uint8_t cardType = SD.cardType();
  Serial.print("microSD: detected, type=");

  if (cardType == CARD_MMC) {
    Serial.print("MMC");
  } else if (cardType == CARD_SD) {
    Serial.print("SDSC");
  } else if (cardType == CARD_SDHC) {
    Serial.print("SDHC");
  } else {
    Serial.print("UNKNOWN");
  }

  Serial.print(" sizeMB=");
  Serial.println((uint32_t)(SD.cardSize() / (1024ULL * 1024ULL)));
#else
  Serial.println("microSD test disabled in safe mode");
#endif
}

void setup()
{
  Serial.begin(115200);
  delay(1200);

  Serial.println();
  Serial.println("Starting ESP32 MiniSystem board debug");
  Serial.print("Debug version: ");
  Serial.println(DEBUG_VERSION);

  pinMode(TFT_BL, OUTPUT);
  pinMode(TFT_CS, OUTPUT);

  digitalWrite(TFT_BL, HIGH);
  digitalWrite(TFT_CS, HIGH);

  pinMode(BUTTON_A, INPUT_PULLUP);
  pinMode(BUTTON_B, INPUT_PULLUP);

#if ENABLE_BATTERY_ADC
  analogReadResolution(12);
#endif

  lastButtonA = digitalRead(BUTTON_A);
  lastButtonB = digitalRead(BUTTON_B);

  Serial.println("Expected controls:");
  Serial.println("  Button A: GPIO19");
  Serial.println("  Button B: GPIO4");
  Serial.println("  Battery ADC: GPIO0 disabled in safe mode");
  Serial.println("  Backlight: GPIO32 fixed HIGH in safe mode");
  Serial.println("  microSD: disabled in safe mode");
  Serial.println("If Serial works but the screen is black, this sketch still confirms the ESP32 side.");

  testSdCard();
}

void loop()
{
  uint32_t now = millis();

  bool buttonA = digitalRead(BUTTON_A);
  bool buttonB = digitalRead(BUTTON_B);

  if (buttonA != lastButtonA) {
    lastButtonA = buttonA;
    Serial.print("Button A GPIO19 changed: ");
    Serial.println(buttonA == LOW ? "PRESSED/LOW" : "RELEASED/HIGH");
  }

  if (buttonB != lastButtonB) {
    lastButtonB = buttonB;
    Serial.print("Button B GPIO4 changed: ");
    Serial.println(buttonB == LOW ? "PRESSED/LOW" : "RELEASED/HIGH");
  }

  if (now - lastBlinkMs >= 500) {
    lastBlinkMs = now;
#if ENABLE_BACKLIGHT_BLINK
    backlightState = !backlightState;
    digitalWrite(TFT_BL, backlightState ? HIGH : LOW);
#else
    backlightState = true;
    digitalWrite(TFT_BL, HIGH);
#endif
  }

  if (now - lastStatusMs >= 2500) {
    lastStatusMs = now;

    Serial.print("Status | ");
    Serial.print("BL=");
    Serial.print(backlightState ? "HIGH" : "LOW");
    Serial.print(" ");
    printPinState("BTN_A", BUTTON_A);
    printPinState("BTN_B", BUTTON_B);
#if ENABLE_BATTERY_ADC
    Serial.print("BAT_ADC_RAW=");
    Serial.print(analogRead(BATTERY_ADC));
    Serial.print(" BAT_APPROX_V=");
    Serial.print(readBatteryVoltage(), 2);
    Serial.print(" ");
#else
    Serial.print("BAT_ADC=disabled ");
#endif
    printPinState("TFT_CS", TFT_CS);
    Serial.println();
  }
}
