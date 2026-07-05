#define TINY_GSM_MODEM_A7672X
#define TINY_GSM_RX_BUFFER 1024
// Bo comment dong duoi neu can xem chi tiet lenh AT ma TinyGSM gui.
// #define TINY_GSM_DEBUG Serial

#include <ArduinoJson.h>
#include <HardwareSerial.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <TinyGPS++.h>
#include <TinyGsmClient.h>

// ---------------- PIN CONFIG ----------------
#define SIM_RX 4   // ESP32 RX  <- A7680C TX
#define SIM_TX 5   // ESP32 TX  -> A7680C RX
#define GPS_RX 17  // ESP32 RX  <- NEO-6M TX
#define GPS_TX 16  // ESP32 TX  -> NEO-6M RX
#define BUZZER_PIN 32

// ---------------- SERIAL CONFIG ----------------
const uint32_t SERIAL_BAUD = 115200;
const uint32_t SIM_BAUD = 115200;
const uint32_t GPS_BAUD = 9600;

HardwareSerial simSerial(2);
HardwareSerial gpsSerial(1);

// ---------------- SIM/APN CONFIG ----------------
// Doi APN theo nha mang SIM neu can:
// Viettel: v-internet, Vinaphone: m3-world, Mobifone: m-wap
const char apn[] = "v-internet";
const char gprsUser[] = "";
const char gprsPass[] = "";

// ---------------- MQTT CONFIG ----------------
const char mqttServer[] = "f275e90fe8454aed8c3d90e35c44fc09.s1.eu.hivemq.cloud";
const int mqttPort = 8883;
const char mqttUser[] = "dungthieu123";
const char mqttPass[] = "Dung.tv215547";

// ---------------- DEVICE INFO ----------------
const char DEFAULT_DEVICE_ID[] = "device3";
const char DEFAULT_DEVICE_KEY[] = "413d6b176257eaca25077811bca3217d";

Preferences prefs;
String deviceId;
String deviceKey;

// ---------------- BUZZER CONFIG ----------------
// Ban firmware cu dang dung LOW = bat, HIGH = tat.
const bool BUZZER_ACTIVE_LOW = true;

// ---------------- GPS/MQTT STATE ----------------
TinyGPSPlus gps;
TinyGsm modem(simSerial);
TinyGsmClientSecure gsmClient(modem);
PubSubClient mqtt(gsmClient);

const unsigned long SEND_INTERVAL_MS = 15000;
const unsigned long AUTH_INTERVAL_MS = 60UL * 60UL * 1000UL;
const unsigned long MQTT_RETRY_INTERVAL_MS = 5000;

unsigned long lastSendAt = 0;
unsigned long lastAuthAt = 0;
unsigned long lastMqttRetryAt = 0;
bool cellularDataReady = false;

String deviceTopic() {
  return "device/" + deviceId;
}

String buzzerTopic() {
  return "buzzer/" + deviceId;
}

void setBuzzer(bool enabled) {
  if (BUZZER_ACTIVE_LOW) {
    digitalWrite(BUZZER_PIN, enabled ? LOW : HIGH);
  } else {
    digitalWrite(BUZZER_PIN, enabled ? HIGH : LOW);
  }
}

void loadDeviceInfo() {
  prefs.begin("config", false);
  deviceId = prefs.getString("deviceId", DEFAULT_DEVICE_ID);
  deviceKey = prefs.getString("deviceKey", DEFAULT_DEVICE_KEY);

  prefs.putString("deviceId", deviceId);
  prefs.putString("deviceKey", deviceKey);

  Serial.print("Device ID: ");
  Serial.println(deviceId);
}

void clearSimSerial() {
  while (simSerial.available()) {
    simSerial.read();
  }
}

String sendATCommand(const String& command, unsigned long timeout = 3000) {
  String response;

  clearSimSerial();

  Serial.println();
  Serial.print("AT > ");
  Serial.println(command);

  simSerial.print(command);
  simSerial.print("\r\n");

  unsigned long startTime = millis();
  while (millis() - startTime < timeout) {
    while (simSerial.available()) {
      response += static_cast<char>(simSerial.read());
    }
  }

  Serial.print("AT < ");
  Serial.println(response);
  return response;
}

bool responseOk(const String& response) {
  return response.indexOf("OK") >= 0 || response.indexOf("\r\n0\r\n") >= 0;
}

bool registrationOk(const String& response, const String& prefix) {
  int pos = response.indexOf(prefix);
  if (pos < 0) {
    return false;
  }

  String line = response.substring(pos);
  int end = line.indexOf('\n');
  if (end >= 0) {
    line = line.substring(0, end);
  }

  return line.indexOf(",1") >= 0 || line.indexOf(",5") >= 0;
}

bool waitNetworkRegistration() {
  Serial.println("Waiting for network registration...");

  unsigned long startTime = millis();
  while (millis() - startTime < 90000UL) {
    String creg = sendATCommand("AT+CREG?", 3000);
    String cereg = sendATCommand("AT+CEREG?", 3000);

    if (registrationOk(creg, "+CREG:") || registrationOk(cereg, "+CEREG:")) {
      Serial.println("Network registered");
      return true;
    }

    delay(2000);
  }

  Serial.println("Network registration timeout");
  return false;
}

bool hasIpAddress(const String& response) {
  int pos = response.indexOf("+CGPADDR:");
  if (pos < 0) {
    return false;
  }

  String line = response.substring(pos);
  int end = line.indexOf('\n');
  if (end >= 0) {
    line = line.substring(0, end);
  }

  return line.indexOf(".") >= 0 && line.indexOf("0.0.0.0") < 0;
}

bool isCellularDataReady() {
  String attach = sendATCommand("AT+CGATT?", 3000);
  if (attach.indexOf("+CGATT: 1") < 0 && attach.indexOf("+CGATT:1") < 0) {
    return false;
  }

  String ip = sendATCommand("AT+CGPADDR=1", 3000);
  return hasIpAddress(ip);
}

void configureMqttSsl() {
  Serial.println("Configuring MQTT TLS context...");

  // Cac lenh nay cau hinh SSL context 0, dung boi TinyGSM khi mo CCHOPEN.
  // Mot so firmware A76xx khong ho tro du moi tham so, nen khong fail neu tra ERROR.
  sendATCommand("AT+CSSLCFG=\"sslversion\",0,3", 3000);
  sendATCommand("AT+CSSLCFG=\"authmode\",0,0", 3000);
  sendATCommand("AT+CSSLCFG=\"ignorelocaltime\",0,1", 3000);
  sendATCommand("AT+CSSLCFG=\"enableSNI\",0,1", 3000);

  String sniCommand = String("AT+CSSLCFG=\"sni\",0,\"") + mqttServer + "\"";
  sendATCommand(sniCommand, 3000);
}

bool connectCellularNetwork() {
  Serial.println("Starting A7680C modem...");

  if (!responseOk(sendATCommand("AT", 3000))) {
    Serial.println("A7680C does not respond to AT");
    return false;
  }

  sendATCommand("ATE0", 3000);
  sendATCommand("ATI", 3000);

  String sim = sendATCommand("AT+CPIN?", 3000);
  if (sim.indexOf("READY") < 0) {
    Serial.println("SIM is not ready");
    return false;
  }

  sendATCommand("AT+CSQ", 3000);
  if (!waitNetworkRegistration()) {
    return false;
  }
  sendATCommand("AT+COPS?", 5000);

  Serial.print("Connecting APN: ");
  Serial.println(apn);

  String pdpCommand = String("AT+CGDCONT=1,\"IP\",\"") + apn + "\"";
  if (!responseOk(sendATCommand(pdpCommand, 3000))) {
    Serial.println("Set APN failed");
    return false;
  }

  if (!responseOk(sendATCommand("AT+CGATT=1", 10000))) {
    Serial.println("Attach data failed");
    return false;
  }

  sendATCommand("AT+CGACT=1,1", 10000);
  sendATCommand("AT+CDNSCFG=\"8.8.8.8\",\"8.8.4.4\"", 3000);

  if (!isCellularDataReady()) {
    Serial.println("APN connection failed");
    cellularDataReady = false;
    return false;
  }

  Serial.println("Cellular data connected");
  cellularDataReady = true;
  return true;
}

void onMqttMessage(char* topic, byte* payload, unsigned int length) {
  String message;
  message.reserve(length);
  for (unsigned int i = 0; i < length; i++) {
    message += static_cast<char>(payload[i]);
  }

  Serial.print("MQTT message [");
  Serial.print(topic);
  Serial.print("]: ");
  Serial.println(message);

  if (String(topic) != buzzerTopic()) {
    return;
  }

  StaticJsonDocument<128> doc;
  DeserializationError error = deserializeJson(doc, message);
  if (error) {
    Serial.print("JSON parse failed: ");
    Serial.println(error.c_str());
    return;
  }

  const char* action = doc["action"];
  if (!action) {
    return;
  }

  if (strcmp(action, "on") == 0) {
    setBuzzer(true);
    Serial.println("Buzzer ON");
  } else if (strcmp(action, "off") == 0) {
    setBuzzer(false);
    Serial.println("Buzzer OFF");
  }
}

bool connectMqtt() {
  if (!cellularDataReady || !isCellularDataReady()) {
    Serial.println("Cellular data is not ready, reconnecting APN...");
    connectCellularNetwork();
  }

  if (!cellularDataReady) {
    return false;
  }

  configureMqttSsl();

  Serial.print("Connecting MQTT as ");
  Serial.println(deviceId);

  if (!mqtt.connect(deviceId.c_str(), mqttUser, mqttPass)) {
    Serial.print("MQTT connect failed, state=");
    Serial.println(mqtt.state());
    return false;
  }

  String topic = buzzerTopic();
  mqtt.subscribe(topic.c_str());

  Serial.println("MQTT connected");
  Serial.print("Subscribed: ");
  Serial.println(topic);
  return true;
}

void ensureMqttConnected() {
  if (mqtt.connected()) {
    return;
  }

  unsigned long now = millis();
  if (now - lastMqttRetryAt < MQTT_RETRY_INTERVAL_MS) {
    return;
  }
  lastMqttRetryAt = now;

  connectMqtt();
}

void readGpsStream() {
  while (gpsSerial.available() > 0) {
    gps.encode(gpsSerial.read());
  }
}

bool gpsHasFreshLocation() {
  return gps.location.isValid() && gps.location.age() < 5000;
}

void publishGpsData() {
  unsigned long now = millis();
  if (now - lastSendAt < SEND_INTERVAL_MS) {
    return;
  }
  lastSendAt = now;

  if (!mqtt.connected()) {
    Serial.println("Skip publish: MQTT is not connected");
    return;
  }

  if (!gpsHasFreshLocation()) {
    Serial.print("Waiting GPS fix. Satellites: ");
    Serial.println(gps.satellites.isValid() ? gps.satellites.value() : 0);
    return;
  }

  double lat = gps.location.lat();
  double lng = gps.location.lng();
  double speed = gps.speed.isValid() ? gps.speed.kmph() : 0.0;

  StaticJsonDocument<256> doc;
  JsonObject location = doc.createNestedObject("location");
  location["lat"] = lat;
  location["lng"] = lng;
  doc["speed"] = speed;

  bool includeAuth = lastAuthAt == 0 || now - lastAuthAt >= AUTH_INTERVAL_MS;
  if (includeAuth) {
    doc["deviceKey"] = deviceKey;
  }

  char payload[256];
  size_t payloadSize = serializeJson(doc, payload);

  String topic = deviceTopic();
  bool ok = mqtt.publish(
    topic.c_str(),
    reinterpret_cast<const uint8_t*>(payload),
    static_cast<unsigned int>(payloadSize)
  );

  Serial.print("Publish ");
  Serial.print(topic);
  Serial.print(": ");
  Serial.println(ok ? payload : "failed");

  if (ok && includeAuth) {
    lastAuthAt = now;
  }
}

void setup() {
  Serial.begin(SERIAL_BAUD);
  delay(500);

  pinMode(BUZZER_PIN, OUTPUT);
  setBuzzer(false);

  loadDeviceInfo();

  gpsSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_RX, GPS_TX);
  simSerial.begin(SIM_BAUD, SERIAL_8N1, SIM_RX, SIM_TX);

  mqtt.setServer(mqttServer, mqttPort);
  mqtt.setCallback(onMqttMessage);
  mqtt.setBufferSize(384);
  mqtt.setKeepAlive(60);
  mqtt.setSocketTimeout(30);

  connectCellularNetwork();
  connectMqtt();
}

void loop() {
  readGpsStream();
  ensureMqttConnected();
  mqtt.loop();
  publishGpsData();
}
