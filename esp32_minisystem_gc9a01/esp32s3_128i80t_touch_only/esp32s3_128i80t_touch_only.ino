#include <Arduino.h>
#include <Wire.h>

#define TEST_VERSION "v1.0-touch-only"

// Shared I2C bus
#define I2C_SDA 8
#define I2C_SCL 9

// TCA6408 GPIO expander
#define TCA_ADDR 0x20
#define TCA_REG_INPUT 0x00
#define TCA_REG_POLINV 0x02
#define TCA_REG_CONFIG 0x03
#define TCA_INT_PIN 45
#define TCA_TOUCH_BIT 0

// CST816S touch controller
#define TOUCH_ADDR 0x15
#define TOUCH_RST_PIN 0
#define TOUCH_CHIP_ID_REG 0xA7
#define TOUCH_DISABLE_AUTO_SLEEP_REG 0xFE

volatile bool sharedIrqPending = false;
uint8_t lastTcaInput = 0xFF;
bool touchFound = false;
uint32_t lastPollMs = 0;
uint32_t lastStatusMs = 0;
uint32_t touchReadOkCount = 0;
uint32_t touchReadFailCount = 0;

void IRAM_ATTR onSharedInterrupt()
{
  sharedIrqPending = true;
}

bool i2cPresent(uint8_t address)
{
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

bool readRegister(uint8_t address, uint8_t reg, uint8_t *value)
{
  Wire.beginTransmission(address);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  if (Wire.requestFrom(address, (uint8_t)1) != 1) {
    return false;
  }

  *value = Wire.read();
  return true;
}

bool writeRegister(uint8_t address, uint8_t reg, uint8_t value)
{
  Wire.beginTransmission(address);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool readRegisters(
  uint8_t address,
  uint8_t firstRegister,
  uint8_t *buffer,
  uint8_t length
)
{
  Wire.beginTransmission(address);
  Wire.write(firstRegister);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  if (Wire.requestFrom(address, length) != length) {
    return false;
  }

  for (uint8_t i = 0; i < length; i++) {
    buffer[i] = Wire.read();
  }
  return true;
}

bool readTcaInput(uint8_t *input)
{
  return readRegister(TCA_ADDR, TCA_REG_INPUT, input);
}

bool setupTca6408()
{
  bool ok = true;
  ok = ok && writeRegister(TCA_ADDR, TCA_REG_POLINV, 0x00);
  ok = ok && writeRegister(TCA_ADDR, TCA_REG_CONFIG, 0xFF);
  ok = ok && readTcaInput(&lastTcaInput);
  return ok;
}

void resetTouch()
{
  pinMode(TOUCH_RST_PIN, OUTPUT);
  digitalWrite(TOUCH_RST_PIN, LOW);
  delay(10);
  digitalWrite(TOUCH_RST_PIN, HIGH);
  delay(60);
}

void printHexByte(uint8_t value)
{
  if (value < 0x10) {
    Serial.print('0');
  }
  Serial.print(value, HEX);
}

void printTouchReport(const uint8_t *data, bool fromInterrupt)
{
  uint8_t gesture = data[0];
  uint8_t points = data[1] & 0x0F;
  uint8_t event = (data[2] >> 6) & 0x03;
  uint16_t rawX = ((uint16_t)(data[2] & 0x0F) << 8) | data[3];
  uint16_t rawY = ((uint16_t)(data[4] & 0x0F) << 8) | data[5];

  // The vendor FullFunctionTest mirrors X for this panel orientation.
  uint16_t x = rawX <= 255 ? 255 - rawX : rawX;
  uint16_t y = rawY;
  bool valid = x < 240 && y < 240;
  bool pressed = valid && (points > 0 || event == 0 || event == 2);

  Serial.print("TOUCH ");
  Serial.print(pressed ? "PRESSED" : "REPORT");
  Serial.print(" source=");
  Serial.print(fromInterrupt ? "IRQ" : "POLL");
  Serial.print(" points=");
  Serial.print(points);
  Serial.print(" event=");
  Serial.print(event);
  Serial.print(" rawX=");
  Serial.print(rawX);
  Serial.print(" rawY=");
  Serial.print(rawY);
  Serial.print(" X=");
  Serial.print(x);
  Serial.print(" Y=");
  Serial.print(y);
  Serial.print(" gesture=0x");
  printHexByte(gesture);
  Serial.print(" bytes=");

  for (uint8_t i = 0; i < 6; i++) {
    if (i > 0) {
      Serial.print(' ');
    }
    printHexByte(data[i]);
  }
  Serial.println();
}

bool readAndPrintTouch(bool fromInterrupt)
{
  uint8_t data[6] = {0};
  if (!readRegisters(TOUCH_ADDR, 0x01, data, sizeof(data))) {
    touchReadFailCount++;
    if (fromInterrupt) {
      Serial.println("TOUCH IRQ: CST816 did not answer register block 0x01..0x06");
    }
    return false;
  }

  touchReadOkCount++;
  printTouchReport(data, fromInterrupt);
  return true;
}

void scanI2c()
{
  Serial.println("I2C scan:");
  for (uint8_t address = 1; address < 127; address++) {
    if (i2cPresent(address)) {
      Serial.print("  found 0x");
      printHexByte(address);
      Serial.println();
    }
  }
}

void setup()
{
  Serial.begin(115200);
  delay(1200);

  Serial.println();
  Serial.println("ESP32S3-128I80T CST816 TOUCH ONLY");
  Serial.print("Version: ");
  Serial.println(TEST_VERSION);
  Serial.println("Touch the screen; no display, SD, audio or sprites are used.");

  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(100000);
  scanI2c();

  pinMode(TCA_INT_PIN, INPUT_PULLUP);
  bool tcaOk = setupTca6408();
  Serial.print("TCA6408 0x20: ");
  Serial.println(tcaOk ? "OK" : "FAIL");

  resetTouch();
  touchFound = i2cPresent(TOUCH_ADDR);
  Serial.print("CST816 0x15: ");
  Serial.println(touchFound ? "OK" : "NO ACK AT BOOT");

  uint8_t chipId = 0;
  if (readRegister(TOUCH_ADDR, TOUCH_CHIP_ID_REG, &chipId)) {
    Serial.print("CST816 chip ID: 0x");
    printHexByte(chipId);
    Serial.println();
    touchFound = true;
  }

  bool autoSleepOff =
    writeRegister(TOUCH_ADDR, TOUCH_DISABLE_AUTO_SLEEP_REG, 0xFF);
  Serial.print("Auto sleep disabled: ");
  Serial.println(autoSleepOff ? "YES" : "NO");

  attachInterrupt(
    digitalPinToInterrupt(TCA_INT_PIN),
    onSharedInterrupt,
    FALLING
  );

  Serial.println("Ready. Touch the panel and watch for TOUCH lines.");
}

void loop()
{
  uint32_t now = millis();
  bool irq = sharedIrqPending;
  sharedIrqPending = false;

  // Read CST816 first. Reading TCA6408 may clear the shared GPIO45 interrupt.
  bool earlyTouchAnswer = false;
  if (irq) {
    earlyTouchAnswer = readAndPrintTouch(true);
    if (earlyTouchAnswer) {
      touchFound = true;
    }
  }

  uint8_t tcaInput = lastTcaInput;
  if (readTcaInput(&tcaInput)) {
    uint8_t changed = tcaInput ^ lastTcaInput;
    bool p0Low = (tcaInput & (1 << TCA_TOUCH_BIT)) == 0;
    bool p0Changed = (changed & (1 << TCA_TOUCH_BIT)) != 0;

    if (p0Changed) {
      Serial.print("TCA P0 touch interrupt: ");
      Serial.println(p0Low ? "LOW" : "HIGH");
    }

    if ((p0Low || p0Changed) && !earlyTouchAnswer) {
      readAndPrintTouch(true);
    }
    lastTcaInput = tcaInput;
  }

  // Polling is diagnostic fallback. Successful empty reports are printed so
  // raw register behavior remains visible.
  if (now - lastPollMs >= 100) {
    lastPollMs = now;
    readAndPrintTouch(false);
  }

  if (now - lastStatusMs >= 3000) {
    lastStatusMs = now;
    Serial.print("STATUS CST816=");
    Serial.print(touchFound ? "FOUND" : "UNKNOWN");
    Serial.print(" reads_ok=");
    Serial.print(touchReadOkCount);
    Serial.print(" reads_fail=");
    Serial.print(touchReadFailCount);
    Serial.print(" TCA_P0=");
    Serial.println(
      (lastTcaInput & (1 << TCA_TOUCH_BIT)) == 0 ? "LOW" : "HIGH"
    );
  }
}
