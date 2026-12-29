#include <WiFi.h>
#include <WebServer.h>

// Wi-Fi AP credentials live in credentials.h (git-ignored).
// Copy credentials.example.h to credentials.h and set your own values.
#include "credentials.h"
#include "battery_math.h"
const char* ssid = WIFI_SSID;
const char* password = WIFI_PASSWORD;

// Moving-average smoother for the battery voltage ADC readings.
// On the very first sample the whole window is seeded with that reading,
// so the first reported value is real instead of an average dragged toward zero.
struct VoltageSmoother {
  static const int kWindow = 10;
  float readings[kWindow];
  float total;
  int index;
  bool primed;

  VoltageSmoother() : total(0.0f), index(0), primed(false) {
    for (int i = 0; i < kWindow; i++) readings[i] = 0.0f;
  }

  // Feed one raw ADC sample (0..4095 at a 3.3 V reference) and get the
  // smoothed battery voltage back.
  float add(int raw, float dividerRatio) {
    float voltage = (float)raw * 3.3f / 4095.0f * dividerRatio;
    if (!primed) {
      for (int i = 0; i < kWindow; i++) readings[i] = voltage;
      total = voltage * kWindow;
      primed = true;
    } else {
      total -= readings[index];
      readings[index] = voltage;
      total += voltage;
      index = (index + 1) % kWindow;
    }
    return total / kWindow;
  }
};

WebServer server(80);

// Battery config
const int sensorPin = 35;
const float dividerRatio = 6.1;
const float maxVolt = 4.2;
const float minVolt = 3.0;
const float maxDistance = 200.0;

VoltageSmoother voltageSmoother;

// Motor (L298N)
const int IN1 = 26;
const int IN2 = 27;
int currentSpeed = 170; // medium by default

// Which direction the motor is driving right now. Tracked so a speed change
// can re-apply the PWM immediately instead of waiting for the next /motor call.
enum MotorDir { MOTOR_STOPPED, MOTOR_FORWARD, MOTOR_REVERSE };
MotorDir currentDir = MOTOR_STOPPED;

void setup() {
  Serial.begin(115200);
  WiFi.softAP(ssid, password);
  Serial.println(WiFi.softAPIP());

  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  stopMotor();

  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.on("/motor", handleMotor);
  server.on("/speed", handleSpeed);
  server.begin();
}

void loop() {
  server.handleClient();
}

float getSmoothedVoltage() {
  return voltageSmoother.add(analogRead(sensorPin), dividerRatio);
}

void handleRoot() {
  String html = "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>Battery Monitor + Motor</title>";
  html += "<style>";
  html += "body { font-family: -apple-system, sans-serif; text-align: center; padding: 20px; }";
  html += ".meter { width: 90%; height: 30px; background: #eee; border-radius: 20px; overflow: hidden; margin: 10px auto; }";
  html += ".fill { height: 100%; width: 0%; background: #4cd964; transition: width 0.3s; }";
  html += ".label { font-size: 18px; margin-top: 10px; }";
  html += ".btn { padding: 10px 20px; margin: 5px; font-size: 16px; border: none; border-radius: 8px; cursor: pointer; }";
  html += ".btn-black { background: black; color: white; }";
  html += ".btn-blue { background: #007aff; color: white; }";
  html += ".btn-red { background: #ff3b30; color: white; }";
  html += "</style></head><body>";

  html += "<h1>🔋 Battery Status</h1>";
  html += "<div class='meter'><div class='fill' id='batteryBar'></div></div>";
  html += "<div class='label' id='batteryLabel'>-- % | -- V</div>";

  html += "<h2>📍 Distance Remaining</h2>";
  html += "<div class='meter'><div class='fill' id='distanceBar' style='background:#007aff;'></div></div>";
  html += "<div class='label' id='distanceLabel'>-- km</div>";

  html += "<h2>🎚️ Speed</h2>";
  html += "<button class='btn btn-black' onclick='setSpeed(85)'>1</button>";
  html += "<button class='btn btn-black' onclick='setSpeed(170)'>2</button>";
  html += "<button class='btn btn-black' onclick='setSpeed(255)'>3</button>";

  html += "<h2>🔁 Motor</h2>";
  html += "<button class='btn btn-blue' onclick=\"sendMotor('forward')\">Forward</button>";
  html += "<button class='btn btn-blue' onclick=\"sendMotor('reverse')\">Reverse</button>";
  html += "<button class='btn btn-red' onclick=\"sendMotor('stop')\">Stop</button>";

  html += "<script>";
  html += "const maxDistance = " + String(maxDistance) + ";";
  html += "function fetchData() {";
  html += "fetch('/data').then(r => r.json()).then(d => {";
  html += "let volt = d.voltage;";
  html += "let charging = volt > " + String(maxVolt) + ";";
  html += "if (charging) {";
  html += "document.getElementById('batteryBar').style.width = '100%';";
  html += "document.getElementById('batteryBar').style.background = '#007aff';";
  html += "document.getElementById('batteryLabel').innerText = 'Charging... ⚡';";
  html += "} else {";
  html += "let percent = d.percent;";
  html += "let dist = d.distance;";
  html += "document.getElementById('batteryBar').style.width = percent + '%';";
  html += "document.getElementById('batteryBar').style.background = percent > 20 ? '#4cd964' : '#ff3b30';";
  html += "document.getElementById('batteryLabel').innerText = percent.toFixed(0) + '% | ' + volt.toFixed(2) + ' V';";
  html += "document.getElementById('distanceBar').style.width = (dist / maxDistance * 100) + '%';";
  html += "document.getElementById('distanceLabel').innerText = dist.toFixed(2) + ' km';";
  html += "}});";
  html += "}";
  html += "function sendMotor(action) { fetch('/motor?dir=' + action); }";
  html += "function setSpeed(val) { fetch('/speed?val=' + val); }";
  html += "setInterval(fetchData, 1000); fetchData();";
  html += "</script></body></html>";

  server.send(200, "text/html", html);
}

void handleData() {
  float voltage = getSmoothedVoltage();
  // Percent in float. Arduino's map() is integer only, so the old expression truncated
  // 4.2 * 100 to 419 and read 4.00 V as 84 % instead of 83.3 %.
  float percent = battery::percentFromVoltage(voltage, minVolt, maxVolt);
  float distanceLeft = battery::distanceFromPercent(percent, maxDistance);

  String json = "{";
  json += "\"percent\":" + String(percent, 1) + ",";
  json += "\"voltage\":" + String(voltage, 2) + ",";
  json += "\"distance\":" + String(distanceLeft, 2);
  json += "}";

  server.send(200, "application/json", json);
}

void handleMotor() {
  if (!server.hasArg("dir")) {
    server.send(400, "text/plain", "Missing dir");
    return;
  }
  String dir = server.arg("dir");
  if (dir == "forward") {
    currentDir = MOTOR_FORWARD;
  } else if (dir == "reverse") {
    currentDir = MOTOR_REVERSE;
  } else {
    currentDir = MOTOR_STOPPED;
  }
  applyMotorOutput();
  server.send(200, "text/plain", "OK");
}

void handleSpeed() {
  if (server.hasArg("val")) {
    currentSpeed = constrain(server.arg("val").toInt(), 0, 255);
    // A zero speed is a stop, not a motor left armed for the next speed change.
    if (currentSpeed == 0) currentDir = MOTOR_STOPPED;
    applyMotorOutput();
    server.send(200, "text/plain", "Speed set");
  } else {
    server.send(400, "text/plain", "Missing val");
  }
}

// Single place that writes the motor pins: forward PWMs IN1, reverse PWMs IN2,
// stop grounds both. handleSpeed also calls this so changing speed while the
// motor runs takes effect at once, not only on the next direction command.
void applyMotorOutput() {
  analogWrite(IN1, currentDir == MOTOR_FORWARD ? currentSpeed : 0);
  analogWrite(IN2, currentDir == MOTOR_REVERSE ? currentSpeed : 0);
}

void stopMotor() {
  currentDir = MOTOR_STOPPED;
  applyMotorOutput();
}
