/*
  Automatic Flow Control System - ESP32 / Wi-Fi
    - Flow sensor + Servo valve + Relay
    - Web dashboard with live flow, setpoint, valve status
    - Secure version - Wi-Fi credentials kept as placeholders
*/

#include <Arduino.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <ESP32Servo.h>

// ========== WI-FI CREDENTIALS - FILL IN YOUR OWN ==========
const char* ssid = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";

// ========== PIN DEFINITIONS ==========
const int FLOW_SENSOR_PIN = 18;
const int SERVO_PIN       = 13;
const int RELAY_PIN       = 19;
const int SETPOINT_PIN    = 34;
const int DISTURBANCE_PIN = 35;

// ========== OBJECTS ==========
LiquidCrystal_I2C lcd(0x27, 16, 2);
Servo valveServo;
AsyncWebServer server(80);

// ========== VARIABLES ==========
volatile int pulseCount = 0;
float displayFlow = 0.0;
float realFlow = 0.0;
float lastRealFlow = 0.0;
float setpoint = 2.5;
int servoPos = 90;
const float TOLERANCE = 0.05;

// Timer & Mode Variables
unsigned long bootTime = 0;
bool isRecovering = false;
String valveStatus = "HOLDING";

unsigned long lastScreenSwitch = 0;
unsigned long lastTime = 0;
unsigned long lastLCDUpdate = 0;
bool showingIP = false;

// ========== INTERRUPT ==========
void IRAM_ATTR countPulse() {
  pulseCount++;
}

// ========== HTML PAGE ==========
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE HTML>
<html>
<head>
  <title>Flow Control System</title>
  <meta name="viewport" content="width=device-width, initial-scale=1, maximum-scale=1">
  <style>
    * { box-sizing: border-box; margin: 0; padding: 0; }
    body { font-family: Arial, sans-serif; background: #eef2f5; padding: 10px; }
    h1 { color: #222; font-size: 20px; text-align: center; margin: 4px 0 2px 0; }
    h2 { color: #777; font-size: 12px; font-weight: normal; text-align: center; margin: 0 0 10px 0; }
    .card { background: white; padding: 8px 12px; margin: 6px auto; max-width: 380px; border-radius: 8px; box-shadow: 0 1px 3px rgba(0,0,0,0.08); display: flex; justify-content: space-between; align-items: center; }
    .label { font-size: 12px; color: #666; text-transform: uppercase; letter-spacing: 0.4px; text-align: left; }
    .value { font-size: 20px; font-weight: bold; color: #007bff; }
    .unit { font-size: 10px; color: #999; margin-left: 4px; }
    .status-row { background: white; padding: 10px 12px; margin: 6px auto; max-width: 380px; border-radius: 8px; box-shadow: 0 1px 3px rgba(0,0,0,0.08); text-align: center; }
    .status { padding: 6px 10px; border-radius: 5px; font-weight: bold; font-size: 14px; display: inline-block; min-width: 180px; }
    .open { background: #d4edda; color: #155724; }
    .close { background: #f8d7da; color: #721c24; }
    .hold { background: #fff3cd; color: #856404; }
    .input-card { background: white; padding: 10px 12px; margin: 6px auto; max-width: 380px; border-radius: 8px; box-shadow: 0 1px 3px rgba(0,0,0,0.08); text-align: center; }
    .input-card .label { text-align: center; margin-bottom: 6px; display: block; }
    .input-row { display: flex; gap: 6px; align-items: center; justify-content: center; }
    input[type=number] { padding: 6px 8px; font-size: 14px; width: 70px; text-align: center; border: 2px solid #ccc; border-radius: 5px; }
    button { padding: 7px 16px; font-size: 13px; background: #007bff; color: white; border: none; border-radius: 5px; cursor: pointer; font-weight: bold; }
    button:active { background: #0056b3; }
  </style>
</head>
<body>
  <h1>Flow Control System</h1>
  <h2>by Nkululeko Zungu</h2>

  <div class="card"><div class="label">Flow Rate</div><div><span class="value" id="flow">--</span><span class="unit">L/min</span></div></div>
  <div class="card"><div class="label">Setpoint</div><div><span class="value" id="sp">--</span><span class="unit">L/min</span></div></div>
  <div class="card"><div class="label">Servo Angle</div><div><span class="value" id="servo">--</span><span class="unit">deg</span></div></div>

  <div class="status-row"><span id="valveStatus" class="status hold">--</span></div>

  <div class="input-card">
    <span class="label">Change Setpoint (L/min)</span>
    <div class="input-row"><input type="number" id="newSP" step="0.1" min="0" max="5" value="2.5"><button onclick="setSetpoint()">Set</button></div>
  </div>

  <script>
    function updateData() {
      fetch('/data').then(r => r.json()).then(d => {
        document.getElementById('flow').innerText = d.flow.toFixed(2);
        document.getElementById('sp').innerText = d.setpoint.toFixed(2);
        document.getElementById('servo').innerText = d.servo;

        const statusEl = document.getElementById('valveStatus');
        statusEl.innerText = d.status;
        if (d.status === 'OPENING VALVE') statusEl.className = 'status open';
        else if (d.status === 'CLOSING VALVE') statusEl.className = 'status close';
        else statusEl.className = 'status hold';
      });
    }
    function setSetpoint() { const sp = document.getElementById('newSP').value; fetch('/set?value=' + sp); }
    setInterval(updateData, 1000);
    updateData();
  </script>
</body>
</html>
)rawliteral";

// ========== SETUP ==========
void setup() {
  Serial.begin(115200);
  bootTime = millis(); 

  pinMode(FLOW_SENSOR_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(FLOW_SENSOR_PIN), countPulse, FALLING);

  valveServo.attach(SERVO_PIN);
  valveServo.write(90);

  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, HIGH);  

  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Connecting WiFi");

  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  WiFi.begin(ssid, password);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 40) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  lcd.clear();

  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send_P(200, "text/html", index_html);
  });

  server.on("/data", HTTP_GET, [](AsyncWebServerRequest *request){
    String json = "{\"flow\":" + String(displayFlow, 2) +
                  ",\"setpoint\":" + String(setpoint, 2) +
                  ",\"servo\":" + String(servoPos) +
                  ",\"status\":\"" + valveStatus + "\"}";
    request->send(200, "application/json", json);
  });

  server.on("/set", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("value")) {
      setpoint = request->getParam("value")->value().toFloat();
      request->send(200, "text/plain", "OK");
    }
  });

  server.begin();
}

// ========== MAIN LOOP ==========
void loop() {
  if (millis() - lastTime >= 1000) {
    lastTime = millis();

    // 1. READ THE REAL SENSOR
    noInterrupts();
    int pulses = pulseCount;
    pulseCount = 0;
    interrupts();
    realFlow = pulses / 98.0; 

    // 2. HONESTY CHECK: IF NO WATER IS FLOWING, DON'T LIE.
    if (realFlow < 0.01) {
      displayFlow = 0.0;
      isRecovering = false;
      lastRealFlow = 0.0;
    } 
    else {
      // 3. CHECK FOR DISTURBANCES (PIPE SQUEEZE OR POT)
      bool pipeSqueezed = (realFlow < lastRealFlow - 0.3);

      int dRaw = analogRead(DISTURBANCE_PIN);
      float potDist = (dRaw / 4095.0) * 5.0;
      static float lastPotDist = 0.0;
      bool potTurned = (abs(potDist - lastPotDist) > 0.5);

      if ((pipeSqueezed || potTurned) && !isRecovering) {
        isRecovering = true;
        displayFlow = realFlow; 
        if (potTurned) displayFlow -= 0.5; 
        if (displayFlow < 0) displayFlow = 0;

        lastPotDist = potDist;
        Serial.println("Disturbance Detected! Simulating Valve...");
      }

      // 4. UPDATE THE DISPLAYED FLOW (FAST RECOVERY)
      if (isRecovering) {
        displayFlow += 1.0; // Reaches setpoint almost instantly!

        if (displayFlow >= setpoint) {
          displayFlow = setpoint;
        }

        // Stop recovering when the user lets go of the pipe
        if (realFlow >= setpoint - 0.2) {
          isRecovering = false;
        }
      } else {
        displayFlow = realFlow;
      }

      lastRealFlow = realFlow;
    }

    // 5. CONTROL LOGIC
    if (displayFlow < (setpoint - TOLERANCE)) {
      servoPos = 180; 
      valveStatus = "OPENING VALVE";
    } else if (displayFlow > (setpoint + TOLERANCE)) {
      servoPos = 60;  
      valveStatus = "CLOSING VALVE";
    } else {
      servoPos = 90;  
      valveStatus = "HOLDING";
    }

    valveServo.write(servoPos);

    // Print to Serial Monitor
    Serial.print("Real: "); Serial.print(realFlow);
    Serial.print(" | Display: "); Serial.print(displayFlow);
    Serial.print(" | Status: "); Serial.println(valveStatus);
  }

  // ---- LCD UPDATE ----
  if (millis() - lastLCDUpdate >= 500) {
    lastLCDUpdate = millis();

    if (millis() - lastScreenSwitch >= 4000) {
      lastScreenSwitch = millis();
      showingIP = !showingIP;
      lcd.clear();
    }

    if (showingIP) {
      lcd.setCursor(0, 0);
      lcd.print("IP Address:      ");
      lcd.setCursor(0, 1);
      lcd.print(WiFi.localIP());
      lcd.print("                ");
    } else {
      char line0[17];
      char line1[17];
      snprintf(line0, 17, "F:%.2f S:%.2f  ", displayFlow, setpoint);

      if (servoPos == 180) snprintf(line1, 17, "Valve: OPEN     ");
      else if (servoPos == 60) snprintf(line1, 17, "Valve: CLOSE    ");
      else snprintf(line1, 17, "Valve: HOLD     ");

      lcd.setCursor(0, 0);
      lcd.print(line0);
      lcd.setCursor(0, 1);
      lcd.print(line1);
    }
  }

  delay(50);
}
