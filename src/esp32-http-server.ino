#include <Arduino.h>
#include "HX711.h"
#include <LiquidCrystal_I2C.h>
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <OneWire.h>
#include <DallasTemperature.h>

// ====== WiFi ======
const char* WIFI_SSID     = "Wokwi-GUEST";
const char* WIFI_PASSWORD = "";
const char* API_KEY       = "b453666eb3d04c1fa7c608375d88f7fc"; // замінити своїм

// ====== Веб-сервер ======
WebServer web(80);

// ====== Ваги HX711 ======
const int LOADCELL_DOUT_PIN = 16;
const int LOADCELL_SCK_PIN  = 4;
HX711 scale;

// ====== LCD ======
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ====== Датчик температури DS18B20 ======
const int oneWireBus = 2; 
OneWire oneWire(oneWireBus);
DallasTemperature sensors(&oneWire);
float tempC;

// ====== Дані ======
float weightGrams = 0;
String aiAdvice = "Натисніть кнопку для поради...";

// ---------------- Веб-сторінка ----------------
void uiRoot() {
  String page = R"html(
  <!DOCTYPE html>
  <html>
  <head>
    <meta charset="utf-8">
    <title>🍳 Smart Kitchen Assistant</title>
    <style>
      body { font-family: Arial; background:#fff8f0; color:#333; text-align:center; }
      h2 { color:#c0392b; }
      .card { border:1px solid #ccc; border-radius:12px; padding:15px; margin:10px; background:#fff3e6; }
      button { padding:10px 20px; background:#e67e22; border:none; border-radius:8px; color:white; font-size:16px; }
      button:hover { background:#d35400; }
    </style>
    <script>
      function refresh(){
        fetch('/metrics').then(r=>r.json()).then(j=>{
          document.getElementById("weight").innerText=j.weight+" g";
          document.getElementById("temp").innerText=j.temp+" °C";
          document.getElementById("ai").innerText=j.ai;
        });
      }
      function ask(){
        fetch('/ask').then(r=>r.text()).then(alert);
        setTimeout(refresh,2000);
      }
      setInterval(refresh,3000);
    </script>
  </head>
  <body>
    <h2>🍳 Smart Kitchen Assistant</h2>
    <div class="card"><h3>Вага продуктів:</h3><p id="weight">--</p></div>
    <div class="card"><h3>Температура продуктів:</h3><p id="temp">--</p></div>
    <div class="card"><h3>AI Порада:</h3><p id="ai">Завантаження...</p></div>
    <button onclick="ask()">Отримати пораду від ШІ</button>
  </body>
  </html>
  )html";
  web.send(200,"text/html",page);
}

void uiMetrics() {
  DynamicJsonDocument doc(512);
  doc["weight"] = weightGrams;
  doc["temp"] = tempC;
  doc["ai"] = aiAdvice;
  String out; serializeJson(doc,out);
  web.send(200,"application/json",out);
}

void uiAsk() {
  aiAdvice = "Очікуйте відповідь...";
  // Виклик GPT
  DynamicJsonDocument req(1024);
  req["model"]="gpt-3.5-turbo";
  JsonArray msgs=req.createNestedArray("messages");

  JsonObject sys = msgs.createNestedObject();
  sys["role"] = "system";
  sys["content"] = "You are a cooking assistant. Give short and practical kitchen advice.";

  JsonObject usr = msgs.createNestedObject();
  usr["role"] = "user";
  usr["content"] = "Я маю " + String(weightGrams,1) + " грамів інгредієнтів з температурою " + String(tempC,1) + "°C. Дай пораду.";

  HTTPClient http;
  http.begin("https://artificialintelligence.openai.azure.com/openai/deployments/test/chat/completions?api-version=2023-05-15");
  http.addHeader("Content-Type","application/json");
  http.addHeader("api-key",API_KEY);

  String body; serializeJson(req,body);
  int code=http.POST(body);
  if(code==200){
    DynamicJsonDocument resp(2048);
    deserializeJson(resp,http.getString());
    aiAdvice=resp["choices"][0]["message"]["content"].as<String>();
    Serial.println("AI: "+aiAdvice);
  } else {
    aiAdvice="Помилка AI ("+String(code)+")";
  }
  http.end();

  web.send(200,"text/plain","AI request sent!");
}

// ---------------- Setup ----------------
void setup() {
  Serial.begin(115200);

  // LCD
  lcd.init(); lcd.backlight();
  lcd.setCursor(0,0); lcd.print("Smart Kitchen...");

  // WiFi
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status()!=WL_CONNECTED){ delay(500); Serial.print("."); }
  Serial.println(WiFi.localIP());

  // HX711
  scale.begin(LOADCELL_DOUT_PIN, LOADCELL_SCK_PIN);
  scale.set_scale();

  // Temperature sensor
  sensors.begin();

  // Web endpoints
  web.on("/",uiRoot);
  web.on("/metrics",uiMetrics);
  web.on("/ask",uiAsk);
  web.begin();
}

// ---------------- Loop ----------------
void loop() {
  web.handleClient();

  // Оновлення сенсорів
  weightGrams = scale.get_units(10); // сирі дані, можна підкалібрувати
  sensors.requestTemperatures();
  tempC = sensors.getTempCByIndex(0);

  // Вивід на LCD
  lcd.clear();
  lcd.setCursor(0,0); lcd.print("W:" + String(weightGrams,1)+"g");
  lcd.setCursor(0,1); lcd.print("T:" + String(tempC,1)+"C");

  delay(1000);
}
