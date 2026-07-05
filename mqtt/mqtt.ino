#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>

// WiFi
const char ssid[] = "Nguyen Thanh Huyen";
const char wifiPass[] = "Huyen1978";

// MQTT HiveMQ Cloud
const char mqttServer[] = "f275e90fe8454aed8c3d90e35c44fc09.s1.eu.hivemq.cloud";
const int mqttPort = 8883;
const char mqttUser[] = "dungthieu123";
const char mqttPass[] = "Dung.tv215547";

// MQTT topic test
const char topicPub[] = "esp32/test";
const char topicSub[] = "esp32/control";

WiFiClientSecure espClient;
PubSubClient mqttClient(espClient);

unsigned long lastPublish = 0;

void connectWiFi() {
  Serial.print("Dang ket noi WiFi: ");
  Serial.println(ssid);

  WiFi.begin(ssid, wifiPass);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("Da ket noi WiFi");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  Serial.print("Nhan MQTT topic: ");
  Serial.println(topic);

  Serial.print("Noi dung: ");
  for (int i = 0; i < length; i++) {
    Serial.print((char)payload[i]);
  }
  Serial.println();
}

void connectMQTT() {
  while (!mqttClient.connected()) {
    Serial.print("Dang ket noi MQTT... ");

    String clientId = "ESP32Client-";
    clientId += String(random(0xffff), HEX);

    if (mqttClient.connect(clientId.c_str(), mqttUser, mqttPass)) {
      Serial.println("Thanh cong");

      mqttClient.subscribe(topicSub);
      Serial.print("Da subscribe topic: ");
      Serial.println(topicSub);

      mqttClient.publish(topicPub, "ESP32 da ket noi MQTT");
    } else {
      Serial.print("That bai, rc=");
      Serial.print(mqttClient.state());
      Serial.println(" thu lai sau 5 giay");

      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  connectWiFi();

  // Chi dung de test nhanh TLS, bo qua kiem tra chung chi
  // Khi lam san pham that nen dung root CA certificate
  espClient.setInsecure();

  mqttClient.setServer(mqttServer, mqttPort);
  mqttClient.setCallback(mqttCallback);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }

  if (!mqttClient.connected()) {
    connectMQTT();
  }

  mqttClient.loop();

  if (millis() - lastPublish > 5000) {
    lastPublish = millis();

    String message = "Hello MQTT from ESP32";
    mqttClient.publish(topicPub, message.c_str());

    Serial.print("Da gui: ");
    Serial.println(message);
  }
}