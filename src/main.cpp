#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <DHT.h>

// ================= CẤU HÌNH PHẦN CỨNG (GPIO) =================
#define PIN_MQ2_ANALOG   34  // Chân ADC1_CH6 (An toàn khi dùng Wi-Fi)
#define PIN_DHT22        15  // Cảm biến nhiệt độ - độ ẩm
#define DHTTYPE          DHT22

#define PIN_BUZZER       18  // Còi cảnh báo
#define PIN_RELAY_FAN    19  // Relay điều khiển quạt hút / thông gió
#define PIN_LED_ALARM    21  // LED Đỏ - Cảnh báo cháy/khói
#define PIN_LED_SAFE     22  // LED Xanh - Trạng thái an toàn

// --- IC Dịch Bit 74HC595 Mở Rộng 8 Kênh Chấp Hành Phân Vùng ---
#define PIN_595_DS       25  // Data Serial (Chân 14 của 74HC595)
#define PIN_595_SHCP     26  // Shift Clock (Chân 11 của 74HC595)
#define PIN_595_STCP     27  // Storage / Latch Clock (Chân 12 của 74HC595)

// ================= CẤU HÌNH MẠNG & MQTT =================
const char* WIFI_SSID     = "Wokwi-GUEST";
const char* WIFI_PASSWORD = "";

const char* MQTT_BROKER   = "broker.hivemq.com";
const int   MQTT_PORT     = 1883;
const char* MQTT_CLIENT_ID_PREFIX = "ESP32_BaoKhoi_N13_";

// Các MQTT Topics (Namespace riêng biệt cho Nhóm 13)
const char* TOPIC_TELEMETRY = "iot/n13_baokhoi/telemetry";
const char* TOPIC_ALERT     = "iot/n13_baokhoi/alert";
const char* TOPIC_STATUS    = "iot/n13_baokhoi/status";
const char* TOPIC_CMD_FAN   = "iot/n13_baokhoi/cmd/fan";
const char* TOPIC_CMD_BUZZ  = "iot/n13_baokhoi/cmd/buzzer";
const char* TOPIC_CMD_SET   = "iot/n13_baokhoi/cmd/threshold";
const char* TOPIC_CMD_MASK  = "iot/n13_baokhoi/cmd/mask";

// ================= BIẾN TRẠNG THÁI & NGƯỠNG =================
DHT dht(PIN_DHT22, DHTTYPE);
WiFiClient espClient;
PubSubClient mqttClient(espClient);

int   thresholdSmokePpm  = 400;   // Ngưỡng nồng độ khói mặc định (PPM)
float thresholdTemp      = 55.0;  // Ngưỡng nhiệt độ cao bất thường (°C)

bool isAlarmActive       = false;
bool isBuzzerMuted       = false;
bool fanManualOverride   = false;
bool fanManualState      = false;

// Trạng thái 74HC595 (8 bits output: Q0 - Q7)
// Q0: Van xả nước chữa cháy Sprinkler (Relay)
// Q1: Rơ-le Cắt nguồn điện an toàn (Relay)
// Q2: Đèn chỉ dẫn thoát hiểm khẩn cấp (Exit LED)
// Q3: Đèn chớp cảnh báo (Strobe LED)
// Q4: Thanh đo khói Bar 1 (50 - 200 PPM - Xanh)
// Q5: Thanh đo khói Bar 2 (200 - 350 PPM - Vàng)
// Q6: Thanh đo khói Bar 3 (350 - 500 PPM - Cam)
// Q7: Thanh đo khói Bar 4 (> 500 PPM - Đỏ khẩn cấp)
byte current595Mask      = 0x00;
bool maskManualOverride  = false;
bool forceTelemetry      = false;

unsigned long lastTelemetryTime        = 0;
const unsigned long TELEMETRY_INTERVAL = 2000; // Gửi dữ liệu mỗi 2 giây
unsigned long lastDhtTime              = 0;    // Chu kỳ đọc DHT22 (phần cứng 0.5Hz)
unsigned long lastBuzzerToggle         = 0;
unsigned long lastWifiAttempt          = 0;
unsigned long lastMqttAttempt          = 0;

bool buzzerToneState = false;
float currentTemp    = 28.0;
float currentHum     = 60.0;

// Xuất dữ liệu dịch bit ra 74HC595 (chỉ shiftOut khi giá trị thay đổi hoặc force)
void update74HC595(byte mask, bool force = false) {
    if (mask == current595Mask && !force) return;
    current595Mask = mask;
    digitalWrite(PIN_595_STCP, LOW);
    shiftOut(PIN_595_DS, PIN_595_SHCP, MSBFIRST, mask);
    digitalWrite(PIN_595_STCP, HIGH);
}

// Đọc trung bình 4 mẫu ADC1 giúp giảm nhiễu và ước tính nồng độ khói (PPM)
float readSmokePpm(int& outRawAdc) {
    long sum = 0;
    for (int i = 0; i < 4; i++) {
        sum += analogRead(PIN_MQ2_ANALOG);
    }
    outRawAdc = sum / 4;
    return (outRawAdc / 4095.0f) * 1000.0f;
}

// Xử lý còi báo động nhấp nháy (Buzzer Beep)
void handleBuzzer() {
    if (isAlarmActive && !isBuzzerMuted) {
        unsigned long currentMillis = millis();
        if (currentMillis - lastBuzzerToggle >= 250) { // Đảo trạng thái mỗi 250ms
            lastBuzzerToggle = currentMillis;
            buzzerToneState = !buzzerToneState;
            if (buzzerToneState) {
                tone(PIN_BUZZER, 2000); // 2kHz
            } else {
                noTone(PIN_BUZZER);
            }
        }
    } else if (buzzerToneState) {
        buzzerToneState = false;
        noTone(PIN_BUZZER);
    }
}

// Gửi cảnh báo khẩn cấp (Event Alert) lên MQTT
void publishAlert(const char* reason, float smokePpm, float temp) {
    StaticJsonDocument<256> doc;
    doc["event"]       = "FIRE_SMOKE_ALARM";
    doc["level"]       = "CRITICAL";
    doc["reason"]      = reason;
    doc["smoke_ppm"]   = round(smokePpm * 10) / 10.0;
    doc["temperature"] = round(temp * 10) / 10.0;
    doc["fan_status"]  = "ON";
    doc["mask"]        = current595Mask;
    doc["timestamp"]   = millis();

    char buffer[256];
    serializeJson(doc, buffer);
    mqttClient.publish(TOPIC_ALERT, buffer, false); // false: không retain để tránh báo động giả
    Serial.printf("[ALERT PUBLISHED] %s\n", buffer);
}

// Xử lý lệnh nhận được từ Tầng 3/4 (Downlink Command)
void mqttCallback(char* topic, byte* payload, unsigned int length) {
    char message[256];
    if (length >= sizeof(message)) length = sizeof(message) - 1;
    memcpy(message, payload, length);
    message[length] = '\0';

    Serial.printf("[MQTT RECEIVED] Topic: %s | Payload: %s\n", topic, message);

    // 1. Lệnh điều khiển quạt hút
    if (strcmp(topic, TOPIC_CMD_FAN) == 0) {
        if (strcmp(message, "ON") == 0) {
            fanManualOverride = true;
            fanManualState    = true;
            digitalWrite(PIN_RELAY_FAN, HIGH);
            forceTelemetry    = true;
            Serial.println("[CMD] Quat duoc bat thu cong (MANUAL ON)");
        } else if (strcmp(message, "OFF") == 0) {
            fanManualOverride = true;
            fanManualState    = false;
            digitalWrite(PIN_RELAY_FAN, LOW);
            forceTelemetry    = true;
            Serial.println("[CMD] Quat duoc tat thu cong (MANUAL OFF)");
        } else if (strcmp(message, "AUTO") == 0) {
            fanManualOverride = false;
            forceTelemetry    = true;
            Serial.println("[CMD] Chuyen quat ve che do TU DONG (AUTO)");
        }
    }
    // 2. Lệnh tắt còi báo động (MUTE / UNMUTE)
    else if (strcmp(topic, TOPIC_CMD_BUZZ) == 0) {
        if (strcmp(message, "MUTE") == 0 || strcmp(message, "OFF") == 0) {
            isBuzzerMuted   = true;
            buzzerToneState = false;
            noTone(PIN_BUZZER);
            forceTelemetry  = true;
            Serial.println("[CMD] Coi da duoc tat (MUTED)");
        } else if (strcmp(message, "UNMUTE") == 0 || strcmp(message, "ON") == 0) {
            isBuzzerMuted  = false;
            forceTelemetry = true;
            Serial.println("[CMD] Coi duoc bat lai");
        }
    }
    // 3. Lệnh cập nhật ngưỡng cảnh báo
    else if (strcmp(topic, TOPIC_CMD_SET) == 0) {
        StaticJsonDocument<256> doc;
        DeserializationError err = deserializeJson(doc, message);
        if (!err) {
            if (doc.containsKey("smoke_threshold")) {
                int newSmoke = doc["smoke_threshold"];
                if (newSmoke >= 50 && newSmoke <= 1000) {
                    thresholdSmokePpm = newSmoke;
                    forceTelemetry    = true;
                    Serial.printf("[CMD] Cap nhat nguong khoi: %d PPM\n", thresholdSmokePpm);
                }
            }
            if (doc.containsKey("temp_threshold")) {
                float newTemp = doc["temp_threshold"];
                if (newTemp >= 30.0f && newTemp <= 100.0f) {
                    thresholdTemp  = newTemp;
                    forceTelemetry = true;
                    Serial.printf("[CMD] Cap nhat nguong nhiet: %.1f C\n", thresholdTemp);
                }
            }
        }
    }
    // 4. Lệnh điều khiển trực tiếp 74HC595 qua Bitmask (Mở Rộng Phân Vùng)
    else if (strcmp(topic, TOPIC_CMD_MASK) == 0) {
        if (strcmp(message, "ALL_ON") == 0 || strcmp(message, "255") == 0 || strcmp(message, "0xFF") == 0) {
            maskManualOverride = true;
            update74HC595(0xFF, true); // Kích hoạt toàn bộ 8 kênh khẩn cấp
            forceTelemetry = true;
            Serial.println("[CMD 74HC595] Kich hoat dong loat toan bo 8 kenh (0xFF)");
        } else if (strcmp(message, "CLEAR") == 0 || strcmp(message, "0") == 0 || strcmp(message, "0x00") == 0) {
            maskManualOverride = true;
            update74HC595(0x00, true); // Tắt toàn bộ 8 kênh
            forceTelemetry = true;
            Serial.println("[CMD 74HC595] Tat toan bo 8 kenh (0x00)");
        } else if (strcmp(message, "AUTO") == 0) {
            maskManualOverride = false;
            forceTelemetry = true;
            Serial.println("[CMD 74HC595] Chuyen 74HC595 ve tu dong theo cam bien");
        } else {
            int val = atoi(message);
            if (val >= 0 && val <= 255) {
                maskManualOverride = true;
                update74HC595((byte)val, true);
                forceTelemetry = true;
                Serial.printf("[CMD 74HC595] Cap nhat bitmask: 0x%02X (%d)\n", val, val);
            }
        }
    }
}

// Kết nối WiFi ban đầu (chỉ block nhẹ lúc setup)
void connectWiFiInitial() {
    Serial.print("Connecting to WiFi: ");
    Serial.println(WIFI_SSID);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
        delay(500);
        Serial.print(".");
        attempts++;
    }
    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("\nWiFi connected! IP address: ");
        Serial.println(WiFi.localIP());
    } else {
        Serial.println("\nWiFi connection failed! Will retry in loop.");
    }
}

// Kết nối lại WiFi không chặn luồng (non-blocking)
void maintainWiFi() {
    if (WiFi.status() == WL_CONNECTED) return;
    unsigned long now = millis();
    if (now - lastWifiAttempt >= 5000) {
        lastWifiAttempt = now;
        Serial.println("[WIFI] Mat ket noi, dang thu ket noi lai...");
        WiFi.disconnect();
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    }
}

// Kết nối MQTT Broker không chặn luồng (kèm LWT báo OFFLINE khi mất kết nối)
void maintainMQTT() {
    if (WiFi.status() != WL_CONNECTED || mqttClient.connected()) return;
    unsigned long now = millis();
    if (now - lastMqttAttempt < 3000) return;
    lastMqttAttempt = now;

    Serial.print("Attempting MQTT connection to ");
    Serial.print(MQTT_BROKER);
    Serial.print("...");

    String clientId = String(MQTT_CLIENT_ID_PREFIX) + String(random(0xffff), HEX);
    // Cấu hình LWT (Last Will and Testament): Tự động gửi "OFFLINE" nếu ESP32 ngắt kết nối đột ngột
    if (mqttClient.connect(clientId.c_str(), nullptr, nullptr, TOPIC_STATUS, 0, true, "OFFLINE")) {
        Serial.println(" CONNECTED!");
        mqttClient.publish(TOPIC_STATUS, "ONLINE", true);
        mqttClient.subscribe(TOPIC_CMD_FAN);
        mqttClient.subscribe(TOPIC_CMD_BUZZ);
        mqttClient.subscribe(TOPIC_CMD_SET);
        mqttClient.subscribe(TOPIC_CMD_MASK);
        forceTelemetry = true;
        Serial.printf("Subscribed to: %s, %s, %s, %s\n", TOPIC_CMD_FAN, TOPIC_CMD_BUZZ, TOPIC_CMD_SET, TOPIC_CMD_MASK);
    } else {
        Serial.print(" Failed, rc=");
        Serial.print(mqttClient.state());
        Serial.println(". Retrying in 3s...");
    }
}

void setup() {
    Serial.begin(115200);
    delay(500);
    Serial.println("==================================================");
    Serial.println("  HE THONG BAO KHOI & CANH BAO SOM (DE TAI 4)");
    Serial.println("  + MODULE PHAN VUNG 74HC595 (8 OUTPUTS)");
    Serial.println("  ESP32 - Wokwi Simulation Ready");
    Serial.println("==================================================");

    pinMode(PIN_MQ2_ANALOG, INPUT);
    pinMode(PIN_BUZZER, OUTPUT);
    pinMode(PIN_RELAY_FAN, OUTPUT);
    pinMode(PIN_LED_ALARM, OUTPUT);
    pinMode(PIN_LED_SAFE, OUTPUT);

    pinMode(PIN_595_DS, OUTPUT);
    pinMode(PIN_595_SHCP, OUTPUT);
    pinMode(PIN_595_STCP, OUTPUT);

    digitalWrite(PIN_RELAY_FAN, LOW);
    digitalWrite(PIN_LED_ALARM, LOW);
    digitalWrite(PIN_LED_SAFE, HIGH);
    noTone(PIN_BUZZER);

    // 74HC595 ban đầu: Bật đèn thoát hiểm (Bit 2)
    update74HC595(0b00000100, true);

    dht.begin();

    mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
    mqttClient.setCallback(mqttCallback);
    mqttClient.setBufferSize(512);
    mqttClient.setKeepAlive(10); // Phát hiện rớt mạng nhanh hơn (10 giây)

    connectWiFiInitial();
}

void loop() {
    // 1. Duy trì kết nối Wi-Fi & MQTT không chặn luồng
    maintainWiFi();
    maintainMQTT();
    if (mqttClient.connected()) {
        mqttClient.loop();
    }

    unsigned long currentMillis = millis();

    // 2. Đọc cảm biến MQ-2 (lấy trung bình 4 mẫu chống nhiễu)
    int rawAnalog = 0;
    float smokePpm = readSmokePpm(rawAnalog);

    // 3. Đọc cảm biến DHT22 theo chu kỳ 2 giây (đúng đặc tả 0.5Hz)
    if (currentMillis - lastDhtTime >= 2000 || lastDhtTime == 0) {
        lastDhtTime = currentMillis;
        float t = dht.readTemperature();
        float h = dht.readHumidity();
        if (!isnan(t)) currentTemp = t;
        if (!isnan(h)) currentHum  = h;
    }
    float temperature = currentTemp;
    float humidity    = currentHum;

    // ================= LOGIC TỰ ĐỘNG (AUTOMATION RULES) =================
    bool fireOrSmokeDetected = (smokePpm >= thresholdSmokePpm) || (temperature >= thresholdTemp);

    if (fireOrSmokeDetected) {
        if (!isAlarmActive) {
            isAlarmActive  = true;
            isBuzzerMuted  = false; // Bật còi khi có sự kiện báo động mới
            forceTelemetry = true;  // Cập nhật Dashboard ngay lập tức

            const char* reason = (smokePpm >= thresholdSmokePpm && temperature >= thresholdTemp)
                ? "CANH BAO KEP: Khoi va Nhiet do deu vuot nguong!"
                : ((smokePpm >= thresholdSmokePpm) ? "Nong do khoi vuot nguong!" : "Nhiet do qua cao!");

            if (mqttClient.connected()) {
                publishAlert(reason, smokePpm, temperature);
            }
        }

        digitalWrite(PIN_LED_ALARM, HIGH);
        digitalWrite(PIN_LED_SAFE, LOW);

        if (!fanManualOverride) {
            digitalWrite(PIN_RELAY_FAN, HIGH);
        }
    } else {
        if (isAlarmActive) {
            isAlarmActive  = false;
            isBuzzerMuted  = false;
            forceTelemetry = true; // Cập nhật Dashboard ngay lập tức
            Serial.println("[INFO] Moi truong da tro lai an toan.");
        }

        digitalWrite(PIN_LED_ALARM, LOW);
        digitalWrite(PIN_LED_SAFE, HIGH);

        if (!fanManualOverride) {
            digitalWrite(PIN_RELAY_FAN, LOW);
        }
    }

    if (fanManualOverride) {
        digitalWrite(PIN_RELAY_FAN, fanManualState ? HIGH : LOW);
    }

    // ================= LOGIC ĐIỀU KHIỂN 74HC595 (PHÂN VÙNG MỞ RỘNG) =================
    if (!maskManualOverride) {
        byte autoMask = 0x00;

        // Thanh đo mức khói 4 cấp độ (Bits 4 - 7):
        if (smokePpm >= 50)  autoMask |= (1 << 4); // Bar 1 (Xanh)
        if (smokePpm >= 200) autoMask |= (1 << 5); // Bar 2 (Vàng)
        if (smokePpm >= 350) autoMask |= (1 << 6); // Bar 3 (Cam)
        if (smokePpm >= 500) autoMask |= (1 << 7); // Bar 4 (Đỏ khẩn cấp)

        // Phân vùng chữa cháy & an toàn (Bits 0 - 3):
        if (fireOrSmokeDetected) {
            autoMask |= (1 << 0); // Q0: Mở van xả nước chữa cháy
            autoMask |= (1 << 1); // Q1: Kích hoạt rơ-le ngắt điện
            autoMask |= (1 << 2); // Q2: Bật đèn chỉ dẫn lối thoát hiểm
            autoMask |= (1 << 3); // Q3: Bật đèn chớp cảnh báo
        } else {
            autoMask |= (1 << 2); // Bình thường: Duy trì đèn chỉ dẫn lối thoát hiểm
        }

        update74HC595(autoMask);
    }

    handleBuzzer();

    // ================= GỬI DỮ LIỆU TELEMETRY ĐỊNH KỲ HOẶC TỨC THỜI =================
    if (mqttClient.connected() && (forceTelemetry || (currentMillis - lastTelemetryTime >= TELEMETRY_INTERVAL))) {
        lastTelemetryTime = currentMillis;
        forceTelemetry    = false;

        StaticJsonDocument<350> doc;
        doc["smoke_ppm"]    = round(smokePpm * 10) / 10.0;
        doc["raw_adc"]      = rawAnalog;
        doc["temperature"]  = round(temperature * 10) / 10.0;
        doc["humidity"]     = round(humidity * 10) / 10.0;
        doc["alarm_state"]  = isAlarmActive ? "CRITICAL" : "NORMAL";
        doc["fan_state"]    = digitalRead(PIN_RELAY_FAN) ? "ON" : "OFF";
        doc["buzzer_state"] = (isAlarmActive && !isBuzzerMuted) ? "ON" : "OFF";
        doc["mode"]         = fanManualOverride ? "MANUAL" : "AUTO";
        doc["smoke_th"]     = thresholdSmokePpm;
        doc["temp_th"]      = thresholdTemp;
        doc["output_mask"]  = current595Mask;

        char hexBuf[8];
        snprintf(hexBuf, sizeof(hexBuf), "0x%02X", current595Mask);
        doc["mask_hex"] = hexBuf;

        char buffer[350];
        serializeJson(doc, buffer);
        mqttClient.publish(TOPIC_TELEMETRY, buffer);

        Serial.printf("[TELEMETRY] Smoke: %.1f PPM | Temp: %.1f C | Mask: 0x%02X | Fan: %s | Alarm: %s\n",
            smokePpm, temperature, current595Mask,
            digitalRead(PIN_RELAY_FAN) ? "ON" : "OFF",
            isAlarmActive ? "YES" : "NO"
        );
    }

    delay(10);
}
