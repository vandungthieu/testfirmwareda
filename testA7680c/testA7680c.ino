#include <Arduino.h>

#define SIM_RX 5   // ESP32 RX, nối với TXD của A7680C
#define SIM_TX 4  // ESP32 TX, nối với RXD của A7680C

HardwareSerial simSerial(2);

String sendAT(const String &command, unsigned long timeout = 3000) {
  String response = "";

  Serial.println();
  Serial.print("Gui lenh: ");
  Serial.println(command);

  // Gui lenh sang module SIM
  simSerial.print(command);
  simSerial.print("\r\n");

  unsigned long startTime = millis();

  while (millis() - startTime < timeout) {
    while (simSerial.available()) {
      char c = simSerial.read();
      response += c;
    }
  }

  Serial.println("Phan hoi:");
  Serial.println(response);

  return response;
}

void setup() {
  Serial.begin(115200);
  delay(2000);

  simSerial.begin(115200, SERIAL_8N1, SIM_RX, SIM_TX);
  delay(3000);

  Serial.println("===== ESP32 AUTO TEST A7680C =====");

  // 1. Kiem tra module
  sendAT("AT", 3000);

  // 2. Tat echo cho de doc
  sendAT("ATE0", 3000);

  // 3. Kiem tra thong tin module
  sendAT("ATI", 3000);

  // 4. Kiem tra SIM
  sendAT("AT+CPIN?", 3000);

  // 5. Kiem tra song
  sendAT("AT+CSQ", 3000);

  // 6. Kiem tra dang ky mang 2G/3G
  sendAT("AT+CREG?", 3000);

  // 7. Kiem tra dang ky mang LTE/4G
  sendAT("AT+CEREG?", 3000);

  // 8. Kiem tra nha mang
  sendAT("AT+COPS?", 5000);

  // 9. Cau hinh APN Viettel
  sendAT("AT+CGDCONT=1,\"IP\",\"v-internet\"", 3000);

  // 10. Bat attach du lieu
  sendAT("AT+CGATT=1", 10000);

  // 11. Kiem tra attach
  sendAT("AT+CGATT?", 3000);

  // 12. Kiem tra dia chi IP
  sendAT("AT+CGPADDR=1", 3000);

  Serial.println();
  Serial.println("===== TEST XONG =====");
}

void loop() {
  // Cho phep em van go lenh tay sau khi auto test xong
  while (Serial.available()) {
    simSerial.write(Serial.read());
  }

  while (simSerial.available()) {
    Serial.write(simSerial.read());
  }
}