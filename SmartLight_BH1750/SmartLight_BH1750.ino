#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <BH1750.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>

#define LED_PIN 2
#define BATAS_CAHAYA 100

const char* ssid = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";
const char* server = "http://YOUR_LOCAL_IP:5000/data";

BH1750 sensor;
QueueHandle_t queueData;

struct Pesan {
  int jenis;
  float nilai;
};

void kirimData(int jenis, float nilai) {
  Pesan data = {jenis, nilai};
  if (xQueueSend(queueData, &data, 0) != pdTRUE) {
    Serial.println("Queue penuh!");
  }
}

// TASK 1: Membaca sensor cahaya
void taskSensor(void *parameter) {
  while (true) {
    float lux = sensor.readLightLevel();
    if (lux >= 0) {
      kirimData(1, lux);
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

// TASK 2: Membaca free heap
void taskHeap(void *parameter) {
  while (true) {
    kirimData(2, ESP.getFreeHeap());
    vTaskDelay(pdMS_TO_TICKS(3000));
  }
}

// TASK 3: Membaca kekuatan sinyal WiFi
void taskRSSI(void *parameter) {
  while (true) {
    if (WiFi.status() == WL_CONNECTED) {

      Serial.println("WiFi terhubung!");

      Serial.print("IP ESP32: ");
      Serial.println(WiFi.localIP());

      Serial.print("RSSI: ");
      Serial.println(WiFi.RSSI());

      kirimData(3, WiFi.RSSI());

    } else {
      Serial.println("WiFi belum terhubung!");
    }

    vTaskDelay(pdMS_TO_TICKS(5000));
  }
}

// TASK 4: Receiver, kontrol LED dan WiFi
void taskKomunikasi(void *parameter) {
  Pesan data;
  float lux = -1;
  int heap = -1;
  int rssi = 0;
  int led = 0;
  unsigned long terakhir = 0;

  while (true) {
    if (xQueueReceive(queueData, &data, portMAX_DELAY) == pdTRUE) {
      switch (data.jenis) {
        case 1:
          lux = data.nilai;
          led = (lux < BATAS_CAHAYA);
          digitalWrite(LED_PIN, led);
          Serial.print("Cahaya: ");
          Serial.print(lux);
          Serial.println(" lux");
          break;
        case 2:
          heap = data.nilai;
          break;
        case 3:
          rssi = data.nilai;
          break;
      }
      if (WiFi.status() == WL_CONNECTED &&
          lux >= 0 && heap >= 0 && rssi != 0 &&
          millis() - terakhir >= 2000) {
        terakhir = millis();
        HTTPClient http;
        http.begin(server);
        http.setConnectTimeout(1000);
        http.setTimeout(1000);
        http.addHeader("Content-Type", "application/x-www-form-urlencoded");
        String pesan = "lux=" + String(lux) +
                       "&heap=" + String(heap) +
                       "&rssi=" + String(rssi) +
                       "&led=" + String(led);
        int hasil = http.POST(pesan);
        Serial.print("HTTP: ");
        Serial.println(hasil);
        http.end();
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  Wire.begin(21, 22);
  if (!sensor.begin()) {
    Serial.println("Sensor gagal terhubung!");
    return;
  }
  WiFi.begin(ssid, password);
  WiFi.setAutoReconnect(true);
  queueData = xQueueCreate(10, sizeof(Pesan));
  if (queueData == NULL) {
    Serial.println("Queue gagal dibuat!");
    return;
  }
  xTaskCreate(taskSensor, "Sensor", 2048, NULL, 1, NULL);
  xTaskCreate(taskHeap, "Heap", 2048, NULL, 1, NULL);
  xTaskCreate(taskRSSI, "RSSI", 2048, NULL, 1, NULL);
  xTaskCreate(taskKomunikasi, "Komunikasi", 8192, NULL, 1, NULL);
  Serial.println("Sistem dimulai!");
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
