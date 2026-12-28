# Sistem Monitoring K3 Smart Bracelet (ESP32-C3)

Proyek monitoring keselamatan berbasis **ESP32-C3**, sensor **MPU6050** (deteksi jatuh), dan **MAX30102** (detak jantung & SpO2) yang terhubung ke dashboard web secara *real-time* menggunakan **EMQX Cloud Serverless (MQTT)**.

## Konfigurasi EMQX Cloud
* **Broker Address:** `w6862a8e.ala.asia-southeast1.emqxsl.com`
* **Port MQTT TLS (ESP32):** `8883`
* **Port WebSocket Secure (Dashboard HTML):** `8084`
* **Username:** `gelang_k3`
* **Password:** `K3SMART2026` 

## Daftar Topik MQTT
* **Perintah Dashboard → ESP32:** `smartbracelet/cmd`
* **Telemetri MPU6050 (tiap 2 detik):** `smartbracelet/GELANG_01/telemetry/mpu`
* **Telemetri MAX30102 (tiap 20 detik):** `smartbracelet/GELANG_01/telemetry/max`

## Cara Menjalankan
1. Buka dashboard **EMQX Cloud** dan pastikan status deployment `gelangk_3` dalam kondisi **Running** (klik **Start** jika masih *Stopped*).
2. *Upload* file `TUBESIOT.ino` ke **ESP32-C3 SuperMini** menggunakan Arduino IDE.
3. Buka **Dashboard HTML** (`index.html`) melalui browser atau link GitHub Pages, lalu tekan tombol untuk mengaktifkan mode monitoring.
