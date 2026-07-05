#define BUZZER_PIN 32

void setup() {
  pinMode(BUZZER_PIN, OUTPUT);
}

void loop() {
  // Tao am 2000Hz bang cach dao chan lien tuc
  for (int i = 0; i < 1000; i++) {
    digitalWrite(BUZZER_PIN, HIGH);
    delayMicroseconds(250);
    digitalWrite(BUZZER_PIN, LOW);
    delayMicroseconds(250);
  }

  delay(500);
}