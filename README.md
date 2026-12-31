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

## Who did what
I bought, assembled, wired, soldered, tested and debugged the hardware. **The firmware was written with AI (Claude).**
Teammates handle the Android app, the vision model and the vest design.
