# Build log

## 28 Dec 2026
- On the perfboard, GPS power worked after resoldering. The rest is not tested yet.
- Currently stuck because of my soldering iron; I'll continue after going back to campus.

<img src="photos/1798722566290_image.png" width="400" alt="Perfboard with the header pins soldered">
<img src="photos/1798722569060_image.png" width="400" alt="ESP32-S3, MPU6050 and GPS module on the perfboard">
<img src="photos/1798722574074_image.png" width="400" alt="Wiring on the underside of the perfboard">

## 26 Dec 2026
- MPU6050 and GPS working together on the ESP32-S3
- SD card debug (done with AI guidance):
  - Problem: the card kept failing to mount and format
  - Measured: the module got only 2.33 V at the card when fed from 3V3, because its onboard regulator needs a 5 V input
  - Second fault: the S3 board's 5Vin pin was dead, so I bridged its IN-OUT solder pad
  - Result: 5Vin read 4.77 V, and after a format all 4 SD checks passed
- Evening: full logger outdoors (`ride_017.csv`), 39 events, 3,900 rows, 13 hit and 26 normal windows, 34 with a position. Hits came from hand taps and walking.

<img src="photos/1798722551830_image.png" width="400" alt="Breadboard with GPS antenna and sensors">

## 23 Dec 2026
- Moved to the ESP32-S3: alive test passed, 16 MB flash, Wi-Fi scan found 11 to 15 networks

## 8 Dec 2026
- Flash logger with Wi-Fi download saved data windows with GPS fix (ESP32-S2)

## 7 Dec 2026
- GPS time and hit lines with coordinates, outdoor fix

## 6 Dec 2026
- MPU6050 working over I2C with custom register code (ESP32-S2)
- Tap test: soft taps 3.14 to 6.21 m/s², medium taps 5.39 to 28.77; threshold set to 5.0 m/s²

<img src="photos/1798722537876_image.png" width="400" alt="MPU6050 wired to the ESP32-S2 on a breadboard">
