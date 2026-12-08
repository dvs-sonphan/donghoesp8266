#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h> 
#include <ESP8266WiFi.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <DHT.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>
#include <ArduinoJson.h>

// --- FIX XUNG ĐỘT THƯ VIỆN FS (Bị TFT_eSPI chặn) ---
namespace fs {
  class FS;
  class File;
  class Dir;
}
using fs::FS;
using fs::File;
using fs::Dir;

#include <WiFiManager.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include <LittleFS.h>
#include "LunarDate.h"
#include "me/MePet.h"
#include "me/MeWeb.h"
#include "me/MeTrig.h"
#include "write/WriteEngine.h"


// --- CONFIG ---
#define DHTPIN 2      // D4
#define DHTTYPE DHT21  // AM2301 là DHT21
#define BUZZER_PIN 15  // D8
#define SNOOZE_BTN_PIN D3 // Flash Button

// Xóa khai báo ssid/password cứng ở đây


// --- DYNAMIC LOCATION ---
struct LocationConfig {
  String city = "HO CHI MINH";
  float lat = 10.82;
  float lon = 106.63;
};
LocationConfig locConfig;
// --- OBJECTS ---
TFT_eSPI tft = TFT_eSPI(); 
DHT dht(DHTPIN, DHTTYPE);
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "time.google.com", 7*3600); 
vn_lunar lunarInfo;
ESP8266WebServer server(80);



// --- GLOBALS ---
unsigned long lastTimeUpdate = 0;
unsigned long lastSensorUpdate = 0;
unsigned long lastWeatherUpdate = 0;
String lastTimeStr = "";
int dailyTempMax[3] = {0,0,0};
int dailyTempMin[3] = {0,0,0};
int dailyCode[3] = {0,0,0}; 
int currentTemp = 0;
int currentCode = 0;
int isDay = 1;
float todayMoonPhase = 0.0; // 0.0 to 1.0
float lastRenderedTemp = -999; 
float lastRenderedHum = -999;
bool weatherLoaded = false;

// ALARM GLOBALS
struct AlarmConfig {
  String time = "00:00";
  String date = "2024-01-01";
  String note = "";
  bool enabled = false;
  bool sound = true;
  bool study = false;  // "Học cùng Mè": Mè calls and bows, then Tập viết starts (no buzzer)
};

const int MAX_ALARMS = 5;
AlarmConfig alarmsList[MAX_ALARMS];
int alarmCount = 0;

bool isAlarmRinging = false;
unsigned long studyAt = 0;  // when a "học cùng Mè" alarm starts Tập viết (0 = none)
unsigned long alarmStopTimeout = 0; // Tự tắt sau 1 phút
unsigned long alarmStartTime = 0;   // Để tính nhịp điệu còi
unsigned long lastBuzzerToggle = 0;
bool buzzerState = false;
bool needScreenRefresh = false;

String ringingAlarmNote = "";
bool ringingAlarmSound = true;
String lastTriggeredMinute = ""; // Lưu phút bị báo động để chống kêu kép
bool confirmationBeepPending = false;
unsigned long confirmationBeepEndTime = 0;

// --- MÈ (mèo ảo) ---
// Màn hình mặc định là Mè. Nhấn nút: xem đồng hồ 20 giây rồi quay lại Mè.
// Báo thức vẫn hiện màn hình báo thức như cũ. Giữ nút 10 giây: reset Wi-Fi.
MePet me;
WriteEngine write;                           // Tập viết (SCREEN_WRITE)
enum ScreenMode { SCREEN_ME, SCREEN_CLOCK, SCREEN_WRITE };
ScreenMode screenMode = SCREEN_CLOCK;       // SCREEN_ME sau khi khởi động xong (nếu có me.pak)
unsigned long clockScreenUntil = 0;
const unsigned long CLOCK_SCREEN_MS = 20000;
const unsigned long WIFI_RESET_HOLD_MS = 10000;
int currentHum = -1;                         // độ ẩm ngoài trời (open-meteo), -1 = chưa có
float roomTemp = NAN, roomHum = NAN;         // DHT21 trong phòng
int lowBatteryCount = 0;

// Đèn nền: chân BLK của màn hình nối vào D6 (GPIO12), PWM
#define BACKLIGHT_PIN 12
int backlightPct = -1;
void setBacklight(int pct) {
  if (pct == backlightPct) return;
  backlightPct = pct;
  analogWrite(BACKLIGHT_PIN, pct >= 100 ? 255 : pct * 255 / 100);
}
bool clockVisible() { return screenMode == SCREEN_CLOCK && !isAlarmRinging; }
bool screenOff = false;  // "Tắt màn" từ web: đèn nền tắt tới khi nhấn nút / có lệnh khác
void updateMeTimeAndBacklight();
bool screenWakeActive();
void showMeScreen();
void showClockScreen();
void showWriteScreen();
void writeSync();

// Button Debounce
bool lastButtonState = HIGH; // PULLUP -> HIGH là nhả, LOW là nhấn
unsigned long lastDebounceTime = 0;

// --- WEB APP HTML ---
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE HTML><html>
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>ESP8266 Alarms</title>
  <style>
    body { font-family: Arial; text-align: center; background-color: #121212; color: white; padding: 20px;}
    h2 { color: #07E0; margin-bottom: 20px;}
    .card { background: #222; border-radius: 10px; padding: 15px; margin-bottom: 15px; border: 1px solid #444;}
    input, button { padding: 10px; margin: 5px; border-radius: 5px; border: none; font-size: 16px; outline: none;}
    input[type=time], input[type=date], input[type=text] { width: 80%; max-width: 300px; background: #333; color: white; }
    .btn { background-color: #007bff; color: white; cursor: pointer; width: 100%; max-width: 320px; font-weight: bold;}
    .btn-save { background-color: #28a745; margin-top:20px;}
    .btn-del { background-color: #dc3545; color: white; width: auto; font-size: 12px; float: right; cursor: pointer; padding: 5px 10px;}
    .switch-cont { display: flex; justify-content: space-between; align-items: center; margin: 10px auto; width: 80%; max-width: 300px;}
    .switch { position: relative; display: inline-block; width: 50px; height: 28px; }
    .switch input { display:none;}
    .slider { position: absolute; cursor: pointer; top: 0; left: 0; right: 0; bottom: 0; background-color: #ccc; transition: .4s; border-radius: 34px;}
    .slider:before { position: absolute; content: ""; height: 20px; width: 20px; left: 4px; bottom: 4px; background-color: white; transition: .4s; border-radius: 50%;}
    input:checked + .slider { background-color: #2196F3; }
    input:checked + .slider:before { transform: translateX(22px); }
  </style>
</head>
<body>
  <p><a href="/me" style="color:#FFD700;font-size:18px">&#128049; Điều khiển Mè</a> &nbsp; <a href="/write" style="color:#FFD700;font-size:18px">&#9999;&#65039; Tập viết</a></p>
  <h2>Settings</h2>
  <div class="card">
    <h3 style="color:#07E0; margin-top:0">Location</h3>
    <input type="text" id="cityName" placeholder="City Name (e.g. Da Lat)">
    <button type="button" class="btn" style="background-color:#444;" onclick="searchCity()">Search City</button>
    <div id="cityResult" style="margin-top:10px; font-weight:bold; color:#FFD700"></div>
    <button type="button" id="saveLocBtn" class="btn btn-save" style="display:none;" onclick="saveLocation()">Save Location</button>
  </div>
  
  <h3 style="color:#07E0;">Alarms</h3>
  <div id="alarms"></div>
  <button type="button" class="btn" onclick="addAlarm()">+ Add Alarm</button><br>
  <button type="button" class="btn btn-save" onclick="saveAlarms()">Save All Alarms</button>
  
  <br><br><br>
  <form action="/stop_alarm" method="GET">
     <input style="background-color: #dc3545; font-weight: bold;" type="submit" value="STOP ALARM RINGING" class="btn">
  </form>

<script>
let alarms = [];
let openCards = [];
let locData = { city: "HO CHI MINH", lat: 10.82, lon: 106.63 };

function removeAccents(str) {
  return str.normalize('NFD')
            .replace(/[\u0300-\u036f]/g, '')
            .replace(/đ/g, 'd').replace(/Đ/g, 'D');
}

window.onload = () => {
  fetch('/api/location').then(r=>r.json()).then(data => {
    if(data.city) {
        locData = data;
        document.getElementById('cityName').value = data.city;
        document.getElementById('cityResult').innerText = `Current: ${data.city} (${data.lat}, ${data.lon})`;
    }
  }).catch(e => console.error(e));

  fetch('/api/alarms').then(r=>r.json()).then(data => {
    if(Array.isArray(data)) alarms = data;
    else alarms = [];
    render();
  }).catch(e => {
    console.error(e);
    alarms = [];
    render();
  });
};

function searchCity() {
  const cn = document.getElementById('cityName').value;
  if(!cn) return;
  document.getElementById('cityResult').innerText = "Searching...";
  fetch(`https://geocoding-api.open-meteo.com/v1/search?name=${encodeURIComponent(cn)}&count=1&language=en&format=json`)
  .then(r=>r.json())
  .then(data => {
    if(data.results && data.results.length > 0) {
      locData.city = removeAccents(data.results[0].name).toUpperCase();
      locData.lat = data.results[0].latitude;
      locData.lon = data.results[0].longitude;
      document.getElementById('cityResult').innerText = `Found: ${locData.city} (${locData.lat}, ${locData.lon})`;
      document.getElementById('saveLocBtn').style.display = "block";
    } else {
      document.getElementById('cityResult').innerText = "City not found!";
      document.getElementById('saveLocBtn').style.display = "none";
    }
  }).catch(e => {
    document.getElementById('cityResult').innerText = "Search failed!";
  });
}

function saveLocation() {
  fetch('/api/location', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(locData)
  }).then(r => {
    if(r.ok) {
       alert('Location Saved!');
       document.getElementById('saveLocBtn').style.display = "none";
    }
  });
}

function syncLocal() {
  for(let i=0; i<alarms.length; i++){
    if(document.getElementById(`d_${i}`)) {
      alarms[i].date = document.getElementById(`d_${i}`).value;
      alarms[i].time = document.getElementById(`t_${i}`).value;
      alarms[i].note = document.getElementById(`n_${i}`).value;
      alarms[i].enabled = document.getElementById(`e_${i}`).checked;
      alarms[i].sound = document.getElementById(`s_${i}`).checked;
      alarms[i].study = document.getElementById(`y_${i}`).checked;
    }
  }
}

function toggleCard(i) {
  syncLocal();
  openCards[i] = !openCards[i];
  render();
}

function render() {
  const container = document.getElementById('alarms');
  container.innerHTML = '';
  alarms.forEach((a, i) => {
    let stat = a.enabled ? "<span style='color:#28a745'>[ON]</span>" : "<span style='color:#dc3545'>[OFF]</span>";
    container.innerHTML += `
      <div class="card" style="padding:10px;">
        <div onclick="toggleCard(${i})" style="cursor:pointer; display:flex; justify-content:space-between; align-items:center;">
          <h3 style="margin:5px; color:#07E0; font-size:18px;">Alarm ${i+1} - ${a.time} ${stat}</h3>
          <span style="font-size:20px;">${openCards[i] ? '🔼' : '🔽'}</span>
        </div>
        <div id="body_${i}" style="display:${openCards[i] ? 'block' : 'none'}; margin-top:10px; border-top:1px solid #444; padding-top:15px;">
          <button class="btn-del" onclick="delAlarm(${i})">X Delete</button>
          <div style="clear:both"></div>
          <input type="date" id="d_${i}" value="${a.date}" required><br>
          <input type="time" id="t_${i}" value="${a.time}" required><br>
          <input type="text" id="n_${i}" value="${a.note}" placeholder="Note..." maxlength="40"><br>
          <div class="switch-cont">
            <span>Enable:</span>
            <label class="switch"><input type="checkbox" id="e_${i}" ${a.enabled?'checked':''}><span class="slider"></span></label>
          </div>
          <div class="switch-cont">
            <span>Sound Beep:</span>
            <label class="switch"><input type="checkbox" id="s_${i}" ${a.sound?'checked':''}><span class="slider"></span></label>
          </div>
          <div class="switch-cont">
            <span>Học cùng Mè (Mè gọi, không còi):</span>
            <label class="switch"><input type="checkbox" id="y_${i}" ${a.study?'checked':''}><span class="slider"></span></label>
          </div>
        </div>
      </div>
    `;
  });
}
function addAlarm() {
  if(alarms.length >= 5) { alert("Max 5 alarms!"); return; }
  
  syncLocal(); // Save current inputs before re-rendering
  
  let now = new Date();
  let df = now.getFullYear() + '-' + String(now.getMonth()+1).padStart(2,'0') + '-' + String(now.getDate()).padStart(2,'0');
  let tf = String(now.getHours()).padStart(2,'0') + ':' + String(now.getMinutes()).padStart(2,'0');
  
  alarms.push({time:tf, date:df, note:"", enabled:true, sound:true, study:false});
  openCards.push(true); // Open newly added alarm
  render();
}
function delAlarm(i) { 
  syncLocal();
  alarms.splice(i, 1); 
  openCards.splice(i, 1);
  render(); 
}
function saveAlarms() {
  syncLocal();
  fetch('/api/alarms', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(alarms)
  }).then(r => {
    if(r.ok) alert('Saved successfully!');
  });
}
</script>
</body>
</html>)rawliteral";

// Body JSON lớn hơn mức này bị từ chối (5 báo thức ~0.6 KB): tránh cạn heap (~29 KB trống).
const size_t MAX_POST_BODY = 3072;

// --- LITTLEFS CONFIGURATION ---
void saveAlarmConfig() {
  // Ghi file tạm rồi rename (lfs_rename thay thế nguyên tử) -> mất điện giữa chừng
  // không làm hỏng alarms.json.
  File f = LittleFS.open("/alarms.tmp", "w");
  if (f) {
    JsonDocument doc;
    for (int i=0; i<alarmCount; i++) {
        JsonObject obj = doc.add<JsonObject>();
        obj["time"] = alarmsList[i].time;
        obj["date"] = alarmsList[i].date;
        obj["note"] = alarmsList[i].note;
        obj["enabled"] = alarmsList[i].enabled;
        obj["sound"] = alarmsList[i].sound;
        obj["study"] = alarmsList[i].study;
    }
    size_t n = serializeJson(doc, f);
    f.close();
    if (n > 0 && LittleFS.rename("/alarms.tmp", "/alarms.json"))
      Serial.println(F("Alarms saved to LittleFS"));
    else
      Serial.println(F("Failed to write alarms"));
  } else {
    Serial.println(F("Failed to open file for writing alarms"));
  }
}

void loadAlarmConfig() {
  if (LittleFS.exists("/alarms.json")) {
    File f = LittleFS.open("/alarms.json", "r");
    if (f) {
      JsonDocument doc;
      DeserializationError err = deserializeJson(doc, f);
      if(!err) {
          alarmCount = doc.size();
          if (alarmCount > MAX_ALARMS) alarmCount = MAX_ALARMS;
          
          for(int i=0; i<alarmCount; i++) {
              alarmsList[i].time = doc[i]["time"] | "00:00";
              alarmsList[i].date = doc[i]["date"] | "2024-01-01";
              alarmsList[i].note = doc[i]["note"] | "";
              alarmsList[i].enabled = doc[i]["enabled"] | false;
              alarmsList[i].sound = doc[i]["sound"] | true;
              alarmsList[i].study = doc[i]["study"] | false;
          }
          Serial.print(F("Loaded Alarms count: ")); Serial.println(alarmCount);
      }
      f.close();
    }
  } else {
    Serial.println(F("No saved alarms.json found"));
  }
}

void saveLocationConfig() {
  File f = LittleFS.open("/location.tmp", "w");
  if (f) {
    JsonDocument doc;
    doc["city"] = locConfig.city;
    doc["lat"] = locConfig.lat;
    doc["lon"] = locConfig.lon;
    size_t n = serializeJson(doc, f);
    f.close();
    if (n > 0 && LittleFS.rename("/location.tmp", "/location.json"))
      Serial.println(F("Location saved to LittleFS"));
    else
      Serial.println(F("Failed to write location"));
  }
}

void loadLocationConfig() {
  if (LittleFS.exists("/location.json")) {
    File f = LittleFS.open("/location.json", "r");
    if (f) {
      JsonDocument doc;
      DeserializationError err = deserializeJson(doc, f);
      if(!err) {
          locConfig.city = doc["city"] | "HO CHI MINH";
          locConfig.lat = doc["lat"] | 10.82;
          locConfig.lon = doc["lon"] | 106.63;
      }
      f.close();
    }
  }
}

// --- COLORS (CYBERPUNK / NEON) ---
#define COLOR_BG      0x0000 
#define COLOR_TEXT    0xFFFF 
#define NEON_GREEN    0x07E0 
#define NEON_PURPLE   0x780F 
#define NEON_BLUE     0x001F 
#define NEON_YELLOW   0xFFE0 
#define COLOR_GREY    0x39C7 

// --- HELPER: MOON PHASE CALC ---
float calculateMoonPhase(time_t now) {
   // Known New Moon: Jan 22 2023 20:53 UTC = 1674420780
   // Lunar Cycle: 2551443 seconds
   unsigned long knownNewMoon = 1674420780; 
   unsigned long cycle = 2551443;
   
   if(now < knownNewMoon) return 0.5; 
   
   unsigned long diff = now - knownNewMoon;
   float phase = (float)(diff % cycle) / (float)cycle;
   return phase;
}

// --- ICONS (PRIMITIVES) ---
void drawCloud(int x, int y, int size, uint16_t color) {
  tft.fillCircle(x - size, y + size/2, size, color); 
  tft.fillCircle(x + size * 1.5, y + size/2, size, color); 
  tft.fillCircle(x + size/2, y - size/2, size * 1.2, color);  
  tft.fillRect(x - size, y + size/2, size * 2.5, size, color); 
}

void drawSun(int x, int y, int size, uint16_t color) {
  tft.fillCircle(x + size, y, size * 1.2, color);
  // Rays could be added here
}

void drawMoon(int x, int y, int size, uint16_t color) {
  tft.fillCircle(x, y, size, color);
  tft.fillCircle(x - size/3, y - size/3, size, COLOR_BG); // Eclipse effect
}

void drawWeatherIcon(int x, int y, int code, bool large, bool forceDay) {
  int size = large ? 15 : 6;
  
  if (code <= 3) { 
     // Use Sun if forced Day OR it is currently Day
     if (forceDay || isDay) drawSun(x, y, size, NEON_YELLOW);
     else drawMoon(x, y, size * 1.2, NEON_YELLOW);
     
     if (code > 0) drawCloud(x + size, y + size/2, size, TFT_WHITE); 
  } else if (code >= 45 && code <= 48) { 
     drawCloud(x, y, size, TFT_DARKGREY);
  } else if (code >= 51) { 
     drawCloud(x, y, size, TFT_DARKGREY);
     tft.fillCircle(x, y + size*2, size/2, NEON_BLUE);
  } else {
     drawCloud(x, y, size, TFT_WHITE);
  }
}

void drawMoonPhase(int x, int y, float phase, bool large) {
  int r = large ? 15 : 6;
  tft.fillCircle(x, y, r, COLOR_BG); // Clear
  
  // Phase 0.0: New, 0.25: First Q, 0.5: Full, 0.75: Last Q
  
  if(phase <= 0.1 || phase >= 0.9) { // New Moon
     tft.drawCircle(x, y, r, NEON_YELLOW);
  } else if (phase >= 0.4 && phase <= 0.6) { // Full Moon
     tft.fillCircle(x, y, r, NEON_YELLOW);
  } else { // Crescent/Quarter
     // Simple representation: Yellow circle with Black offset
     tft.fillCircle(x, y, r, NEON_YELLOW);
     int offset = (phase < 0.5) ? -r/2 : r/2; // Left or Right shadow
     tft.fillCircle(x + offset, y, r * 0.8, COLOR_BG);
  }
}

// --- ICONS (SENSOR) ---
void drawIconThermometer(int x, int y, int size, uint16_t color) {
  // Bulb
  tft.fillCircle(x, y + 4, 3, color);
  // Stem
  tft.fillRect(x - 1, y - 6, 3, 10, color);
}

void drawIconDrop(int x, int y, int size, uint16_t color) {
   // Circle bottom
   tft.fillCircle(x, y + 2, 3, color);
   // Triangle top
   tft.fillTriangle(x - 3, y + 1, x + 3, y + 1, x, y - 6, color);
}

void drawIconHuman(int x, int y, int size, uint16_t color) {
    // Head
    tft.fillCircle(x, y - 4, 2, color);
    // Body (Shoulders)
    tft.fillTriangle(x - 5, y + 5, x + 5, y + 5, x, y - 1, color);
}

// --- HELPER: DRAW HALF GAUGE ---
void drawHalfGauge(int x, int y, int r, float value, float minVal, float maxVal, uint16_t color, String label, String valueStr) {
  int angleStart = 180;
  int angleEnd = 360; 
  int thickness = 6;
  
  // Xóa đi đoạn fillRect xóa toàn bộ khu vực vốn gây nhấp nháy:
  // tft.fillRect(x - r - 5, y - r - 5, r*2 + 10, r + 40, COLOR_BG);
  
  for(int a = angleStart; a <= angleEnd; a+=3) {
     float rad = a * DEG_TO_RAD;
     int x0 = x + meCosf(rad) * r;
     int y0 = y + meSinf(rad) * r;
     tft.fillCircle(x0, y0, thickness/2, 0x18E3); // Dark arc bg
  }
  
  float pct = (value - minVal) / (maxVal - minVal);
  if(pct < 0) pct = 0;
  if(pct > 1) pct = 1;
  int valAngle = 180 + pct * 180;
  
  for(int a = angleStart; a <= valAngle; a+=3) {
     float rad = a * DEG_TO_RAD;
     int x0 = x + meCosf(rad) * r;
     int y0 = y + meSinf(rad) * r;
     tft.fillCircle(x0, y0, thickness/2, color);
  }
  
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(color, COLOR_BG);
  tft.drawString(label, x, y - r/2 + 2, 2);
  
  tft.setTextColor(TFT_WHITE, COLOR_BG);
  // Khai báo text_padding để số mới khi in tự động bôi đen đè lên số cũ KHÔNG HỀ NHẤP NHÁY
  tft.setTextPadding(60); 
  tft.drawString(valueStr, x, y + 15, 2);
  tft.setTextPadding(0); // Reset padding
}

void drawToggle(int x, int y, bool state) {
  tft.fillRoundRect(x, y, 30, 14, 7, 0x3186); // Dark blue toggle bg
  if(state) {
     tft.fillCircle(x + 23, y + 7, 5, TFT_WHITE);
  } else {
     tft.fillCircle(x + 7, y + 7, 5, TFT_WHITE);
  }
}

// --- NETWORK ---
void setup_wifi() {
  tft.fillScreen(COLOR_BG);
  tft.setTextColor(TFT_WHITE, COLOR_BG);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(F("Connecting Wi-Fi..."), 120, 140, 4);

  WiFiManager wifiManager;
  // Uncomment dòng dưới nếu muốn thiết bị tự xóa mật khẩu cũ mỗi lần khởi động (để test portal)
  // wifiManager.resetSettings();

  // Báo UI đang trong chế độ AP chờ cài mạng
  wifiManager.setAPCallback([](WiFiManager *myWiFiManager) {
    tft.fillScreen(COLOR_BG);
    tft.setTextColor(TFT_WHITE, COLOR_BG);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(F("WI-FI SETUP"), 120, 60, 4);
    
    tft.setTextColor(NEON_GREEN, COLOR_BG);
    tft.drawString(F("1. Connect to Phone Wi-Fi:"), 120, 110, 2);
    tft.setTextColor(TFT_CYAN, COLOR_BG);
    tft.drawString(F("DongHoESP_Setup"), 120, 140, 4);
    
    tft.setTextColor(TFT_WHITE, COLOR_BG);
    tft.drawString(F("2. Open Web Browser:"), 120, 190, 2);
    tft.setTextColor(NEON_YELLOW, COLOR_BG);
    tft.drawString(F("192.168.4.1"), 120, 220, 4);
    
    tft.setTextColor(COLOR_GREY, COLOR_BG);
    tft.drawString(F("Wait 2 mins or Restart!"), 120, 280, 2);
  });

  // Khi người dùng bấm nút SAVE trên điện thoại -> Thoát chế độ Portal và RESET mạch
  wifiManager.setSaveConfigCallback([]() {
    Serial.println(F("WiFi saved by user! Restarting..."));
    tft.fillScreen(COLOR_BG);
    tft.setTextColor(NEON_GREEN, COLOR_BG);
    tft.drawString(F("Wi-Fi Saved!"), 120, 140, 4);
    tft.setTextColor(TFT_WHITE, COLOR_BG);
    tft.drawString(F("Restarting clock..."), 120, 180, 2);
    delay(2000); // Chờ 2s để hiện UI thông báo
    ESP.restart(); // Mạnh tay reset lại thiết bị nguyên bản cho chắc chắn gắn Wi-Fi
  });

  // Khóa 3 phút. Quá 3 chờ thao tác trên đt sẽ thoát Portal, rớt và tự reset để dò lại.
  wifiManager.setTimeout(180); 

  if (!wifiManager.autoConnect("DongHoESP_Setup")) {
    Serial.println(F("Failed to connect and hit timeout"));
    delay(3000);
    ESP.restart();
    delay(5000);
  }

  // Chạy tới đây nghĩa là đã kết nối Wi-Fi thành công (Trường hợp có Wi-Fi nhớ sẵn)
  tft.fillScreen(COLOR_BG);
  tft.setTextColor(NEON_GREEN, COLOR_BG);
  tft.drawString(F("Wi-Fi Connected!"), 120, 160, 4);
  
  // Hiển thị IP Mạch đang xài nội bộ ra cho vui vẻ
  tft.setTextColor(TFT_WHITE, COLOR_BG);
  tft.drawString(WiFi.localIP().toString(), 120, 200, 2);
  delay(1500);
}

// ... Mã phía dưới ... 
void fetchWeather() {
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print(F("Fetching weather for ")); Serial.print(locConfig.city); Serial.println(F("..."));
    
    // Tạo URL Động từ Tọa độ
    // HTTP thường (không TLS): BearSSL cần ~25 KB heap, không còn đủ khi chạy Mè -> treo WiFi.
    // Dữ liệu thời tiết công khai, không có thông tin bí mật.
    String weatherURL;
    weatherURL.reserve(260);
    weatherURL += F("http://api.open-meteo.com/v1/forecast?latitude=");
    weatherURL += String(locConfig.lat, 4);
    weatherURL += F("&longitude=");
    weatherURL += String(locConfig.lon, 4);
    weatherURL += F("&daily=weather_code,temperature_2m_max,temperature_2m_min&current=temperature_2m,"
                    "relative_humidity_2m,weather_code,is_day&timezone=auto&forecast_days=3");
    
    Serial.printf_P(PSTR("Heap before weather: %u (max block %u)\n"), ESP.getFreeHeap(), ESP.getMaxFreeBlockSize());
    WiFiClient client;
    HTTPClient http;
    // Increased timeout
    http.setTimeout(10000);

    if (http.begin(client, weatherURL)) {
      int httpCode = http.GET();
      Serial.print(F("HTTP Code: ")); Serial.println(httpCode);

      if (httpCode > 0) {
        if (httpCode == HTTP_CODE_OK) {
           // Reverted to getString for stability
           String payload = http.getString();
           Serial.println(F("Payload received")); // Debug
           
           JsonDocument filter;
           filter[F("current")][F("temperature_2m")] = true;
           filter[F("current")][F("relative_humidity_2m")] = true;
           filter[F("current")][F("weather_code")] = true;
           filter[F("current")][F("is_day")] = true;
           filter[F("daily")][F("weather_code")] = true;
           filter[F("daily")][F("temperature_2m_max")] = true;
           filter[F("daily")][F("temperature_2m_min")] = true;

           JsonDocument doc;
           DeserializationError error = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
           
           if (!error) {
             currentTemp = doc[F("current")][F("temperature_2m")];
             currentHum = doc[F("current")][F("relative_humidity_2m")] | -1;
             currentCode = doc[F("current")][F("weather_code")];
             isDay = doc[F("current")][F("is_day")];
             
             // Check if daily exists
             if (doc[F("daily")].is<JsonObject>()) {
                // todayMoonPhase calculated locally now

                for(int i=0; i<3; i++) {
                   dailyCode[i] = doc[F("daily")][F("weather_code")][i];
                   dailyTempMax[i] = doc[F("daily")][F("temperature_2m_max")][i];
                   dailyTempMin[i] = doc[F("daily")][F("temperature_2m_min")][i];
                }
                weatherLoaded = true;
                Serial.println(F("Weather updated successfully!"));
             } else {
                Serial.println(F("Error: 'daily' key missing in JSON"));
             }
           } else {
             Serial.print(F("JSON Deserialize failed: "));
             Serial.println(error.c_str());
             Serial.println(payload); // Print payload to debug
           }
        }
      } else {
         Serial.printf_P(PSTR("HTTP GET failed, error: %s\n"), http.errorToString(httpCode).c_str());
      }
      http.end();
    } else {
      Serial.println(F("Unable to connect to server"));
    }
  } else {
    Serial.println(F("WiFi not connected!"));
  }
}

// Tên thứ trong Flash (3 ký tự + NUL mỗi tên).
static const char DAY_NAMES[7][4] PROGMEM = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
static String dayName(int wday) {
  char b[4];
  strcpy_P(b, DAY_NAMES[(unsigned)wday % 7]);
  return String(b);
}

// --- UI SECTIONS ---

// 1. TOP: 3-Day Forecast (3 Columns) - Match Image
void drawForecastTop() {
  int yBase = 5;
  int w = 80;

  tft.fillRect(0, 0, 240, 75, COLOR_BG);

  for(int i=0; i<3; i++) {
     int xCenter = i * w + w/2; 
     
     time_t now = timeClient.getEpochTime();
     time_t future = now + (i * 86400); 
     struct tm * ti = localtime(&future);
     
     String dayStr = dayName(ti->tm_wday);

     tft.setTextDatum(TC_DATUM);
     tft.setTextColor(TFT_WHITE, COLOR_BG);
     tft.drawString(dayStr, xCenter, yBase, 2); 
     
     // Kéo Icon xuống một tí để không đè vào Ngày (yBase + 28)
     drawWeatherIcon(xCenter - 7, yBase + 28, dailyCode[i], false, true);
     
     // Kéo Nhiệt độ xuống thấp hơn (yBase + 52)
     String tempStr = String(dailyTempMax[i]) + "|" + String(dailyTempMin[i]);
     tft.drawString(tempStr, xCenter, yBase + 52, 2); 
  }
  tft.drawFastHLine(0, 75, 240, 0x39C7); // Grey line
}

// 2. MIDDLE: Date, City & Moon
void drawMiddleInfo() {
  tft.fillRect(0, 80, 240, 25, COLOR_BG); 
  
  time_t rawtime = timeClient.getEpochTime();
  struct tm * ti = localtime(&rawtime);
  
  String dayStr = dayName(ti->tm_wday);
  
  // Format dd/mm/yyyy
  char dateNumBuf[20];
  snprintf_P(dateNumBuf, sizeof(dateNumBuf), PSTR("%02d/%02d/%04d"), ti->tm_mday, ti->tm_mon + 1, ti->tm_year + 1900);
  
  String dateStr = dayStr + ", " + String(dateNumBuf);
  
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(0x07E0, COLOR_BG); // Green
  
  // Hạ phần ngày tháng xuống 1 tí (từ 82 xuống 90) để xa phần Dự báo
  tft.drawString(dateStr, 15, 90, 2); 
  
  todayMoonPhase = calculateMoonPhase(rawtime); 
  drawMoonPhase(210, 105, todayMoonPhase, false); // Vị trí mặt trăng
  // Bỏ số 26 (currentTemp) dưới mặt trăng đi
  
  // Lịch Âm (Vietnamese Lunar Date)
  lunarInfo.convertSolar2Lunar(ti->tm_mday, ti->tm_mon + 1, ti->tm_year + 1900);
  int l_dd = (int)lunarInfo.get_lunar_dd();
  int l_mm = (int)lunarInfo.get_lunar_mm();
  
  char lunarBuf[20];
  sprintf_P(lunarBuf, PSTR("%d/%d AL"), l_dd, l_mm); 
  String lunarStr = String(lunarBuf);
  
  tft.setTextDatum(TR_DATUM); // Canh lề phải để chữ không bị tràn màn hình
  tft.setTextColor(TFT_WHITE, COLOR_BG); // Màu trắng
  tft.drawString(lunarStr, 238, 125, 2); // Sát lề hơn một tí (X=238)

  // City Name & Current Temperature
  tft.fillRect(0, 180, 240, 25, COLOR_BG); // Clear không gian
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_WHITE, COLOR_BG);
  
  // Normalize and calculate Width
  String cityStr = locConfig.city;
  cityStr.toUpperCase();
  int cityWidth = tft.textWidth(cityStr, 2);
  tft.drawString(cityStr, 15, 180, 2); 
  
  // Icon Nhiệt kế và Nhiệt độ nằm CÙNG HÀNG với tên thành phố, dịch qua trái sát Thành Phố
  int thermoX = 15 + cityWidth + 10;
  drawIconThermometer(thermoX, 186, 0, 0x921F); // (cùng dòng)
  tft.setTextColor(TFT_WHITE, COLOR_BG);
  tft.drawString(String(currentTemp) + "C", thermoX + 10, 180, 2); // (Cùng dòng)

}

// Đồng bộ NTP không chặn hoạt hình: NTPClient::update() gọi mỗi giây sẽ chờ tới 1 s
// mỗi lần khi gói NTP bị mất (và thử lại liên tục). Ở đây: 1 lần/giờ khi đã có giờ,
// 15 s/lần khi chưa có, và không bao giờ giữa một clip của Mè.
// pool.ntp.org chỉ trả lời ~2/5 gói trên mạng này (đo 2026-11-29); xoay vòng server.
static const char* const NTP_SERVERS[] = {"time.google.com", "asia.pool.ntp.org",
                                          "time.cloudflare.com", "pool.ntp.org"};
static uint8_t ntpServer = 0;

bool ntpTry() {
  unsigned long t0 = millis();
  bool ok = timeClient.forceUpdate();
  Serial.printf_P(PSTR("NTP %s %s (%lu ms)\n"), NTP_SERVERS[ntpServer], ok ? "synced" : "failed",
                millis() - t0);
  if (!ok) {
    ntpServer = (ntpServer + 1) % (sizeof(NTP_SERVERS) / sizeof(NTP_SERVERS[0]));
    timeClient.setPoolServerName(NTP_SERVERS[ntpServer]);
  }
  return ok;
}

void maintainNtp() {
  static unsigned long lastTry = 0;
  static bool tried = false;
  unsigned long now = millis();
  unsigned long every = timeClient.isTimeSet() ? 3600000UL : 15000UL;
  if (tried && now - lastTry < every) return;
  if ((screenMode == SCREEN_ME && me.busy()) || (screenMode == SCREEN_WRITE && write.writing())) return;
  tried = true;
  lastTry = now;
  ntpTry();
}

void updateClock() {
  maintainNtp();
  int h = timeClient.getHours();
  int m = timeClient.getMinutes();
  
  bool isPM = (h >= 12);
  int displayH = h % 12;
  if (displayH == 0) displayH = 12;
  
  char timeBuf[10];
  sprintf_P(timeBuf, PSTR("%02d:%02d"), displayH, m);
  String tStr = String(timeBuf); // Display string (12-hour)
  
  char alarmTimeBuf[10];
  sprintf_P(alarmTimeBuf, PSTR("%02d:%02d"), h, m);
  String alarmCheckTimeStr = String(alarmTimeBuf); // Logic string (24-hour)
  
  if(tStr != lastTimeStr) {
      char dateBuf[12];
      time_t rawtime = timeClient.getEpochTime();
      struct tm * ti = localtime(&rawtime);
      snprintf_P(dateBuf, sizeof(dateBuf), PSTR("%04d-%02d-%02d"), ti->tm_year + 1900, ti->tm_mon + 1, ti->tm_mday);
      String currentDateStr = String(dateBuf);
      
      if (clockVisible() && !needScreenRefresh) {
          // Dời vùng xóa width chỉ còn 180px để không chém vào Lịch Âm nằm bên phải màn hình
          tft.fillRect(0, 115, 180, 65, COLOR_BG); 
          
          tft.setTextDatum(TL_DATUM);
          tft.setTextColor(0xFFE0, COLOR_BG); // Yellow
          tft.setTextSize(1);
          tft.drawString(tStr, 15, 120, 7); // Giờ ở tọa độ cũ
          
          // AM / PM chuyển xuống dưới giờ, nằm ở cạnh phải của giờ thẳng chân
          tft.setTextDatum(BL_DATUM); // Căn Canh Đáy (Bottom-Left)
          tft.setTextColor(0xFDA0, COLOR_BG); // Dimmer yellow
          tft.drawString(isPM ? "PM" : "AM", 162, 168, 2); // (X=162, Y=168 tức lùi xuống 5px báo đáy chữ)
      }
      
      // KIỂM TRA BÁO THỨC ĐA LUỒNG
      for(int i=0; i<alarmCount; i++) {
          // Use alarmCheckTimeStr for 24-hour logic matching!
          if (alarmsList[i].enabled && alarmCheckTimeStr == alarmsList[i].time && currentDateStr == alarmsList[i].date && alarmCheckTimeStr != lastTriggeredMinute) {
              if (alarmsList[i].study && me.ok() && !isAlarmRinging) {  // học cùng Mè: Mè gọi và cúi chào, không còi
                  lastTriggeredMinute = alarmCheckTimeStr;
                  screenOff = false;
                  showMeScreen();
                  me.act("bow", millis());
                  if (me.settings().sound) me.playSound("trill", millis());
                  studyAt = millis() + 9000;
                  Serial.println(F("[study] Mè calls: study time"));
                  continue;
              }
              if (!isAlarmRinging) {
                  write.hide();
                  me.hide(millis()); // Mè nhường màn hình cho báo thức (và dừng tiếng kêu)
                  screenOff = false;
                  isAlarmRinging = true;
                  lastTriggeredMinute = alarmCheckTimeStr; // Chống lặp trong cùng 1 phút
                  
                  alarmStartTime = millis();
                  alarmStopTimeout = millis() + 60000; // Đổ chuông tối đa 1 phút
                  ringingAlarmNote = alarmsList[i].note;
                  ringingAlarmSound = alarmsList[i].sound;
                  Serial.print(F("ALARM TRIGGERED: ")); Serial.println(ringingAlarmNote);
                  
                  // HIỂN THỊ NOTE TOÀN MÀN HÌNH BẰNG MÀU ĐEN (NỀN TỐI)
                  tft.fillScreen(COLOR_BG);
                  tft.setTextDatum(MC_DATUM); // Middle Center
                  tft.setTextColor(TFT_WHITE, COLOR_BG);
                  if (ringingAlarmNote.length() > 0) {
                      if (ringingAlarmNote.length() > 10) {
                          // Tự động xuống dòng nếu Note quá dài (max 20)
                          int splitIdx = ringingAlarmNote.lastIndexOf(' ', 12);
                          if (splitIdx == -1) splitIdx = 10; // Cắt cứng nếu không có khoảng trắng
                          
                          String line1 = ringingAlarmNote.substring(0, splitIdx);
                          String line2 = ringingAlarmNote.substring(splitIdx);
                          line2.trim(); // Cắt space dư
                          
                          tft.drawString(line1, 120, 85, 4); // Chữ to giữa màn hình dòng 1
                          tft.drawString(line2, 120, 115, 4); // Chữ to giữa màn hình dòng 2
                      } else {
                          tft.drawString(ringingAlarmNote, 120, 100, 4); // Chữ to giữa màn hình
                      }
                  } else {
                      tft.drawString(F("ALARM!"), 120, 100, 4); // Chữ to giữa màn hình
                  }
                  tft.drawString(F("Press button to dismiss"), 120, 200, 2); 
              }
          }
      }

      lastTimeStr = tStr;
      
      if (h == 0 && m == 0 && clockVisible()) drawMiddleInfo(); // Update date at midnight
  }
}

// 3. BOTTOM: Gauges - MAX SIZE
void updateGauges() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  
  // -- Debug Cảm biến DHT --
  Serial.print(F("DHT Debug - T: "));
  Serial.print(t);
  Serial.print(F("°C, H: "));
  Serial.print(h);
  Serial.println(F("%"));
  
  roomTemp = t;
  roomHum = h;
  // Quạt của Mè: nhiệt độ + độ ẩm trong phòng; nếu DHT hỏng thì dùng thời tiết ngoài trời
  if (!isnan(t) && !isnan(h)) me.climate(t, h, millis());
  else if (weatherLoaded && currentHum >= 0) me.climate((float)currentTemp, (float)currentHum, millis());
  else me.climate(NAN, NAN, millis());

  if(isnan(t)) {
      Serial.println(F("DHT Read Failed! Lỗi đọc cảm biến (Kiểm tra dây)"));
  }
  
  // --- Pin: Mè buồn ngủ khi pin yếu kéo dài (chỉ khi điện áp hợp lý: có pin thật) ---
  {
      float v = analogRead(A0) * (4.36 / 1023.0);
      if (v > 3.0 && v < 3.4) lowBatteryCount++; else lowBatteryCount = 0;
      me.setBatteryLow(lowBatteryCount >= 5);
  }
  if (isnan(t) || !clockVisible()) return;
  
  // Only redraw if values changed significantly
  if (abs(t - lastRenderedTemp) < 0.1 && abs(h - lastRenderedHum) < 1.0) {
      return; 
  }
  
  int r = 28;  // Tăng kích thước vòng cung (từ 24 lên 28)
  int yCenter = 265; // Đẩy toàn bộ cấu trúc xuống dưới thấp hơn (từ 240 lên 265)
  
  char tBuf[10]; sprintf_P(tBuf, PSTR("%.2fC"), t);
  char hBuf[10];  sprintf_P(hBuf, PSTR("%.2f%%"), h);
  
  // --- Tính toán % PIN thay cho % sóng Wi-Fi từ A0 ---
  int rawADC = analogRead(A0);
  
  // Hiệu chuẩn: Đo thực tế 4.2V tại pin, và 3.177V tại chân A0 sau trở 100k. 
  // Hệ số 4.36 sẽ tính ra chuẩn 4.2V khi ADC đạt ngưỡng ~985 (3.177V / 3.3V * 1023)
  float voltage = rawADC * (4.36 / 1023.0); 
  
  int batPct = 0;
  if(voltage >= 4.2) batPct = 100;
  else if(voltage <= 3.2) batPct = 0;
  else batPct = (voltage - 3.2) * 100.0 / (4.2 - 3.2);

  // Giới hạn hiển thị 0-100%
  if(batPct > 100) batPct = 100;
  if(batPct < 0) batPct = 0;

  char bBuf[10]; sprintf_P(bBuf, PSTR("%d%%"), batPct); 
  
  drawHalfGauge(45, yCenter, r, t, 0, 50, 0x921F, "T", String(tBuf)); // Purple
  drawHalfGauge(120, yCenter, r, h, 0, 100, 0x041F, "H", String(hBuf)); // Blue
  drawHalfGauge(195, yCenter, r, batPct, 0, 100, NEON_GREEN, "B", String(bBuf)); // Green (Pin)
  
  // In Debug pin
  Serial.print(F("Battery - ADC: ")); Serial.print(rawADC);
  Serial.print(F(" | Volt: ")); Serial.print(voltage);
  Serial.print(F("V | ")); Serial.print(batPct); Serial.println(F("%"));
  
  lastRenderedTemp = t;
  lastRenderedHum = h;
}

void setup() {
  Serial.begin(115200);
  Serial.printf_P(PSTR("\n[sys] boot, reset: %s, core %s, sdk %s\n"), ESP.getResetReason().c_str(),
                ESP.getCoreVersion().c_str(), ESP.getSdkVersion());

  // Kích hoạt Software & Hardware Watchdog (Tối đa 1.5 - 3.2s)
  ESP.wdtEnable(WDTO_8S); 

  // Khởi tạo LittleFS để lưu Báo Thức
  if(!LittleFS.begin()) {
    Serial.println(F("An Error has occurred while mounting LittleFS"));
  } else {
    loadLocationConfig();
    loadAlarmConfig();
  }

  // Cấu hình chân Buzzer
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW); // Tắt còi
  pinMode(SNOOZE_BTN_PIN, INPUT_PULLUP); // Nút chuyển trạng thái chuông

  // Manual Reset
  pinMode(5, OUTPUT); 
  digitalWrite(5, HIGH); delay(50);
  digitalWrite(5, LOW);  delay(100);
  digitalWrite(5, HIGH); delay(100);
  
  tft.init();
  tft.setRotation(2); // 180
  tft.fillScreen(COLOR_BG);

  // Đèn nền PWM trên D6 (sau tft.init vì SPI.begin() chiếm GPIO12 làm MISO)
  analogWriteRange(255);
  analogWriteFreq(1000);
  pinMode(BACKLIGHT_PIN, OUTPUT);
  setBacklight(100);

  me.begin(tft, RANDOM_REG32);
  
  dht.begin();
  setup_wifi();
  timeClient.begin();
  
  // Khai báo nút FLASH
  pinMode(SNOOZE_BTN_PIN, INPUT_PULLUP);
  
  // Wait for NTP Sync
  tft.drawString(F("Syncing Time..."), 120, 180, 4);
  Serial.print(F("Syncing Time"));
  Serial.println();
  // Mỗi lần thử chờ tối đa 1 s; sau 8 lần (2 vòng server) thì chạy tiếp,
  // maintainNtp() sẽ thử lại mỗi 15 s.
  for (int retry = 0; retry < 8 && !ntpTry(); retry++) delay(200);
  fetchWeather();
  
  tft.fillScreen(COLOR_BG);
  drawForecastTop();
  drawMiddleInfo();
  
  // Static Divider nằm dưới hoàn toàn biểu tượng
  tft.drawFastHLine(0, 220, 240, 0x39C7); // Grey Divider dời lại xuống 220
  
  // Fill Rect để clear khu vực Gauge 1 LẦN DUY NHẤT LÚC KHỞI ĐỘNG CHỨNG MINH BACKGROUND MỚI
  tft.fillRect(0, 221, 240, 99, COLOR_BG);
  
  // Khởi động Web Server
  server.on("/", HTTP_GET, [](){
    server.send_P(200, "text/html", index_html);
  });

  server.on("/api/alarms", HTTP_GET, [](){
      JsonDocument doc;
      doc.to<JsonArray>(); // Ép buộc biến rỗng thành mảng `[]` thay vì `null`
      for(int i=0; i<alarmCount; i++) {
          JsonObject obj = doc.add<JsonObject>();
          obj["time"] = alarmsList[i].time;
          obj["date"] = alarmsList[i].date;
          obj["note"] = alarmsList[i].note;
          obj["enabled"] = alarmsList[i].enabled;
          obj["sound"] = alarmsList[i].sound;
          obj["study"] = alarmsList[i].study;
      }
      String out;
      serializeJson(doc, out);
      server.send(200, "application/json", out);
  });

  server.on("/api/alarms", HTTP_POST, [](){
      if (server.hasArg("plain") && server.arg("plain").length() <= MAX_POST_BODY) {
          JsonDocument doc;
          DeserializationError err = deserializeJson(doc, server.arg("plain"));
          if (!err) {
              alarmCount = doc.size();
              if (alarmCount > MAX_ALARMS) alarmCount = MAX_ALARMS;
              
              for (int i=0; i<alarmCount; i++) {
                  alarmsList[i].time = doc[i]["time"] | "00:00";
                  alarmsList[i].date = doc[i]["date"] | "2024-01-01";
                  alarmsList[i].note = doc[i]["note"] | "";
                  alarmsList[i].enabled = doc[i]["enabled"] | false;
                  alarmsList[i].sound = doc[i]["sound"] | true;
                  alarmsList[i].study = doc[i]["study"] | false;
              }
              saveAlarmConfig();
              
              // Bật tiếng bíp xác nhận
              confirmationBeepPending = true;
              confirmationBeepEndTime = millis() + 500; // 500ms bít
              
              server.send(200, "text/plain", "OK");
              return;
          }
      }
      server.send(400, "text/plain", "Bad Request");
  });

  server.on("/api/location", HTTP_GET, [](){
      JsonDocument doc;
      doc["city"] = locConfig.city;
      doc["lat"] = locConfig.lat;
      doc["lon"] = locConfig.lon;
      String out;
      serializeJson(doc, out);
      server.send(200, "application/json", out);
  });

  server.on("/api/location", HTTP_POST, [](){
      if (server.hasArg("plain") && server.arg("plain").length() <= MAX_POST_BODY) {
          JsonDocument doc;
          DeserializationError err = deserializeJson(doc, server.arg("plain"));
          if (!err) {
              locConfig.city = doc["city"] | "HO CHI MINH";
              locConfig.lat = doc["lat"] | 10.82;
              locConfig.lon = doc["lon"] | 106.63;
              saveLocationConfig();
              
              // Cập nhật lại thời tiết và màn hình
              fetchWeather();
              needScreenRefresh = true;
              
              // Bật tiếng bíp xác nhận
              confirmationBeepPending = true;
              confirmationBeepEndTime = millis() + 500;
              
              server.send(200, "text/plain", "OK");
              return;
          }
      }
      server.send(400, "text/plain", "Bad Request");
  });

  // --- Mè ---
  server.on("/me", HTTP_GET, [](){
    server.send_P(200, "text/html; charset=utf-8", ME_HTML);
  });
  server.on("/api/me/clips", HTTP_GET, [](){
    String out;
    MePet::clipsJson(out);
    server.send(200, "application/json", out);
  });
  server.on("/api/me", HTTP_GET, [](){
    String out;
    const char* scr = screenOff ? "off" : (screenMode == SCREEN_ME ? "me" : screenMode == SCREEN_WRITE ? "write" : "clock");
    me.statusJson(out, scr, backlightPct);
    server.send(200, "application/json", out);
  });
  server.on("/api/me", HTTP_POST, [](){
    if (!me.ok()) { server.send(503, "text/plain", "Me not running"); return; }
    if (!server.hasArg("plain") || server.arg("plain").length() > MAX_POST_BODY) {
      server.send(400, "text/plain", "Bad Request"); return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "text/plain", "Bad JSON"); return; }
    if (isAlarmRinging) { server.send(409, "text/plain", "Alarm ringing"); return; }
    uint32_t now = millis();
    bool ok = false;
    auto toMe = [&]() {
      screenOff = false;
      if (screenMode != SCREEN_ME) showMeScreen();
    };
    if (doc["act"].is<const char*>()) {
      toMe();
      ok = me.act(doc["act"].as<const char*>(), now);
    } else if (doc["clip"].is<const char*>()) {
      toMe();
      ok = me.request(MePet::clipIndex(doc["clip"].as<const char*>()), now);
    } else if (!doc["fan"].isNull()) {
      me.setFanMode(doc["fan"].is<int>() ? doc["fan"].as<int>() : -1, now);
      ok = true;
    } else if (!doc["model"].isNull()) {
      me.setFanModel(doc["model"].is<int>() ? doc["model"].as<int>() : -1);
      ok = true;
    } else if (doc["sound"].is<const char*>()) {
      ok = me.playSound(doc["sound"].as<const char*>(), now);
    } else if (doc["screen"].is<const char*>()) {
      String v = doc["screen"].as<const char*>();
      ok = true;
      if (v == "me") toMe();
      else if (v == "clock") { screenOff = false; showClockScreen(); }
      else if (v == "off") { if (screenMode != SCREEN_ME) showMeScreen(); screenOff = true; }
      else ok = false;
    } else if (doc["cfg"].is<JsonObject>()) {
      JsonObject c = doc["cfg"];
      MePet::Settings& st = me.settings();
      auto pct = [](int v) { return (uint8_t)constrain(v, 0, 100); };
      st.blDay = pct(c["blDay"] | (int)st.blDay);
      st.blEvening = pct(c["blEvening"] | (int)st.blEvening);
      st.blNight = pct(c["blNight"] | (int)st.blNight);
      st.blSleep = pct(c["blSleep"] | (int)st.blSleep);
      st.sleepDim = c["sleepDim"] | st.sleepDim;
      st.nightOff = c["nightOff"] | st.nightOff;
      st.sound = c["sound"] | st.sound;
      st.volume = constrain((int)(c["volume"] | (int)st.volume), 1, 3);
      st.quietFrom = constrain((int)(c["quietFrom"] | (int)st.quietFrom), 0, 1439);
      st.quietTo = constrain((int)(c["quietTo"] | (int)st.quietTo), 0, 1439);
      me.applySettings();
      ok = me.saveSettings();
    }
    updateMeTimeAndBacklight();
    server.send(ok ? 200 : 400, "text/plain", ok ? "OK" : "Bad Request");
  });

  server.on("/stop_alarm", HTTP_GET, [](){
    if (isAlarmRinging) needScreenRefresh = true;
    isAlarmRinging = false;
    digitalWrite(BUZZER_PIN, LOW);
    
    server.sendHeader("Location", "/", true);
    server.send(302, "text/plain", "");
  });

  if (MDNS.begin("me")) MDNS.addService("http", "tcp", 80);  // http://me.local/write
  write.begin(tft);
  write.attach(server, {writeSync, []() { return isAlarmRinging; }, [](uint8_t k) {
    if (me.ok() && me.settings().sound && !me.quietNow())
      me.playSound(k == 0 ? "tick" : k == 1 ? "low" : "ting", millis());
  }});

  server.begin();
  Serial.println(F("Web Server Started"));

  updateClock(); // Initial draw
  updateGauges();

  if (me.ok()) {
    screenMode = SCREEN_ME;
    updateMeTimeAndBacklight();  // day / night known before the first picture (no double redraw)
    me.show(millis());
  }
}

// Cập nhật giờ cho Mè + độ sáng đèn nền theo giờ trong ngày
void updateMeTimeAndBacklight() {
  bool valid = timeClient.isTimeSet() && timeClient.getEpochTime() > 1700000000UL;
  int h = timeClient.getHours(), m = timeClient.getMinutes();
  uint16_t yday = 0;
  uint32_t eday = 0;
  if (valid) {
    time_t raw = timeClient.getEpochTime();  // local time (NTPClient adds the offset)
    yday = localtime(&raw)->tm_yday;
    eday = (uint32_t)(raw / 86400);
  }
  me.setTime(valid, h * 60 + m, yday, eday);
  int pct = 100;  // đồng hồ / báo thức: luôn sáng
  if (screenMode == SCREEN_ME && !isAlarmRinging) pct = screenOff ? 0 : me.backlightPct(valid, h);
  if (screenMode == SCREEN_WRITE && !isAlarmRinging) {  // writing: bright; 18-21h a little softer for the eyes
    pct = max<int>(80, me.settings().blDay);
    if (valid && h >= 18 && h < 21) pct = 70;
  }
  if (screenWakeActive() && pct < 20) pct = 20;  // vừa bấm nút trong lúc tối: sáng 30 s
  setBacklight(pct);
}

void showClockScreen() {
  write.hide();
  me.hide(millis());
  screenMode = SCREEN_CLOCK;
  clockScreenUntil = millis() + CLOCK_SCREEN_MS;
  needScreenRefresh = true;
}

void showMeScreen() {
  write.hide();
  screenMode = SCREEN_ME;
  if (!isAlarmRinging) me.show(millis());
  updateMeTimeAndBacklight();
}

void showWriteScreen() {
  if (screenMode == SCREEN_WRITE) return;
  me.hide(millis());
  screenOff = false;
  screenMode = SCREEN_WRITE;
  if (!isAlarmRinging) write.show(millis());
  updateMeTimeAndBacklight();
}

// Tập viết asked for another screen (lesson picked, celebration, rest, stop).
void writeSync() {
  uint8_t arg;
  WriteEngine::Next n;
  while ((n = write.take(arg)) != WriteEngine::N_NONE) {
    Serial.printf_P(PSTR("[write] -> %s %u heap %u\n"), n == WriteEngine::N_WRITE ? "write" : n == WriteEngine::N_ME ? "me" :
                    n == WriteEngine::N_CELEBRATE ? "celebrate" : n == WriteEngine::N_BREAK ? "break" : "rest", arg, ESP.getFreeHeap());
    switch (n) {
      case WriteEngine::N_WRITE: showWriteScreen(); break;
      case WriteEngine::N_ME: showMeScreen(); break;
      case WriteEngine::N_CELEBRATE:
        showMeScreen();
        if (!isAlarmRinging) me.act(write.celebrateClip(arg), millis());
        break;
      case WriteEngine::N_BREAK:
        showMeScreen();
        if (!isAlarmRinging) me.act("wake", millis());  // Mè stretches: a reminder for the child to stretch too
        break;
      case WriteEngine::N_REST:  // 15 minutes of writing: Mè yawns, enough for today
        showMeScreen();
        if (!isAlarmRinging) {
          me.request(MePet::clipIndex("sit_yawn"), millis());
          if (me.settings().sound && !me.quietNow()) me.playSound("yawn", millis());
        }
        break;
      default: break;
    }
  }
}

// Nút bấm (một nút D3):
//  1 bấm  -> Mè làm trò, luân phiên (gọi, đi dạo, vuốt, nhảy, chơi, nhảy tới lui, bướm, trốn tìm, rủ chơi,
//            chạy vòng); Mè đang ngủ -> chỉ giật tai
//            đang xem đồng hồ -> về Mè
//  2 bấm  -> đồng hồ 20 giây
//  giữ 2 s (Mè kêu "mew" báo hiệu), nhả trước 10 s -> ru ngủ <-> đánh thức
//  giữ 10 s -> reset Wi-Fi
//  màn đang tối -> bấm chỉ bật sáng 30 s;  đang báo thức -> chạm là tắt chuông
const unsigned long TAP_WINDOW_MS = 400, SLEEP_HOLD_MS = 2000, SCREEN_WAKE_MS = 30000;
unsigned long screenWakeUntil = 0;
bool screenWakeActive() { return (long)(screenWakeUntil - millis()) > 0; }

bool screenDark() { return screenMode == SCREEN_ME && !isAlarmRinging && (screenOff || backlightPct == 0); }

void wakeScreen() {
  screenOff = false;
  screenWakeUntil = millis() + SCREEN_WAKE_MS;
  updateMeTimeAndBacklight();
  Serial.println(F("[btn] screen on"));
}

void stopAlarmByButton() {
  Serial.println(F("[btn] alarm stopped"));
  isAlarmRinging = false;
  digitalWrite(BUZZER_PIN, LOW);
  needScreenRefresh = true;
}

void onTap(int taps) {
  if (!me.ok()) return;
  if (screenMode == SCREEN_WRITE) {  // 1 tap = +1 fish, 2 taps = next lesson
    if (taps >= 2) write.nextLesson(millis());
    else write.reward(millis());
    writeSync();
    return;
  }
  if (taps >= 3) {  // 3 taps = Mè goes to her litter box
    if (screenMode != SCREEN_ME) showMeScreen();
    me.act("litter", millis());
    Serial.println(F("[btn] x3 -> litter"));
    return;
  }
  if (taps >= 2) {
    showClockScreen();
    Serial.println(F("[btn] x2 -> clock"));
    return;
  }
  if (screenMode != SCREEN_ME) {
    showMeScreen();
    Serial.println(F("[btn] -> me"));
    return;
  }
  uint32_t now = millis();
  if (me.asleep()) {
    me.twitch(now);
    Serial.println(F("[btn] twitch"));
    return;
  }
  static const char ROT[][10] PROGMEM = {"call", "walk", "pet", "leap", "jump", "play", "cross", "hop",
                                          "butterfly", "pounce", "peek", "bow", "zoom"};
  static uint8_t r = 0;
  char act[10];
  strcpy_P(act, ROT[r]);
  me.act(act, now);
  r = (r + 1) % (sizeof(ROT) / sizeof(ROT[0]));
}

void onSleepHold() {
  if (!me.ok()) return;
  if (screenMode == SCREEN_WRITE) {  // hold 2 s: back to Mè
    write.stop();
    writeSync();
    return;
  }
  if (screenMode != SCREEN_ME) showMeScreen();
  me.act(me.asleep() ? "wake" : "sleep", millis());
  updateMeTimeAndBacklight();
}

// --- Đo tài nguyên (checklist docs/me_esp8266_resource_audit_checklist.md) ---
// "sys" qua Serial, và tự in mỗi 10 phút để soak test dài không cần gõ lệnh.
uint32_t loopMaxUs = 0, loopCount = 0, loopOver50ms = 0;
uint32_t heapMin = 0xFFFFFFFF;

void printSys(const char* why) {
  FSInfo fs;
  bool fsOk = LittleFS.info(fs);
  uint32_t heap = ESP.getFreeHeap();
  Serial.printf_P(PSTR("[sys] %s up %lus heap %u (min %u) maxblk %u frag %u%% stack %u "
                "loop max %lu us n %lu >50ms %lu cpu %u rssi %d ntp %d fs %u/%u sketch %u free %u\n"),
                why, millis() / 1000, heap, heapMin, ESP.getMaxFreeBlockSize(),
                ESP.getHeapFragmentation(), ESP.getFreeContStack(), (unsigned long)loopMaxUs,
                (unsigned long)loopCount, (unsigned long)loopOver50ms, ESP.getCpuFreqMHz(),
                WiFi.RSSI(), timeClient.isTimeSet() ? 1 : 0, fsOk ? (unsigned)fs.usedBytes : 0,
                fsOk ? (unsigned)fs.totalBytes : 0, ESP.getSketchSize(), ESP.getFreeSketchSpace());
  loopMaxUs = 0;
  loopCount = 0;
  loopOver50ms = 0;
}

void loopBody();
void loop() {
  uint32_t t0 = micros();
  loopBody();
  uint32_t dt = micros() - t0;
  if (dt > loopMaxUs) loopMaxUs = dt;
  if (dt > 50000) loopOver50ms++;
  loopCount++;
  uint32_t heap = ESP.getFreeHeap();
  if (heap < heapMin) heapMin = heap;
  static uint32_t lastSys = 0;
  if (millis() - lastSys >= 600000UL) {
    lastSys = millis();
    printSys("periodic");
  }
}

void loopBody() {
  // Reset Watchdog Timer để bo mạch không bị restart khi code đứng im
  ESP.wdtFeed(); 

  server.handleClient(); // Xử lý các request tới web UI
  
  unsigned long now = millis();
  
  // Kiểm tra trạng thái Wi-Fi không chặn (non-blocking status check)
  static unsigned long lastWifiCheck = 0;
  static bool wasDisconnected = false;
  if (now - lastWifiCheck > 2000) {
      if (WiFi.status() != WL_CONNECTED) {
          if (!wasDisconnected && clockVisible()) {
              // Vừa rớt mạng, in thông báo ra đáy màn hình
              tft.setTextDatum(BC_DATUM); // Cạnh Bottom Center
              tft.setTextColor(TFT_RED, COLOR_BG);
              // Nền đen để đè chữ, tránh nhòe
              tft.setTextPadding(240); 
              tft.drawString(F("RECONNECTING WI-FI..."), 120, 315, 2);
              tft.setTextPadding(0);
              wasDisconnected = true;
          }
          // Thử kết nối lại bằng default routine của ESP8266 (thường tự gọi, nhưng ép gọi cũng đc)
          // Không gọi quá nhiều lần để tránh chặn luồng.
      } else {
          if (wasDisconnected) {
              // Có mạng trở lại, xóa thông báo bằng nền đen
              if (clockVisible()) tft.fillRect(0, 300, 240, 20, COLOR_BG); 
              wasDisconnected = false;
              // Nếu bạn muốn ép update thời tiết ngay lập tức, bật lại dòng này:
              // lastWeatherUpdate = 0; 
          }
      }
      lastWifiCheck = now;
  }

  // Nút nhấn (D3 / FLASH): xem onTap()/onSleepHold() ở trên
  static unsigned long btnPressTime = 0, tapDeadline = 0;
  static bool btnIsPressed = false, longPressHandled = false, holdCued = false, pressUsed = false;
  static int taps = 0;

  if (digitalRead(SNOOZE_BTN_PIN) == LOW) {
      if (!btnIsPressed) {
          btnIsPressed = true;
          btnPressTime = millis();
          longPressHandled = holdCued = pressUsed = false;
          if (isAlarmRinging) { stopAlarmByButton(); pressUsed = true; taps = 0; }
          else if (screenDark()) { wakeScreen(); pressUsed = true; taps = 0; }
      } else {
          unsigned long held = millis() - btnPressTime;
          if (!pressUsed && !holdCued && held > SLEEP_HOLD_MS && me.ok()) {
              holdCued = true;  // báo hiệu: thả tay bây giờ là ru ngủ / đánh thức
              taps = 0;
              if (me.settings().sound) me.playSound("mew", millis());
          }
          // Đang nhấn giữ, kiểm tra xem đã qua 10 giây chưa
          if (!longPressHandled && held > WIFI_RESET_HOLD_MS) {
              longPressHandled = true;
              Serial.println(F("Long press detected: Resetting WiFi..."));
              me.hide(millis());
              setBacklight(100);
              tft.fillScreen(COLOR_BG);
              tft.setTextColor(TFT_WHITE, COLOR_BG);
              tft.setTextDatum(MC_DATUM);
              tft.drawString(F("RESETTING WI-FI..."), 120, 160, 4);
              digitalWrite(BUZZER_PIN, HIGH); // Kêu dài 1 giây báo hiệu đã reset
              delay(1000);
              digitalWrite(BUZZER_PIN, LOW);
              WiFiManager wifiManager;
              wifiManager.resetSettings();
              ESP.restart(); 
          }
      }
  } else if (btnIsPressed) {
      btnIsPressed = false;
      unsigned long held = millis() - btnPressTime;
      if (!pressUsed && !longPressHandled) {
          if (holdCued) onSleepHold();
          else if (held > 50) { taps++; tapDeadline = millis() + TAP_WINDOW_MS; }  // chống dội 50 ms
      }
  }
  if (taps && !btnIsPressed && (long)(millis() - tapDeadline) >= 0) {
      onTap(taps);
      taps = 0;
  }

  // Hết 20 giây xem đồng hồ -> quay lại Mè
  if (screenMode == SCREEN_CLOCK && me.ok() && !isAlarmRinging && (long)(now - clockScreenUntil) >= 0) {
      showMeScreen();
  }

  // Lệnh debug qua Serial: "me stat", "me play sit_breeze_L", "me fan 2", "me model 1"
  static String serialLine;
  while (Serial.available()) {
      char ch = Serial.read();
      if (ch == '\n' || ch == '\r') {
          serialLine.trim();
          if (serialLine.startsWith("me")) me.command(serialLine, millis());
          // giả lập nút (kiểm thử): btn = 1 bấm, btn2 = 2 bấm, btnhold = giữ 2 s
          else if (serialLine == "btn") { if (isAlarmRinging) stopAlarmByButton(); else if (screenDark()) wakeScreen(); else onTap(1); }
          else if (serialLine == "btn2") onTap(2);
          else if (serialLine == "btn3") onTap(3);
          else if (serialLine == "wr") write.printStat();
          else if (serialLine == "wr tired") write.debugTired();
          else if (serialLine == "btnhold") onSleepHold();
          else if (serialLine == "sys") printSys("cmd");
          serialLine = "";
      } else if (serialLine.length() < 64) {
          serialLine += ch;
      }
  }

  static unsigned long lastMeTime = 0;
  if (now - lastMeTime > 1000) {
      updateMeTimeAndBacklight();
      lastMeTime = now;
  }

  if (now - lastTimeUpdate > 1000 && !isAlarmRinging) {
    updateClock();
    lastTimeUpdate = now;
  }

  if (now - lastSensorUpdate > 3000) { // đọc cảm biến cả khi đang báo thức / màn Mè (quạt của Mè)
    updateGauges();
    lastSensorUpdate = now;
  }
  
  // Lấy thời tiết (chặn tới ~10 s): chỉ khi Mè không đang diễn một clip
  if (now - lastWeatherUpdate > 30 * 60 * 1000 && !isAlarmRinging && !me.busy()) {
     fetchWeather();
     if (clockVisible()) {
         drawForecastTop();
         drawMiddleInfo();
     }
     lastWeatherUpdate = now;
  }
  
  // Xác nhận lưu tiếng Beep
  if (confirmationBeepPending) {
      if ((long)(now - confirmationBeepEndTime) < 0) {
          if (me.soundBusy()) me.stopSound();
          digitalWrite(BUZZER_PIN, HIGH);
      } else {
          digitalWrite(BUZZER_PIN, LOW);
          confirmationBeepPending = false;
      }
  }
  // Xử lý còi báo động non-blocking (Kêu nhịp điệu từ chậm đến siêu nhanh)
  else if (isAlarmRinging) {
      if ((long)(now - alarmStopTimeout) > 0) {
          isAlarmRinging = false;
          digitalWrite(BUZZER_PIN, LOW); // Hết giờ tự tắt
          needScreenRefresh = true;
      } else {
          if (ringingAlarmSound) {
              unsigned long elapsed = now - alarmStartTime;
              unsigned long interval = 600; // Mặc định chậm 600ms
              if (elapsed > 45000) interval = 100; // 15 giây cuối cực nhanh
              else if (elapsed > 30000) interval = 200; // Nhanh dần
              else if (elapsed > 15000) interval = 400; // Hơi nhanh
              
              if (now - lastBuzzerToggle > interval) {
                  buzzerState = !buzzerState;
                  digitalWrite(BUZZER_PIN, buzzerState ? HIGH : LOW);
                  lastBuzzerToggle = now;
              }
          } else {
              digitalWrite(BUZZER_PIN, LOW); // Silent alarm mode
          }
      }
  } else if (!me.soundBusy()) {
      digitalWrite(BUZZER_PIN, LOW); // Đảm bảo còi tắt (trừ khi Mè đang kêu)
  }
  me.soundTick(millis());
  MDNS.update();
  
  if (needScreenRefresh && screenMode == SCREEN_WRITE && !isAlarmRinging) {
      needScreenRefresh = false;  // after an alarm: draw the page again
      write.show(millis());
  }
  if (needScreenRefresh && screenMode == SCREEN_ME && me.ok() && !isAlarmRinging) {
      needScreenRefresh = false;  // hết báo thức / đổi vị trí: vẽ lại Mè
      me.show(millis());
  }
  if (needScreenRefresh) {
      needScreenRefresh = false;
      tft.fillScreen(COLOR_BG);
      tft.drawFastHLine(0, 220, 240, 0x39C7); // Grey Divider
      tft.fillRect(0, 221, 240, 99, COLOR_BG);
      
      // Khởi chạy lại MỌI THỨ
      lastTimeStr = ""; // Xóa cache giờ để ép vẽ lại
      lastRenderedTemp = -999; // Xóa cache nhiệt độ 
      lastRenderedHum = -999;
      lastTimeUpdate = 0;
      
      updateClock();
      drawForecastTop();
      drawMiddleInfo();
      updateGauges();
  }

  // Mè: vẽ khung hình kế tiếp (quạt + mèo) khi đang ở màn hình Mè
  if (screenMode == SCREEN_ME && !isAlarmRinging) me.update(millis());
  if (studyAt && (long)(millis() - studyAt) >= 0) {
    studyAt = 0;
    if (!isAlarmRinging) { write.startNow(millis()); writeSync(); }
  }
  if (!isAlarmRinging) { write.update(millis()); writeSync(); }
}
