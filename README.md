# Pothole detection and warning: sensor unit

A two-wheeler project that records road jolts and tags them with GPS, built by a team of four.
This repo holds the ESP32 sensor unit, which is my part.

```mermaid
flowchart LR
    MPU[MPU6050<br/>motion] -->|I2C| ESP[ESP32-S3]
    GPS[NEO-6M<br/>position and time] -->|UART| ESP
    ESP -->|SPI| SD[(microSD<br/>CSV log)]
```

## Status (31 Dec 2026)

| Part | State |
|---|---|
| Breadboard logger (motion, GPS, SD) | ✅ Works |
| Outdoor test: 39 events from hand taps and walking | ✅ Done |
| Perfboard unit | 🔧 Partly soldered |
| Test on real potholes or a bike | ⬜ Not yet |
| ML classifier | ⬜ Not trained |

## How it works
Samples motion at 100 Hz and saves a 1 second window when vertical acceleration moves more than 5 m/s² from gravity (a "hit"). It also saves a "normal" window every 15 seconds for comparison.

## Wiring

| ESP32-S3 | Module |
|---|---|
| GPIO 8, 9 | MPU6050 SDA, SCL |
| GPIO 4, 5 | GPS TX, RX |
| GPIO 13, 12, 11, 10 | SD CS, SCK, MOSI, MISO |
| 3V3 | MPU6050 and GPS power |
| 5Vin | SD module power (bridge the IN-OUT pad) |
| GND | All grounds |

The SD module failed on 3V3 because it only received 2.33 V. On 5Vin it read 4.77 V and worked.

## Code
- `pothole_logger_sd_s3/`: current SD card logger (ESP32-S3)
- `pothole_serial_logger/`: earlier ESP32-S2 version

## Build log

### 28 Dec 2026
- On the perfboard, GPS power worked after resoldering. The rest is not tested yet.
- Currently stuck because of my soldering iron; I'll continue after going back to campus.

### 26 Dec 2026
- MPU6050 and GPS working together on the ESP32-S3
- SD card failed on a 2.33 V supply; moved it to 5Vin (4.77 V) and it passed all 4 checks
- Evening: full logger outdoors (`ride_017.csv`), 39 events, 3,900 rows, 13 hit and 26 normal windows, 34 with a position. Hits came from hand taps and walking.

### 24 Dec 2026
- Vest power chain on breadboard: cell output 4.18 V, MT3608 boost adjusted from 15 V to 5.0 V, 5 V confirmed at the rails and ESP32-C3 pin

### 23 Dec 2026
- Moved to the ESP32-S3: alive test passed, 16 MB flash, Wi-Fi scan found 11 to 15 networks

### 8 Dec 2026
- Flash logger with Wi-Fi download saved data windows with GPS fix (ESP32-S2)

### 7 Dec 2026
- GPS time and hit lines with coordinates, outdoor fix

### 6 Dec 2026
- MPU6050 working over I2C with custom register code (ESP32-S2)
- Tap test: soft taps 3.14 to 6.21 m/s², medium taps 5.39 to 28.77; threshold set to 5.0 m/s²

## Who did what
I bought, assembled, wired, soldered, tested and debugged the hardware. **The firmware was written with AI (Claude).**
Teammates handle the Android app, the vision model and the vest design.
