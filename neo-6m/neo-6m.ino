#include <TinyGPS++.h>

TinyGPSPlus gps;
HardwareSerial gpsSerial(2);

#define GPS_RX 17
#define GPS_TX 16

void setup() {
  Serial.begin(115200);

  gpsSerial.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);

  Serial.println("Dang doc du lieu GPS...");
}

void loop() {
  while (gpsSerial.available() > 0) {
    gps.encode(gpsSerial.read());

    if (gps.location.isUpdated()) {
      Serial.print("Lat: ");
      Serial.println(gps.location.lat(), 6);

      Serial.print("Lng: ");
      Serial.println(gps.location.lng(), 6);

      Serial.print("Speed km/h: ");
      Serial.println(gps.speed.kmph());
    }
  }
}