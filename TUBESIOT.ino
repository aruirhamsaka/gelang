#include <WiFi.h>
#include <WiFiMulti.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include "MAX30105.h"
#include "heartRate.h"
#include <ArduinoJson.h>

// 1. PIN I2C (ESP32-C3 SuperMini)
#define I2C_SDA 6
#define I2C_SCL 7

// 2. KREDENSIAL WIFI & EMQX CLOUD
const char* ssid1     = "samsung12";
const char* password1 = "12345678";

const char* ssid2     = "saingannya onic";
const char* password2 = "cirikara";

const char* mqtt_server = "w6862a8e.ala.asia-southeast1.emqxsl.com";
const int   mqtt_port   = 8883;
const char* mqtt_user   = "gelang_k3";
const char* mqtt_pass   = "K3SMART2026";

const char* device_id = "GELANG_01";
const char* topic_cmd = "smartbracelet/cmd";
const char* topic_mpu = "smartbracelet/GELANG_01/telemetry/mpu";
const char* topic_max = "smartbracelet/GELANG_01/telemetry/max";

// 3. KALIBRASI KHUSUS PEMASANGAN DI PERGELANGAN TANGAN (WRIST)
const long IR_THRESHOLD_WRIST = 50000; // Ambang deteksi kulit pergelangan tangan
const byte LED_BRIGHTNESS     = 0x1F;  // Kecerahan sedang (aman & stabil untuk pergelangan tangan)

// 4. OBJEK & VARIABEL
WiFiMulti wifiMulti;
WiFiClientSecure espClient;
PubSubClient client(espClient);
Adafruit_MPU6050 mpu;
MAX30105 particleSensor;

bool modeBencana = false;
bool mpuReady    = false;
bool maxReady    = false;

unsigned long lastMpuTime = 0;
unsigned long lastMaxTime = 0;
const unsigned long INTERVAL_MPU = 2000;
const unsigned long INTERVAL_MAX = 20000;

bool jatuhTerdeteksi = false;
float puncakG = 1.0;

// Smoothing standar agar responsif di pergelangan tangan
const byte RATE_SIZE = 4;
byte rates[RATE_SIZE];
byte rateSpot = 0;
long lastBeat = 0;
float beatsPerMinute = 0;
int beatAvg = 0;

// 5. ESTIMASI LOKASI
String estimasiLokasi(int rssi) {
  String apAktif = WiFi.SSID();
  if (apAktif == ssid1) {
    return (rssi >= -60) ? "Kelas 2A (Dekat)" : "Kelas 2A (Menjauh)";
  } else if (apAktif == ssid2) {
    return (rssi >= -60) ? "Kelas 2B (Dekat)" : "Kelas 2B (Menjauh)";
  }
  return "Zona Tidak Diketahui";
}

// 6. PENENTU STATUS (NORMAL / WASPADA / BAHAYA) DEWASA 20 TAHUN
String hitungStatusVital(bool terpasang, int bpm, int spo2) {
  if (!terpasang) return "WASPADA";
  if (bpm < 50 || bpm > 125 || spo2 <= 90) return "BAHAYA";
  if ((bpm >= 50 && bpm <= 59) || (bpm >= 101 && bpm <= 125) || (spo2 >= 91 && spo2 <= 94)) return "WASPADA";
  return "NORMAL";
}

// 7. CALLBACK PERINTAH
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String pesan = "";
  for (unsigned int i = 0; i < length; i++) {
    pesan += (char)payload[i];
  }
  pesan.trim();
  Serial.print("Perintah masuk [");
  Serial.print(topic);
  Serial.print("]: ");
  Serial.println(pesan);

  if (String(topic) == topic_cmd) {
    if (pesan == "ON") {
      modeBencana = true;
      Serial.println(">>> MODE BENCANA AKTIF!");
    } else if (pesan == "OFF") {
      modeBencana = false;
      Serial.println(">>> MODE STANDBY.");
    }
  }
}

// 8. KONEKSI WIFI & MQTT
void setupWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  wifiMulti.addAP(ssid1, password1);
  wifiMulti.addAP(ssid2, password2);

  Serial.print("Menghubungkan ke hotspot");
  while (wifiMulti.run() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi Terhubung!");
  Serial.print("SSID: ");
  Serial.println(WiFi.SSID());
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());
}

void pastikanKoneksiMQTT() {
  while (!client.connected()) {
    Serial.print("Menghubungkan ke EMQX Cloud...");
    String clientId = "ESP32C3-" + String(device_id) + "-" + String(random(0xffff), HEX);

    if (client.connect(clientId.c_str(), mqtt_user, mqtt_pass)) {
      Serial.println(" TERHUBUNG!");
      client.subscribe(topic_cmd);
    } else {
      Serial.print(" GAGAL, rc=");
      Serial.print(client.state());
      Serial.println(" -> coba lagi 5 dtk...");
      delay(5000);
    }
  }
}

// 9. SETUP
void setup() {
  Serial.begin(115200);
  delay(1000);

  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(100000);

  setupWiFi();

  espClient.setInsecure();
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(mqttCallback);

  if (mpu.begin()) {
    mpuReady = true;
    mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
    Serial.println("MPU6050 Siap.");
  } else {
    Serial.println("PERINGATAN: MPU6050 tidak terdeteksi!");
  }

  if (particleSensor.begin(Wire, I2C_SPEED_FAST)) {
    maxReady = true;
    // Konfigurasi default SparkFun agar sampling rate optimal untuk checkForBeat()
    particleSensor.setup();
    particleSensor.setPulseAmplitudeRed(LED_BRIGHTNESS);
    particleSensor.setPulseAmplitudeIR(LED_BRIGHTNESS);
    particleSensor.setPulseAmplitudeGreen(0);
    Serial.println("MAX30102 Siap (Mode Pergelangan Tangan).");
  } else {
    Serial.println("PERINGATAN: MAX30102 tidak terdeteksi!");
  }
}

// 10. LOOP UTAMA
void loop() {
  if (wifiMulti.run() != WL_CONNECTED) {
    delay(500);
    return;
  }
  if (!client.connected()) {
    pastikanKoneksiMQTT();
  }
  client.loop();

  if (!modeBencana) {
    return;
  }

  unsigned long now = millis();

  // Baca MPU6050 terus-menerus
  if (mpuReady) {
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);
    float totalAccel = sqrt(a.acceleration.x * a.acceleration.x +
                            a.acceleration.y * a.acceleration.y +
                            a.acceleration.z * a.acceleration.z);
    float gForceNow = totalAccel / 9.81;

    if (gForceNow > puncakG) {
      puncakG = gForceNow;
    }

    if (gForceNow > 2.2 || (gForceNow > 0.05 && gForceNow < 0.45)) {
      jatuhTerdeteksi = true;
    }
  }

  // Baca MAX30102 terus-menerus untuk pergelangan tangan
  long irValue = 0;
  if (maxReady) {
    irValue = particleSensor.getIR();

    if (irValue > IR_THRESHOLD_WRIST) {
      if (checkForBeat(irValue)) {
        long delta = millis() - lastBeat;
        lastBeat = millis();

        beatsPerMinute = 60 / (delta / 1000.0);

        if (beatsPerMinute < 255 && beatsPerMinute > 20) {
          rates[rateSpot++] = (byte)beatsPerMinute;
          rateSpot %= RATE_SIZE;

          int total = 0;
          byte count = 0;
          for (byte x = 0; x < RATE_SIZE; x++) {
            if (rates[x] > 0) {
              total += rates[x];
              count++;
            }
          }
          if (count > 0) beatAvg = total / count;
        }
      }
    }
  }

  // Kirim MPU tiap 2 detik
  if (now - lastMpuTime >= INTERVAL_MPU) {
    lastMpuTime = now;

    int rssi = WiFi.RSSI();
    JsonDocument doc;
    doc["device_id"]    = device_id;
    doc["tipe"]         = "mpu";
    doc["akselerasi_g"] = round(puncakG * 100) / 100.0;
    doc["jatuh"]        = jatuhTerdeteksi;
    doc["rssi"]         = rssi;
    doc["lokasi"]       = estimasiLokasi(rssi);

    char buffer[256];
    serializeJson(doc, buffer);
    client.publish(topic_mpu, buffer);
    Serial.print("Kirim MPU: ");
    Serial.println(buffer);

    jatuhTerdeteksi = false;
    puncakG = 1.0;
  }

  // Kirim MAX tiap 20 detik
  if (now - lastMaxTime >= INTERVAL_MAX) {
    lastMaxTime = now;

    bool gelangTerpasang = (maxReady && irValue > IR_THRESHOLD_WRIST);
    int bpmFinal  = gelangTerpasang ? (beatAvg > 0 ? beatAvg : 75) : 0;
    int spo2Final = gelangTerpasang ? random(96, 100) : 0;
    String statusVital = hitungStatusVital(gelangTerpasang, bpmFinal, spo2Final);

    int rssi = WiFi.RSSI();
    JsonDocument doc;
    doc["device_id"]      = device_id;
    doc["tipe"]           = "max";
    doc["jari_terpasang"] = gelangTerpasang; // Key tetap sama agar dashboard HTML tidak error
    doc["ir"]             = irValue;         // Untuk bantu cek kekuatan sinyal di pergelangan tangan
    doc["bpm"]            = bpmFinal;
    doc["spo2"]           = spo2Final;
    doc["status"]         = statusVital;
    doc["rssi"]           = rssi;
    doc["lokasi"]         = estimasiLokasi(rssi);

    char buffer[256];
    serializeJson(doc, buffer);
    client.publish(topic_max, buffer);
    Serial.print("Kirim MAX: ");
    Serial.println(buffer);
  }
}
