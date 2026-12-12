#include <ESP8266HTTPClient.h>
#include <BearSSLHelpers.h>
#include <CertStoreBearSSL.h>
#include <ESP8266WiFi.h>
#include <ESP8266WiFiAP.h>
#include <ESP8266WiFiGeneric.h>
#include <ESP8266WiFiMulti.h>
#include <ESP8266WiFiScan.h>
#include <ESP8266WiFiSTA.h>
#include <ESP8266WiFiType.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
//#include <WiFiClientSecureAxTLS.h>
//#include <WiFiClientSecureBearSSL.h>
#include <WiFiServer.h>
#include <WiFiServerSecure.h>
//#include <WiFiServerSecureAxTLS.h>
//#include <WiFiServerSecureBearSSL.h>
#include <WiFiUdp.h>
#include <SPI.h>
#include <PubSubClient.h>
#include <ESP8266WebServer.h>
#include <ArduinoOTA.h>
#include <Updater.h>

boolean PublishOK = false;
const char * ssid = "ssid";
const char * password = "password";
const char * otaUsername = "gate-admin";
const char * otaPassword = "CHANGE_THIS_TO_A_LONG_RANDOM_PASSWORD";

#define ROSSO 14
#define VERDE 4
#define BLU   12

#define INPUT_LAMPADINA 5

//circa mezzora
#define SendLoop 9000

int ValuePrec;

const char* mqtt_server = "192.168.1.12";
WiFiClient espClient;
PubSubClient client(espClient);



/*OTA*/
ESP8266WebServer oserver(80);
bool otaStarted = false;
bool updateStarted = false;
bool updateSucceeded = false;
bool mqttAttempted = false;
unsigned long lastMqttAttempt = 0;
/* Style */
String style =
"<style>#file-input,input{width:100%;height:44px;border-radius:4px;margin:10px auto;font-size:15px}"
"input{background:#f1f1f1;border:0;padding:0 15px}body{background:#3498db;font-family:sans-serif;font-size:14px;color:#777}"
"#file-input{padding:0;border:1px solid #ddd;line-height:44px;text-align:left;display:block;cursor:pointer}"
"#bar,#prgbar{background-color:#f1f1f1;border-radius:10px}#bar{background-color:#3498db;width:0%;height:10px}"
"form{background:#fff;max-width:258px;margin:75px auto;padding:30px;border-radius:5px;text-align:center}"
".btn{background:#3498db;color:#fff;cursor:pointer}</style>";

/* Server Index Page */
String serverIndex = 
"<form method='POST' action='#' enctype='multipart/form-data' id='upload_form'>"
"<input type='file' name='update' id='file' onchange='sub(this)' style=display:none>"
"<label id='file-input' for='file'>   Choose file...</label>"
"<input type='submit' class=btn value='Update'>"
"<br><br>"
"<div id='prg'></div>"
"<br><div id='prgbar'><div id='bar'></div></div><br></form>"
"<script>"
"var fileInput = document.getElementById('file');"
"var progress = document.getElementById('prg');"
"var bar = document.getElementById('bar');"
"fileInput.addEventListener('change', function() {"
"document.getElementById('file-input').textContent = fileInput.files.length ? fileInput.files[0].name : 'Choose file...';"
"});"
"document.getElementById('upload_form').addEventListener('submit', function(event) {"
"event.preventDefault();"
"if (!fileInput.files.length) { progress.textContent = 'Select a firmware file'; return; }"
"var request = new XMLHttpRequest();"
"request.open('POST', '/update');"
"request.upload.addEventListener('progress', function(event) {"
"if (event.lengthComputable) {"
"var percent = Math.round(event.loaded / event.total * 100);"
"progress.textContent = 'Progress: ' + percent + '%';"
"bar.style.width = percent + '%';"
"}"
"});"
"request.addEventListener('load', function() {"
"progress.textContent = request.status === 200 ? 'Update complete. Restarting...' : 'Update failed';"
"});"
"request.addEventListener('error', function() { progress.textContent = 'Connection error'; });"
"request.send(new FormData(this));"
"});"
"</script>" + style;
/*END OTA*/

bool requireOtaAuthentication()
{
  if (oserver.authenticate(otaUsername, otaPassword))
  {
    return true;
  }
  oserver.requestAuthentication();
  return false;
}

void setup() 
{
    
  pinMode(LED_BUILTIN, OUTPUT);
  
  pinMode(INPUT_LAMPADINA, INPUT);
  
  pinMode(ROSSO, OUTPUT);
  pinMode(BLU, OUTPUT);
  pinMode(VERDE, OUTPUT);
  
  digitalWrite(ROSSO, HIGH);
  
  Serial.begin(115200);
  IPAddress ip(192, 168, 1, 7);
  IPAddress gateway(192, 168, 1, 254);
  IPAddress subnet(255, 255, 255, 0);
  WiFi.mode(WIFI_STA);
  WiFi.config(ip, gateway, subnet);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, password);

  ResetLeds();
  client.setServer(mqtt_server, 1883);
  client.setSocketTimeout(2);
  
  /*OTA*/
  oserver.on("/", HTTP_GET, []() {
    if (!requireOtaAuthentication()) return;
    oserver.sendHeader("Connection", "close");
    oserver.send(200, "text/html", serverIndex);
  });
  oserver.on("/serverIndex", HTTP_GET, []() {
    if (!requireOtaAuthentication()) return;
    oserver.sendHeader("Connection", "close");
    oserver.send(200, "text/html", serverIndex);
  });
  oserver.on("/update", HTTP_POST, []() {
    if (!requireOtaAuthentication()) return;
    oserver.sendHeader("Connection", "close");
    if (updateSucceeded && !Update.hasError()) {
      oserver.send(200, "text/plain", "OK");
      delay(100);
      ESP.restart();
    } else {
      oserver.send(500, "text/plain", "FAIL");
    }
  }, []() {
    if (!oserver.authenticate(otaUsername, otaPassword)) return;
    HTTPUpload& upload = oserver.upload();
    if (upload.status == UPLOAD_FILE_START) {
      Serial.printf("Update: %s\n", upload.filename.c_str());
      updateSucceeded = false;
      const size_t maxSketchSpace = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
      updateStarted = Update.begin(maxSketchSpace);
      if (!updateStarted) Update.printError(Serial);
    } else if (upload.status == UPLOAD_FILE_WRITE) {
      if (!updateStarted || Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
        updateSucceeded = false;
        Update.printError(Serial);
      }
    } else if (upload.status == UPLOAD_FILE_END) {
      if (updateStarted && Update.end(true)) {
        updateSucceeded = true;
        Serial.printf("Update Success: %u\nRebooting...\n", upload.totalSize);
      } else {
        updateSucceeded = false;
        Update.printError(Serial);
      }
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
      updateSucceeded = false;
    }
  });
  oserver.begin();
/*END OTA*/

  mqttAttempted = false;
}

void ResetLeds() 
{
  digitalWrite(ROSSO, LOW);
  digitalWrite(VERDE, LOW);
  digitalWrite(BLU, LOW);
}

int counterVolte = SendLoop-10;


void reconnect() {
  if (WiFi.status() != WL_CONNECTED) return;

  const unsigned long now = millis();
  if (mqttAttempted && now - lastMqttAttempt < 5000) return;

  mqttAttempted = true;
  lastMqttAttempt = now;
  if (client.connect("GateClient", "mqtt_user", "password")) {
    Serial.println("connected");
  } else {
    Serial.print("failed, rc=");
    Serial.print(client.state());
    Serial.println(" try again in 5 seconds");
  }
}

void handleOtaServices()
{
  oserver.handleClient();
  if (WiFi.status() != WL_CONNECTED) return;

  if (!otaStarted) {
    ArduinoOTA.setHostname("Gate");
    ArduinoOTA.setPassword(otaPassword);
    ArduinoOTA.begin();
    otaStarted = true;
    Serial.println("ArduinoOTA ready");
  }
  ArduinoOTA.handle();
}

void otaAwareDelay(unsigned long duration)
{
  const unsigned long startedAt = millis();
  while (millis() - startedAt < duration) {
    handleOtaServices();
    delay(1);
  }
}

boolean sendMQTT(unsigned char value)
{
  boolean pub;
  String tempString;
  char buffertempString[100];
  tempString = "{\"Status\" : \"" + String(value)+"\", ";
  tempString += "\"Signal\" : \"" + String(WiFi.RSSI())+"\"";
  tempString += "}";
  tempString.toCharArray(buffertempString,100);
  pub = client.publish("Cancello", buffertempString);
  return pub;  
}

void loop() 
{
  handleOtaServices();

  counterVolte++;
  if(counterVolte < SendLoop) 
  {
    if (WiFi.status() == WL_CONNECTED) 
    {
      digitalWrite(VERDE, HIGH);
      if (!client.connected()) 
      {
        reconnect();
      }
      client.loop();
    } 
    else 
    {
      digitalWrite(ROSSO, HIGH);
    }
    
    
    otaAwareDelay(100);
    ResetLeds();
    otaAwareDelay(100);

    if ((ValuePrec != digitalRead(INPUT_LAMPADINA)) || ((counterVolte > 10) && (PublishOK == false))) //ogni 2 secondi se la risposta è negativa
    {
      counterVolte = 30000;
      ValuePrec = digitalRead(INPUT_LAMPADINA);
    }
  }
  else
  {
    if (WiFi.status() == WL_CONNECTED) 
    {
      if (!client.connected()) 
      {
        reconnect();
      }
      client.loop();
      if (client.connected()) 
      {
        ResetLeds();
        digitalWrite(BLU, HIGH);
        if (digitalRead(INPUT_LAMPADINA)) 
        {
          otaAwareDelay(500);
          PublishOK = sendMQTT(1);
        } 
        else
        {
          otaAwareDelay(500);
          PublishOK = sendMQTT(0);
        }
    
        if (PublishOK == false) 
        {
          otaAwareDelay(300);
          ResetLeds();
          otaAwareDelay(300);
          digitalWrite(BLU, HIGH);
          digitalWrite(ROSSO, HIGH);
          otaAwareDelay(300);
          ResetLeds();
          digitalWrite(ROSSO, HIGH);
          otaAwareDelay(300);
          ResetLeds();
          digitalWrite(BLU, HIGH);
          digitalWrite(ROSSO, HIGH);
          otaAwareDelay(300);
          Serial.println("invalid reponse");
        }
        else
        {
          otaAwareDelay(500);
          if (digitalRead(INPUT_LAMPADINA)) 
          {
            otaAwareDelay(500);
            PublishOK = sendMQTT(1);
          } 
          else
          {
            otaAwareDelay(500);
            PublishOK = sendMQTT(0);
          }
          
          if (PublishOK == false) 
          {
            otaAwareDelay(300);
            ResetLeds();
            otaAwareDelay(300);
            digitalWrite(BLU, HIGH);
            digitalWrite(ROSSO, HIGH);
            otaAwareDelay(300);
            ResetLeds();
            digitalWrite(ROSSO, HIGH);
            otaAwareDelay(300);
            ResetLeds();
            digitalWrite(BLU, HIGH);
            digitalWrite(ROSSO, HIGH);
            otaAwareDelay(300);
            Serial.println("invalid reponse");
          }
        }
        ResetLeds();
      }
      else
      {
          counterVolte = 30000;
          return;
      }
    } 
    else 
    {
      Serial.println("not connected");
      counterVolte = 30000;
      return;
    }
    counterVolte = 0;
  }
  

  
}
