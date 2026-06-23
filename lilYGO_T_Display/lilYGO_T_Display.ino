#include <Arduino.h>
#include <SPI.h>
#include <LittleFS.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>

// =========================
// TTGO T-Display V18 pins
// =========================
#define TFT_MISO -1
#define TFT_MOSI 19
#define TFT_SCLK 18
#define TFT_CS   5
#define TFT_DC   16
#define TFT_RST  23
#define TFT_BL   4

#define BUTTON1 35
#define BUTTON2 0

#define ADC_IN 34
#define ADC_POWER 14

// Use a free exposed GPIO for passive piezo buzzer.
// Do not connect an 8 ohm speaker directly to this pin.
#define BUZZER_PIN 25

// =========================
// Display configuration
// Native panel: 135 x 240
// Rotation 1 gives: 240 x 135
// =========================
#define TFT_NATIVE_W 135
#define TFT_NATIVE_H 240

#define SCREEN_W 240
#define SCREEN_H 135

// =========================
// Sprite configuration
// Files:
// /cat/cat00.raw
// /cat/cat01.raw
// /cat/cat02.raw
// /cat/cat03.raw
// =========================
#define SPRITE_W 120
#define SPRITE_H 130
#define SPRITE_X 116
#define SPRITE_Y 3

#define FRAME_COUNT 4
#define TRANSPARENT_COLOR 0xF81F

// =========================
// Audio configuration
// =========================
#define BUZZER_CHANNEL 0
#define BUZZER_RESOLUTION 8

Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RST);

// =========================
// Global flags
// =========================
bool displayOk = false;
bool backlightOk = false;
bool littleFsOk = false;
bool spritesLoadedOk = false;
bool buttonsOk = false;
bool buzzerOk = false;

// =========================
// Runtime state
// =========================
uint8_t currentFrame = 0;
uint16_t frameCounter = 0;

uint32_t lastStatusMs = 0;
uint32_t lastButtonMs = 0;

char topMessage[32] = "Cyber pet ready";

// =========================
// Sprite memory
// =========================
uint16_t *spriteFrames[FRAME_COUNT];

// =========================
// Colors
// =========================
uint16_t colorBg;
uint16_t colorPanel;
uint16_t colorPanelDark;
uint16_t colorCyan;
uint16_t colorPink;
uint16_t colorPurple;
uint16_t colorYellow;
uint16_t colorGreen;
uint16_t colorWhite;
uint16_t colorBlack;
uint16_t colorRed;

// =========================
// Non-blocking melody
// =========================
bool melodyActive = false;
uint8_t melodyIndex = 0;
uint32_t nextMelodyMs = 0;

const uint16_t melodyFreqs[] = {
  988, 1319, 1568, 1319, 1760, 0
};

const uint16_t melodyDurations[] = {
  90, 90, 120, 90, 180, 80
};

const uint8_t melodyLength = sizeof(melodyFreqs) / sizeof(melodyFreqs[0]);

// =========================
// Color helper
// =========================
uint16_t rgb(uint8_t r, uint8_t g, uint8_t b)
{
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

void setupColors()
{
  colorBg = rgb(5, 8, 22);
  colorPanel = rgb(16, 28, 58);
  colorPanelDark = rgb(6, 14, 34);
  colorCyan = rgb(0, 220, 255);
  colorPink = rgb(255, 80, 180);
  colorPurple = rgb(135, 75, 230);
  colorYellow = rgb(255, 220, 70);
  colorGreen = rgb(70, 255, 130);
  colorWhite = rgb(255, 255, 255);
  colorBlack = rgb(0, 0, 0);
  colorRed = rgb(255, 40, 60);
}

// =========================
// Hardware setup
// =========================
void setupBacklight()
{
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  backlightOk = true;
  Serial.println("Backlight enabled.");
}

void setupAdcPower()
{
  pinMode(ADC_POWER, OUTPUT);
  digitalWrite(ADC_POWER, HIGH);

  Serial.println("ADC power enabled.");
}

void setupButtons()
{
  pinMode(BUTTON1, INPUT);
  pinMode(BUTTON2, INPUT_PULLUP);

  buttonsOk = true;
  Serial.println("Buttons initialized.");
}

void setupBuzzer()
{
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  ledcSetup(BUZZER_CHANNEL, 2000, BUZZER_RESOLUTION);
  ledcAttachPin(BUZZER_PIN, BUZZER_CHANNEL);
  ledcWriteTone(BUZZER_CHANNEL, 0);

  buzzerOk = true;
  Serial.println("Buzzer initialized.");
}

void setupLittleFS()
{
  if (LittleFS.begin(true)) {
    littleFsOk = true;
    Serial.println("LittleFS mounted.");
  } else {
    littleFsOk = false;
    Serial.println("LittleFS mount failed.");
  }
}

void clearSpriteMemory()
{
  for (uint8_t i = 0; i < FRAME_COUNT; i++) {
    spriteFrames[i] = nullptr;
  }
}

// =========================
// Audio
// =========================
void startMelody()
{
  if (!buzzerOk) {
    return;
  }

  melodyActive = true;
  melodyIndex = 0;
  nextMelodyMs = 0;
}

void updateMelody(uint32_t now)
{
  if (!buzzerOk) {
    return;
  }

  if (!melodyActive) {
    return;
  }

  if (now < nextMelodyMs) {
    return;
  }

  if (melodyIndex >= melodyLength) {
    ledcWriteTone(BUZZER_CHANNEL, 0);
    melodyActive = false;
    return;
  }

  uint16_t freq = melodyFreqs[melodyIndex];
  uint16_t duration = melodyDurations[melodyIndex];

  if (freq == 0) {
    ledcWriteTone(BUZZER_CHANNEL, 0);
  } else {
    ledcWriteTone(BUZZER_CHANNEL, freq);
  }

  nextMelodyMs = now + duration;
  melodyIndex++;
}

void beep(uint16_t freq, uint16_t durationMs)
{
  if (!buzzerOk) {
    return;
  }

  ledcWriteTone(BUZZER_CHANNEL, freq);
  delay(durationMs);
  ledcWriteTone(BUZZER_CHANNEL, 0);
}

// =========================
// UI
// =========================
void drawPanel(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t fillColor, uint16_t borderColor)
{
  tft.fillRoundRect(x, y, w, h, 8, fillColor);
  tft.drawRoundRect(x, y, w, h, 8, borderColor);
}

void drawTopMessage()
{
  tft.fillRoundRect(4, 4, 228, 24, 7, colorPanel);
  tft.drawRoundRect(4, 4, 228, 24, 7, colorCyan);

  tft.setTextSize(1);
  tft.setTextColor(colorWhite, colorPanel);
  tft.setCursor(12, 12);
  tft.print(topMessage);
}

void drawStaticUI()
{
  tft.fillScreen(colorBg);

  drawTopMessage();

  drawPanel(4, 34, 104, 40, colorPanel, colorPink);
  tft.setTextSize(1);
  tft.setTextColor(colorPink, colorPanel);
  tft.setCursor(14, 43);
  tft.print("TTGO PET");

  tft.setTextColor(colorWhite, colorPanel);
  tft.setCursor(14, 57);
  tft.print("ST7789 240x135");

  drawPanel(4, 80, 104, 50, colorPanelDark, colorPurple);
  tft.setTextColor(colorCyan, colorPanelDark);
  tft.setCursor(14, 90);
  tft.print("BTN1: previous");

  tft.setTextColor(colorPink, colorPanelDark);
  tft.setCursor(14, 104);
  tft.print("BTN2: next");

  tft.setTextColor(colorYellow, colorPanelDark);
  tft.setCursor(14, 118);
  tft.print("Frame: ");
  tft.print(currentFrame);

  tft.fillRoundRect(SPRITE_X - 3, SPRITE_Y - 3, SPRITE_W + 6, SPRITE_H + 6, 12, colorPanelDark);
  tft.drawRoundRect(SPRITE_X - 3, SPRITE_Y - 3, SPRITE_W + 6, SPRITE_H + 6, 12, colorPurple);
}

void updateFrameInfo()
{
  tft.fillRect(58, 118, 35, 9, colorPanelDark);

  tft.setTextSize(1);
  tft.setTextColor(colorYellow, colorPanelDark);
  tft.setCursor(58, 118);
  tft.print(currentFrame);
}

void drawNoSpritesMessage()
{
  tft.fillRoundRect(SPRITE_X, SPRITE_Y, SPRITE_W, SPRITE_H, 10, colorPanelDark);

  tft.setTextSize(1);
  tft.setTextColor(colorRed, colorPanelDark);
  tft.setCursor(SPRITE_X + 14, SPRITE_Y + 42);
  tft.print("No sprites loaded");

  tft.setTextColor(colorWhite, colorPanelDark);
  tft.setCursor(SPRITE_X + 10, SPRITE_Y + 60);
  tft.print("/cat/cat00.raw");

  tft.setCursor(SPRITE_X + 10, SPRITE_Y + 74);
  tft.print("/cat/cat01.raw");

  tft.setCursor(SPRITE_X + 10, SPRITE_Y + 88);
  tft.print("/cat/cat02.raw");

  tft.setCursor(SPRITE_X + 10, SPRITE_Y + 102);
  tft.print("/cat/cat03.raw");
}

// =========================
// Sprite loading
// =========================
bool loadRawFrameToRam(uint8_t index)
{
  bool ok = false;

  if (!littleFsOk) {
    Serial.println("Cannot load frame: LittleFS is not mounted.");
  } else if (index >= FRAME_COUNT) {
    Serial.println("Invalid frame index.");
  } else {
    char path[32];
    snprintf(path, sizeof(path), "/cat/cat%02u.raw", index);

    File file = LittleFS.open(path, "r");

    if (!file) {
      Serial.print("Cannot open frame: ");
      Serial.println(path);
    } else {
      const size_t expectedBytes = (size_t)SPRITE_W * (size_t)SPRITE_H * 2;

      if (file.size() != expectedBytes) {
        Serial.print("Invalid frame size: ");
        Serial.print(path);
        Serial.print(" | expected=");
        Serial.print(expectedBytes);
        Serial.print(" | actual=");
        Serial.println(file.size());
      } else {
        spriteFrames[index] = (uint16_t *)malloc(expectedBytes);

        if (spriteFrames[index] == nullptr) {
          Serial.print("RAM allocation failed for frame: ");
          Serial.println(index);
        } else {
          uint8_t *rawBuffer = (uint8_t *)spriteFrames[index];

          size_t bytesRead = file.read(rawBuffer, expectedBytes);

          if (bytesRead != expectedBytes) {
            Serial.print("Incomplete frame read: ");
            Serial.println(path);

            free(spriteFrames[index]);
            spriteFrames[index] = nullptr;
          } else {
            for (size_t pixel = 0; pixel < (size_t)SPRITE_W * (size_t)SPRITE_H; pixel++) {
              uint8_t lowByte = rawBuffer[pixel * 2];
              uint8_t highByte = rawBuffer[pixel * 2 + 1];

              uint16_t color = (uint16_t)((highByte << 8) | lowByte);

              if (color == TRANSPARENT_COLOR) {
                color = colorPanelDark;
              }

              spriteFrames[index][pixel] = color;
            }

            Serial.print("Loaded frame to RAM: ");
            Serial.println(path);

            ok = true;
          }
        }
      }

      file.close();
    }
  }

  return ok;
}

void loadAllSpritesToRam()
{
  spritesLoadedOk = true;

  for (uint8_t i = 0; i < FRAME_COUNT; i++) {
    bool ok = loadRawFrameToRam(i);

    if (!ok) {
      spritesLoadedOk = false;
    }
  }

  if (spritesLoadedOk) {
    Serial.println("All sprites loaded to RAM.");
  } else {
    Serial.println("Sprites were not fully loaded.");
  }
}

// =========================
// Sprite drawing
// =========================
void drawSpriteFrame(uint8_t index)
{
  if (!displayOk) {
    return;
  }

  if (!spritesLoadedOk) {
    drawNoSpritesMessage();
    return;
  }

  if (index >= FRAME_COUNT) {
    return;
  }

  if (spriteFrames[index] == nullptr) {
    drawNoSpritesMessage();
    return;
  }

  tft.drawRGBBitmap(SPRITE_X, SPRITE_Y, spriteFrames[index], SPRITE_W, SPRITE_H);
}

void setMessageForFrame(uint8_t index)
{
  if (index == 0) {
    snprintf(topMessage, sizeof(topMessage), "Hello! idle frame");
  } else if (index == 1) {
    snprintf(topMessage, sizeof(topMessage), "Blink animation frame");
  } else if (index == 2) {
    snprintf(topMessage, sizeof(topMessage), "Paw wave!");
  } else if (index == 3) {
    snprintf(topMessage, sizeof(topMessage), "Sleepy mode Zzz");
  } else {
    snprintf(topMessage, sizeof(topMessage), "Cyber pet");
  }

  drawTopMessage();
}

// =========================
// Button interaction
// =========================
void previousFrame()
{
  if (currentFrame == 0) {
    currentFrame = FRAME_COUNT - 1;
  } else {
    currentFrame--;
  }

  frameCounter++;

  setMessageForFrame(currentFrame);
  drawSpriteFrame(currentFrame);
  updateFrameInfo();

  beep(880, 35);

  Serial.print("Previous frame: ");
  Serial.println(currentFrame);
}

void nextFrame()
{
  currentFrame++;

  if (currentFrame >= FRAME_COUNT) {
    currentFrame = 0;
  }

  frameCounter++;

  setMessageForFrame(currentFrame);
  drawSpriteFrame(currentFrame);
  updateFrameInfo();

  startMelody();

  Serial.print("Next frame: ");
  Serial.println(currentFrame);
}

void updateButtons(uint32_t now)
{
  if (!buttonsOk) {
    return;
  }

  if (now - lastButtonMs < 160) {
    return;
  }

  bool button1Pressed = digitalRead(BUTTON1) == LOW;
  bool button2Pressed = digitalRead(BUTTON2) == LOW;

  if (button1Pressed) {
    lastButtonMs = now;
    previousFrame();
  }

  if (button2Pressed) {
    lastButtonMs = now;
    nextFrame();
  }
}

// =========================
// Setup
// =========================
void setup()
{
  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("Starting TTGO T-Display sprite-only demo...");

  clearSpriteMemory();

  setupBacklight();
  setupAdcPower();
  setupButtons();
  setupBuzzer();

  SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, TFT_CS);

  tft.init(TFT_NATIVE_W, TFT_NATIVE_H);
  tft.setRotation(1);
  tft.setSPISpeed(40000000);

  setupColors();

  displayOk = true;

  Serial.println("Display initialized.");
  Serial.println("Rotation set to landscape.");
  Serial.println("Sprite-only mode enabled.");

  setupLittleFS();
  loadAllSpritesToRam();

  drawStaticUI();

  if (spritesLoadedOk) {
    setMessageForFrame(currentFrame);
    drawSpriteFrame(currentFrame);
  } else {
    snprintf(topMessage, sizeof(topMessage), "Missing sprites in LittleFS");
    drawTopMessage();
    drawNoSpritesMessage();
  }
}

// =========================
// Main loop
// =========================
void loop()
{
  uint32_t now = millis();

  updateButtons(now);
  updateMelody(now);

  if (now - lastStatusMs >= 3000) {
    lastStatusMs = now;

    Serial.print("Display OK: ");
    Serial.print(displayOk ? "yes" : "no");

    Serial.print(" | Backlight OK: ");
    Serial.print(backlightOk ? "yes" : "no");

    Serial.print(" | LittleFS OK: ");
    Serial.print(littleFsOk ? "yes" : "no");

    Serial.print(" | Sprites loaded OK: ");
    Serial.print(spritesLoadedOk ? "yes" : "no");

    Serial.print(" | Buttons OK: ");
    Serial.print(buttonsOk ? "yes" : "no");

    Serial.print(" | Buzzer OK: ");
    Serial.print(buzzerOk ? "yes" : "no");

    Serial.print(" | Current frame: ");
    Serial.println(currentFrame);
  }
}