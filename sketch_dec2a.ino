#include <WiFi.h>
#include <Wire.h>
#include <PubSubClient.h>
#include "rgb_lcd.h"
#include "glyphs.h"

constexpr uint8_t SDA_PIN = 4;
constexpr uint8_t SCL_PIN = 5;

const char* WIFI_SSID = "your_wifi_ssid";
const char* WIFI_PASSWORD = "your_wifi_password";
const char* MQTT_HOST = "your_mqtt_broker";
constexpr int MQTT_PORT = 0000; // broker port
const char* TOPIC_TEXT = " "; // broker topic for messages
const char* TOPIC_STATUS = " "; // roker topic for status

rgb_lcd lcd;
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

char mqttClientId[32];
bool ready = false;
unsigned long lastReconnectMs = 0;
unsigned long lastDotMs = 0;
uint8_t dotStep = 3;
String lastText = "";

uint32_t normalizeCodepoint(uint32_t cp) {
  if (cp == 0x2018 || cp == 0x2019) return '\'';
  if (cp == 0x201C || cp == 0x201D) return '"';
  return cp;
}

int16_t toRomByte(uint32_t cp) {
  if (cp >= 0x20 && cp <= 0x7E) return (int16_t)cp;
  if (cp == 0x00B0) return 0xDF; // °
  if (cp == 0x03C0) return 0xF7; // π
  return -1;
}

uint8_t decodeUtf8(const String& text, uint32_t* out) {
  uint8_t count = 0;
  int i = 0;
  const int len = text.length();

  while (i < len && count < 32) {
    const uint8_t lead = (uint8_t)text[i];
    uint32_t cp = 0;
    uint8_t extra = 0;

    if (lead < 0x80) {
      cp = lead;
    } else if ((lead & 0xE0) == 0xC0) {
      cp = lead & 0x1F;
      extra = 1;
    } else if ((lead & 0xF0) == 0xE0) {
      cp = lead & 0x0F;
      extra = 2;
    } else if ((lead & 0xF8) == 0xF0) {
      cp = lead & 0x07;
      extra = 3;
    } else {
      out[count++] = '?';
      i++;
      continue;
    }

    bool valid = true;
    for (uint8_t k = 1; k <= extra; k++) {
      if (i + k >= len || ((uint8_t)text[i + k] & 0xC0) != 0x80) {
        valid = false;
        break;
      }
      cp = (cp << 6) | ((uint8_t)text[i + k] & 0x3F);
    }

    if (!valid) {
      out[count++] = '?';
      i++;
      while (i < len && ((uint8_t)text[i] & 0xC0) == 0x80) i++;
      continue;
    }

    i += extra + 1;
    out[count++] = normalizeCodepoint(cp);
  }

  return count;
}

void renderText(const String& text) {
  uint32_t cps[32];
  const uint8_t count = decodeUtf8(text, cps);

  int8_t glyphSlot[glyphs::COUNT];
  for (uint8_t i = 0; i < glyphs::COUNT; i++) glyphSlot[i] = -1;
  uint8_t usedSlots = 0;

  uint8_t cells[32];
  for (uint8_t i = 0; i < 32; i++) {
    if (i >= count) {
      cells[i] = ' ';
      continue;
    }

    const int16_t rom = toRomByte(cps[i]);
    if (rom >= 0) {
      cells[i] = (uint8_t)rom;
      continue;
    }

    const int idx = glyphs::indexOf(cps[i]);
    if (idx >= 0 && glyphSlot[idx] < 0 && usedSlots < glyphs::SLOTS) {
      lcd.createCharFromProgmem(usedSlots, glyphs::table[idx].bitmap);
      glyphSlot[idx] = (int8_t)usedSlots++;
    }
    cells[i] = (idx >= 0 && glyphSlot[idx] >= 0) ? (uint8_t)glyphSlot[idx] : '?';
  }

  for (uint8_t row = 0; row < 2; row++) {
    lcd.setCursor(0, row);
    for (uint8_t col = 0; col < 16; col++) {
      lcd.write(cells[row * 16 + col]);
    }
  }
}

void showConnecting() {
  lcd.clear();
  lcd.setRGB(255, 255, 0);
  lcd.setCursor(0, 0);
  lcd.print("connessione...");
  dotStep = 3;
  lastDotMs = millis();
}

void animateDots(unsigned long now) {
  if (now - lastDotMs < 300) return;
  lastDotMs = now;
  dotStep = (dotStep + 1) & 3;
  static const char* frames[4] = {"   ", ".  ", ".. ", "..."};
  lcd.setCursor(11, 0);
  lcd.print(frames[dotStep]);
}

void onMqttMessage(char* topic, byte* payload, unsigned int length) {
  if (strcmp(topic, TOPIC_TEXT) != 0) return;
  lastText = "";
  lastText.reserve(length);
  for (unsigned int i = 0; i < length; i++) {
    lastText += (char)payload[i];
  }
  if (ready) renderText(lastText);
}

void connectMqtt() {
  if (mqtt.connect(mqttClientId, TOPIC_STATUS, 0, true, "false")) {
    mqtt.publish(TOPIC_STATUS, "true", true);
    mqtt.subscribe(TOPIC_TEXT, 1);
  }
}

void setup() {
  Wire.begin(SDA_PIN, SCL_PIN);
  lcd.begin(16, 2);
  showConnecting();

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMqttMessage);
  mqtt.setBufferSize(512);
  mqtt.setSocketTimeout(5);
  wifiClient.setConnectionTimeout(5000);

  WiFi.mode(WIFI_STA);
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(mqttClientId, sizeof(mqttClientId), "busyboy-display-%02x%02x%02x", mac[3], mac[4], mac[5]);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD, 0, NULL, true);
}

void loop() {
  const unsigned long now = millis();
  static unsigned long lastWifiRetryMs = 0;

  if (!ready) {
    animateDots(now);

    if (WiFi.status() != WL_CONNECTED) {
      if (lastWifiRetryMs == 0 || now - lastWifiRetryMs >= 10000) {
        lastWifiRetryMs = now;
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD, 0, NULL, true);
      }
    } else {
      lastWifiRetryMs = 0;
      if (mqtt.connected()) {
        mqtt.loop();
        if (mqtt.connected()) {
          ready = true;
          lcd.setRGB(31, 31, 31);
          renderText(lastText);
        }
      } else if (lastReconnectMs == 0 || now - lastReconnectMs >= 3000) {
        lastReconnectMs = now;
        connectMqtt();
      }
    }
    delay(10);
    return;
  }

  if (WiFi.status() != WL_CONNECTED || !mqtt.connected()) {
    ready = false;
    lastWifiRetryMs = 0;
    showConnecting();
    delay(10);
    return;
  }

  mqtt.loop();
  delay(10);
}