/*
  Pothole data logger, SD card version (ESP32-S3 N16R8 sensor unit)
  -----------------------------------------------------------
  Records 1-second windows of accelerometer + gyro data so we can
  label them later and train the IMU classifier.

    H = "hit": the Z-THRESH trigger fired
    N = "normal": a random window of ordinary riding, every 15 s

  Each window = 100 samples at 100 Hz: 50 before the trigger, 50 after.
  Every power-on starts a NEW file: /ride_001.csv, /ride_002.csv, ...
  After a ride: pull the card out and open the CSV on your laptop.

  Wiring (see the "Sensor unit wiring" diagram):
    MPU6050 : SDA -> 8, SCL -> 9, VCC -> 3V3, GND -> G
    GPS     : GPS TX -> 4, GPS RX -> 5, VCC -> 3V3, GND -> G
    SD card : CS -> 13, SCK -> 12, MOSI -> 11, MISO -> 10, GND -> G,
              VCC -> 5Vin pin (the module has its own 3.3 V regulator and needs 5 V;
              on 3V3 it only got 2.3 V and failed. The IN-OUT pad on the S3 must be bridged.)
    LED     : GPIO16 -> 330 ohm -> LED long leg; LED short leg -> G (logging indicator)
  Card: FAT32, 32 GB or smaller. If the card won't mount, open the Serial Monitor
  and type FORMAT + Enter (erases the card).

  GETTING THE DATA WITHOUT A CARD READER (USB only):
    1. Put a jumper wire between GPIO 14 and GND, then power-cycle the board
       (unplug/replug USB). It now says DUMP_MODE and does not log.
    2. Close the Serial Monitor and run on the laptop:
         python grab_rides.py COM7
       (grab_rides.py is in the sd_dump_s3 folder). Your ride_NNN.csv files
       are saved into a "rides" folder.
    3. Remove the jumper and power-cycle to log again.
    In DUMP_MODE you can also type L (list), D (dump) or X (delete all rides).
*/

#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <TinyGPSPlus.h>
#include <time.h>

// ---------- settings you might change ----------
const byte  MPU          = 0x68;
const float Z_OFFSET     = -0.66;   // this MPU reads ~9.15 flat; -0.66 brings it to 9.81 (recheck flat)
const float THRESHOLD    = 5.0;     // from your tap test (retune on the bike)
const int   RATE_MS      = 10;      // 10 ms = 100 samples per second
const int   WINDOW       = 100;     // samples per saved window (1 second)
const int   POST         = 50;      // samples kept AFTER the trigger
const unsigned long NORMAL_EVERY = 15000;  // ms between "normal" windows
const int   SD_CS = 13, SD_SCK = 12, SD_MOSI = 11, SD_MISO = 10;  // SD card pins (S3)
char logFile[20];                   // filled in at power-on, e.g. "/ride_003.csv"
bool sdOK = false;

// One reading from the MPU: accel in m/s², gyro in degrees per second
struct Sample { float ax, ay, az, gx, gy, gz; };

// Ring buffer: always holds the most recent WINDOW samples.
// When it is full, the newest sample overwrites the oldest one.
Sample ring[WINDOW];
int head = 0;              // where the NEXT sample will be written (= oldest one)
int samplesToGo = -1;      // -1 = not capturing; otherwise samples left before saving
char captureType = 'H';
int eventCount = 0;

unsigned long lastSampleMs = 0;
unsigned long lastTriggerMs = 0;
unsigned long lastNormalMs = 0;

TinyGPSPlus gps;
const int DUMP_PIN = 14;          // jumper to GND at power-on = USB dump mode
const int LED_PIN  = 16;          // external LED: GPIO16 -> 330 ohm -> LED -> GND
unsigned long ledFlashUntil = 0;  // after a save, LED stays on until this time
bool saveError = false;           // a save failed: LED blinks fast

// LED meaning (works without the Serial Monitor):
//   1 short blink per second   = SD mounted, logging
//   solid ON for 0.4 s         = a window was just saved
//   fast blinking (5 per sec)  = SD problem (mount failed, or a save failed)
void updateLed(unsigned long now) {
  bool on;
  if (saveError || !sdOK)       on = (now / 100) % 2 == 0;
  else if (now < ledFlashUntil) on = true;
  else                          on = (now % 1000) < 60;
  digitalWrite(LED_PIN, on);
}

// Card won't mount: wait here. Type FORMAT + Enter to erase and format it (FAT32).
// Any other word just retries the mount.
void formatPrompt() {
  Serial.println("SD card not working. Type FORMAT and press Enter to ERASE + format it. Any other word retries the mount.");
  String line = "";
  unsigned long lastMsg = millis();
  while (true) {
    updateLed(millis());
    while (Serial.available()) {
      char c = Serial.read();
      if (c == '\n' || c == '\r') {
        line.trim();
        if (line.length()) {
          if (line.equalsIgnoreCase("FORMAT")) {
            Serial.println("Formatting... (can take 10-30 s)");
            SD.end();
            sdOK = SD.begin(SD_CS, SPI, 400000, "/sd", 5, true);
          } else {
            SD.end();
            sdOK = SD.begin(SD_CS, SPI, 400000);
          }
          Serial.println(sdOK ? "SD mounted OK." : "Still failing: check wiring/power or try another card. Type FORMAT to try again.");
          if (sdOK) return;
        }
        line = "";
      } else line += c;
    }
    if (millis() - lastMsg > 15000) {
      lastMsg = millis();
      Serial.println("(waiting) type FORMAT + Enter to format the SD card");
    }
    delay(5);
  }
}

// ---------- USB dump mode (get the files with just the USB cable) ----------
// Commands (typed in the Serial Monitor, or sent by grab_rides.py):
//   L = list files   D = send every ride file   X = delete every ride file
// The files are always named /ride_001.csv ... /ride_999.csv, so we open them by
// NAME instead of reading the card's directory listing (more robust).
bool rideName(int n, char *out, size_t len) {
  snprintf(out, len, "/ride_%03d.csv", n);
  return SD.exists(out);
}

void listFiles() {
  char name[24];
  int count = 0;
  for (int n = 1; n < 1000; n++) {
    if (!rideName(n, name, sizeof(name))) continue;
    File f = SD.open(name, FILE_READ);
    if (!f) { Serial.printf("FILE %s (cannot open)\n", name); continue; }
    Serial.printf("FILE %s %lu\n", name, (unsigned long)f.size());
    f.close();
    count++;
  }
  Serial.printf("LIST_END (%d files, card used %llu KB of %llu MB)\n", count,
                SD.usedBytes() / 1024, SD.totalBytes() / (1024 * 1024));
}

void dumpAll() {
  char name[24];
  for (int n = 1; n < 1000; n++) {
    if (!rideName(n, name, sizeof(name))) continue;
    File f = SD.open(name, FILE_READ);
    if (!f) continue;
    Serial.printf("=====FILE %s %lu=====\n", name, (unsigned long)f.size());
    uint8_t buf[512];
    while (f.available()) {
      int r = f.read(buf, sizeof(buf));
      if (r <= 0) break;
      Serial.write(buf, r);
    }
    Serial.println("\n=====ENDFILE=====");
    f.close();
  }
  Serial.println("=====DONE=====");
}

void deleteRides() {
  char name[24];
  int count = 0;
  for (int n = 1; n < 1000; n++) {
    if (rideName(n, name, sizeof(name)) && SD.remove(name)) count++;
  }
  Serial.printf("Deleted %d files\n", count);
}

void dumpMode() {
#if !ARDUINO_USB_CDC_ON_BOOT
  Serial.updateBaudRate(921600);        // UART bridge only; native USB is already fast
#endif
  Serial.println("DUMP_MODE (send L, D or X). Remove the jumper and power-cycle to go back to logging.");
  while (true) {
    if (!Serial.available()) { delay(1); continue; }
    char c = Serial.read();
    if (c == 'L') listFiles();
    else if (c == 'D') dumpAll();
    else if (c == 'X') deleteRides();
  }
}

// ---------- MPU helpers ----------
void writeReg(byte reg, byte value) {
  Wire.beginTransmission(MPU);
  Wire.write(reg);
  Wire.write(value);
  Wire.endTransmission();
}

// Read two bytes and glue them into one signed 16-bit number.
// (Reading into separate variables guarantees the high byte is read first.)
int16_t read16() {
  byte hi = Wire.read();
  byte lo = Wire.read();
  return (int16_t)((hi << 8) | lo);
}

// If the MPU gets "stuck" (e.g. the ESP32 reset in the middle of a read,
// or a wire wobbled), it can hold the data line low forever. This unsticks
// it by wiggling the clock line 9 times, then sets the MPU up again.
int failCount = 0;
void setupMPU() {
  writeReg(0x6B, 0x00);   // wake up
  writeReg(0x1C, 0x10);   // accelerometer ±8 g
  writeReg(0x1B, 0x08);   // gyroscope ±500 °/s
}
// If the MPU lost power for a moment (a knock on a loose wire), it falls back to
// sleep mode and the +-2 g range and sends frozen/wrong numbers, which looks like
// non-stop hits. Once a second we check its settings and put them back if needed.
bool mpuSettingsOK() {
  Wire.beginTransmission(MPU); Wire.write(0x6B); if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MPU, (byte)1) != 1) return false;
  byte pwr = Wire.read();
  Wire.beginTransmission(MPU); Wire.write(0x1C); if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MPU, (byte)1) != 1) return false;
  byte acc = Wire.read();
  return (pwr & 0x40) == 0 && acc == 0x10;      // awake and still +-8 g
}
unsigned long lastMpuCheckMs = 0;
void resetI2C() {
  Serial.println("Resetting I2C bus and MPU...");
  Wire.end();
  pinMode(8, INPUT_PULLUP);              // SDA: just listen
  pinMode(9, OUTPUT);                    // SCL: we drive the clock by hand
  for (int i = 0; i < 9; i++) {
    digitalWrite(9, LOW);  delayMicroseconds(5);
    digitalWrite(9, HIGH); delayMicroseconds(5);
  }
  Wire.begin(8, 9);
  setupMPU();
}

// One attempt at reading all 14 bytes: accel X,Y,Z, temperature, gyro X,Y,Z
bool readOnce(int16_t raw[7]) {
  Wire.beginTransmission(MPU);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MPU, (byte)14) != 14) return false;
  for (int i = 0; i < 7; i++) raw[i] = read16();
  return true;
}

// Try up to 3 times. A single glitchy read is normal on I2C (noise, Wi-Fi,
// vibrating wires); retrying straight away costs well under 1 ms, so the
// sample still lands on time and nothing is missing from the window.
bool readSample(Sample &s) {
  int16_t raw[7];
  bool ok = false;
  for (int attempt = 0; attempt < 3 && !ok; attempt++) {
    ok = readOnce(raw);
  }
  if (!ok) {
    Serial.println("ERROR: MPU read failed 3 times in a row");
    failCount++;
    if (failCount >= 10) { resetI2C(); failCount = 0; }
    delay(50);
    return false;
  }
  failCount = 0;

  // raw[3] is temperature: not used
  s.ax = raw[0] / 4096.0 * 9.81;           // ±8 g range: 4096 = 1 g
  s.ay = raw[1] / 4096.0 * 9.81;
  s.az = raw[2] / 4096.0 * 9.81 - Z_OFFSET;
  s.gx = raw[4] / 65.5;                    // ±500 °/s range: 65.5 = 1 °/s
  s.gy = raw[5] / 65.5;
  s.gz = raw[6] / 65.5;
  return true;
}

// ---------- GPS time ----------
unsigned long gpsUnixTime() {
  if (!gps.date.isValid() || gps.date.year() < 2020) return 0;
  struct tm t = {};
  t.tm_year = gps.date.year() - 1900;
  t.tm_mon  = gps.date.month() - 1;
  t.tm_mday = gps.date.day();
  t.tm_hour = gps.time.hour();
  t.tm_min  = gps.time.minute();
  t.tm_sec  = gps.time.second();
  return mktime(&t);
}

// ---------- storage ----------
// Pick the first unused name: /ride_001.csv, /ride_002.csv, ...
void openNewRideFile() {
  for (int n = 1; n < 1000; n++) {
    snprintf(logFile, sizeof(logFile), "/ride_%03d.csv", n);
    if (!SD.exists(logFile)) break;
  }
  File f = SD.open(logFile, FILE_WRITE);
  if (!f) { Serial.println("ERROR: can't create ride file"); sdOK = false; return; }
  f.println("event,type,unix_time,lat,lon,fix_age_s,sats,sample,ax,ay,az,gx,gy,gz");
  f.close();
  Serial.print("Logging to ");
  Serial.println(logFile);
}

void saveWindow() {
  if (!sdOK) { Serial.println("ERROR: no SD card, window not saved"); return; }
  if (SD.totalBytes() - SD.usedBytes() < 1000000) {   // less than 1 MB left
    Serial.println("STORAGE FULL: empty the SD card");
    return;
  }
  File f = SD.open(logFile, FILE_APPEND);
  if (!f) { Serial.println("ERROR: can't open ride file"); saveError = true; return; }

  // Last-known position: TinyGPS keeps the final fix, and age() says how old it is.
  // fix_age_s = -1 means no fix has been seen yet since power-on (lat/lon = 0).
  bool haveFix = gps.location.isValid();
  double lat = haveFix ? gps.location.lat() : 0;
  double lon = haveFix ? gps.location.lng() : 0;
  long fixAge = haveFix ? (long)(gps.location.age() / 1000) : -1;
  int sats = gps.satellites.isValid() ? (int)gps.satellites.value() : 0;
  unsigned long t = gpsUnixTime();
  eventCount++;

  // head points at the oldest sample, so walking from head gives time order
  for (int i = 0; i < WINDOW; i++) {
    Sample &s = ring[(head + i) % WINDOW];
    f.printf("%d,%c,%lu,%.5f,%.5f,%ld,%d,%d,%.2f,%.2f,%.2f,%.1f,%.1f,%.1f\n",
             eventCount, captureType, t, lat, lon, fixAge, sats, i,
             s.ax, s.ay, s.az, s.gx, s.gy, s.gz);
  }
  f.close();   // closing makes sure the data is really on the card
  saveError = false;
  ledFlashUntil = millis() + 400;
  Serial.printf("Saved event %d (%c)  time=%lu  lat=%.5f lon=%.5f  fix_age=%lds  sats=%d\n",
                eventCount, captureType, t, lat, lon, fixAge, sats);
}

// ---------- setup and loop ----------
void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  delay(1000);

  Wire.begin(8, 9);
  setupMPU();

  // Bigger GPS inbox: while we're busy writing to flash, the GPS keeps
  // talking. The default 256-byte inbox overflows and the time freezes.
  Serial1.setRxBufferSize(2048);           // must come BEFORE begin()
  Serial1.begin(9600, SERIAL_8N1, 4, 5);   // S3 RX pin = 4 (GPS TX), S3 TX pin = 5 (GPS RX)

  // SPI bus for the SD card on 4 free pins
  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  // Let the card's own 3.3 V regulator settle, then try slower and slower clocks.
  delay(500);
  const uint32_t speeds[] = {4000000, 1000000, 400000};
  for (int attempt = 0; attempt < 6 && !sdOK; attempt++) {
    uint32_t hz = speeds[attempt / 2];
    sdOK = SD.begin(SD_CS, SPI, hz);
    if (!sdOK) { Serial.printf("SD retry... (%lu Hz)\n", (unsigned long)hz); SD.end(); delay(300); }
  }
  if (!sdOK) {
    Serial.println("ERROR: SD card not found (wiring? card inserted? FAT32?)");
    formatPrompt();                 // returns once the card mounts
  }
  if (sdOK) {
    Serial.printf("SD card: %llu MB\n", SD.cardSize() / (1024 * 1024));
    pinMode(DUMP_PIN, INPUT_PULLUP);
    delay(50);
    if (digitalRead(DUMP_PIN) == LOW) dumpMode();   // jumper present
    openNewRideFile();
  }
}

unsigned long lastStatusMs = 0;
void loop() {
  updateLed(millis());
  if (millis() - lastStatusMs > 5000) {          // GPS status every 5 s in the Serial Monitor
    lastStatusMs = millis();
    bool fixNow = gps.location.isValid() && gps.location.age() < 3000;
    Serial.printf("GPS: sats=%d  fix=%s  hdop=%.1f  bytes=%lu  good=%lu  bad=%lu\n",
                  gps.satellites.isValid() ? (int)gps.satellites.value() : 0,
                  fixNow ? "YES" : "no", gps.hdop.isValid() ? gps.hdop.hdop() : 99.9,
                  (unsigned long)gps.charsProcessed(), (unsigned long)gps.passedChecksum(),
                  (unsigned long)gps.failedChecksum());
  }
  while (Serial1.available()) gps.encode(Serial1.read());  // keep GPS fresh

  // Only take a sample every RATE_MS milliseconds
  unsigned long now = millis();
  if (now - lastSampleMs < RATE_MS) return;
  lastSampleMs = now;

  if (now - lastMpuCheckMs > 1000) {
    lastMpuCheckMs = now;
    if (!mpuSettingsOK()) {
      Serial.println("WARNING: MPU settings were lost (loose wire / power dip?). Re-initialising it.");
      resetI2C();
      samplesToGo = -1;
      return;
    }
  }

  Sample s;
  if (!readSample(s)) return;           // readSample prints why it failed
  ring[head] = s;                       // store newest sample...
  head = (head + 1) % WINDOW;           // ...and move head to the next slot

  // Already capturing? Count down the "after" samples, then save.
  if (samplesToGo > 0) {
    samplesToGo--;
    if (samplesToGo == 0) {
      saveWindow();
      samplesToGo = -1;
    }
    return;
  }

  // Not capturing: should we start?
  float jolt = fabs(s.az - 9.81);
  if (jolt > THRESHOLD && now - lastTriggerMs > 1000) {
    captureType = 'H';
    samplesToGo = POST;
    lastTriggerMs = now;
  } else if (now - lastNormalMs > NORMAL_EVERY && now - lastTriggerMs > 3000) {
    captureType = 'N';
    samplesToGo = POST;
    lastNormalMs = now;
  }
}
