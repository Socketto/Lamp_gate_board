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
#include <EEPROM.h>
#include <stddef.h>

boolean PublishOK = false;

#define FIRMWARE_BUILD_DATE __DATE__
#define FIRMWARE_BUILD_TIME __TIME__

struct Configuration {
  uint32_t magic;
  uint32_t version;
  char ssid[33];
  char wifiPassword[65];
  char mqttServer[128];
  char mqttUsername[128];
  char mqttPassword[128];
  char otaUsername[65];
  char otaPassword[65];
  char ip[16];
  char gateway[16];
  char subnet[16];
  uint32_t checksum;
};

const uint32_t CONFIG_MAGIC = 0x47415445;
const uint32_t CONFIG_VERSION = 1;
const unsigned long WIFI_CONNECT_TIMEOUT = 10UL * 60UL * 1000UL;
const unsigned long CONFIG_AP_TIMEOUT = 10UL * 60UL * 1000UL;
Configuration config = {};
bool configurationMode = false;
bool initialWifiConnection = true;
unsigned long wifiStartedAt = 0;
unsigned long configApStartedAt = 0;
bool configApTimeoutElapsed = false;

#define ROSSO 14
#define VERDE 4
#define BLU   12

#define INPUT_LAMPADINA 5

//circa mezzora
#define SendLoop 9000

int ValuePrec;

WiFiClient espClient;
PubSubClient client(espClient);



/*OTA*/
ESP8266WebServer oserver(80);
ESP8266WebServer configServer(80);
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
"<p style='text-align:center'>Firmware compilato il " FIRMWARE_BUILD_DATE " alle " FIRMWARE_BUILD_TIME "</p>"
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

uint32_t configurationChecksum(const Configuration& value)
{
  const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&value);
  uint32_t hash = 2166136261UL;
  for (size_t i = 0; i < offsetof(Configuration, checksum); ++i) {
    hash = (hash ^ bytes[i]) * 16777619UL;
  }
  return hash;
}

bool validAddress(const char* address)
{
  IPAddress parsed;
  return parsed.fromString(address) && parsed != IPAddress(0, 0, 0, 0);
}

bool validConfiguration(const Configuration& value)
{
  if (value.magic != CONFIG_MAGIC || value.version != CONFIG_VERSION ||
      value.checksum != configurationChecksum(value)) return false;
  if (!memchr(value.ssid, 0, sizeof(value.ssid)) ||
      !memchr(value.wifiPassword, 0, sizeof(value.wifiPassword)) ||
      !memchr(value.mqttServer, 0, sizeof(value.mqttServer)) ||
      !memchr(value.mqttUsername, 0, sizeof(value.mqttUsername)) ||
      !memchr(value.mqttPassword, 0, sizeof(value.mqttPassword)) ||
      !memchr(value.otaUsername, 0, sizeof(value.otaUsername)) ||
      !memchr(value.otaPassword, 0, sizeof(value.otaPassword)) ||
      !memchr(value.ip, 0, sizeof(value.ip)) ||
      !memchr(value.gateway, 0, sizeof(value.gateway)) ||
      !memchr(value.subnet, 0, sizeof(value.subnet))) return false;
  if (!value.ssid[0] || !value.mqttServer[0] ||
      !value.otaUsername[0] || !value.otaPassword[0]) return false;
  const size_t wifiPasswordLength = strlen(value.wifiPassword);
  if ((wifiPasswordLength > 0 && wifiPasswordLength < 8) ||
      (value.mqttPassword[0] && !value.mqttUsername[0]) ||
      strchr(value.otaUsername, ':')) return false;
  if (wifiPasswordLength == 64) {
    for (size_t i = 0; i < wifiPasswordLength; ++i) {
      char c = value.wifiPassword[i];
      if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
            (c >= 'A' && c <= 'F'))) return false;
    }
  }
  if (value.ip[0] || value.gateway[0] || value.subnet[0]) {
    return validAddress(value.ip) && validAddress(value.gateway) &&
           validAddress(value.subnet);
  }
  return true;
}

bool readFormField(const char* name, char* destination, size_t capacity, bool required)
{
  if (!configServer.hasArg(name)) return false;
  const String value = configServer.arg(name);
  if ((required && value.length() == 0) || value.length() >= capacity ||
      strlen(value.c_str()) != value.length()) return false;
  value.toCharArray(destination, capacity);
  return true;
}

void startConfigurationMode()
{
  configurationMode = true;
  digitalWrite(ROSSO, LOW);
  digitalWrite(VERDE, HIGH);
  digitalWrite(BLU, HIGH);
  WiFi.disconnect();
  WiFi.mode(WIFI_AP);
  String apName = "Gate-Setup-" + String(ESP.getChipId(), HEX);
  if (!WiFi.softAP(apName.c_str())) {
    Serial.println("Errore avvio access point; riavvio.");
    delay(1000);
    ESP.restart();
    return;
  }
  configApStartedAt = millis();
  configApTimeoutElapsed = false;
  Serial.printf("Configurazione: rete aperta %s, http://%s/\n",
                apName.c_str(), WiFi.softAPIP().toString().c_str());

  configServer.on("/", HTTP_GET, []() {
    configServer.sendHeader("Cache-Control", "no-store");
    String apPage = R"HTML(
<!doctype html><html lang="it"><head><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Configurazione Gate</title><style>
body{font-family:sans-serif;max-width:32em;margin:2em auto;padding:0 1em}
label{display:block;margin-top:1em}input{box-sizing:border-box;width:100%;padding:.6em}
button{margin:1.5em 0;padding:.8em}small{display:block}
</style></head><body><h1>Configurazione Gate</h1>
<p>Firmware compilato il %FIRMWARE_BUILD_DATE% alle %FIRMWARE_BUILD_TIME%</p>
<p>La rete di configurazione e aperta: inserire i dati solo in un luogo sicuro.</p>
<form method="post" action="/save" autocomplete="off">
<h2>Wi-Fi</h2>
<label>Nome rete (SSID)<input name="ssid" maxlength="32" required></label>
<label>Password Wi-Fi<input name="wifiPassword" type="password" maxlength="64"></label>
<h3>IP statico (opzionale)</h3><small>Lasciare tutti i campi vuoti per usare DHCP.</small>
<label>Indirizzo IP<input name="ip" maxlength="15"></label>
<label>Gateway<input name="gateway" maxlength="15"></label>
<label>Subnet mask<input name="subnet" maxlength="15"></label>
<h2>MQTT</h2>
<label>Server MQTT (IP o nome)<input name="mqttServer" maxlength="127" required></label>
<label>Username MQTT<input name="mqttUsername" maxlength="127"></label>
<label>Password MQTT<input name="mqttPassword" type="password" maxlength="127"></label>
<h2>OTA</h2>
<label>Username OTA web<input name="otaUsername" maxlength="64" required></label>
<label>Password OTA<input name="otaPassword" type="password" maxlength="64" required></label>
<button type="submit">Salva e riavvia</button></form></body></html>
)HTML";
    apPage.replace("%FIRMWARE_BUILD_DATE%", FIRMWARE_BUILD_DATE);
    apPage.replace("%FIRMWARE_BUILD_TIME%", FIRMWARE_BUILD_TIME);
    configServer.send(200, "text/html; charset=utf-8", apPage);
  });
  configServer.on("/save", HTTP_POST, []() {
    Configuration next = {};
    next.magic = CONFIG_MAGIC;
    next.version = CONFIG_VERSION;
    bool fieldsValid =
      readFormField("ssid", next.ssid, sizeof(next.ssid), true) &&
      readFormField("wifiPassword", next.wifiPassword, sizeof(next.wifiPassword), false) &&
      readFormField("mqttServer", next.mqttServer, sizeof(next.mqttServer), true) &&
      readFormField("mqttUsername", next.mqttUsername, sizeof(next.mqttUsername), false) &&
      readFormField("mqttPassword", next.mqttPassword, sizeof(next.mqttPassword), false) &&
      readFormField("otaUsername", next.otaUsername, sizeof(next.otaUsername), true) &&
      readFormField("otaPassword", next.otaPassword, sizeof(next.otaPassword), true) &&
      readFormField("ip", next.ip, sizeof(next.ip), false) &&
      readFormField("gateway", next.gateway, sizeof(next.gateway), false) &&
      readFormField("subnet", next.subnet, sizeof(next.subnet), false);
    next.checksum = configurationChecksum(next);
    if (!fieldsValid || !validConfiguration(next)) {
      configServer.send(400, "text/plain; charset=utf-8",
                   "Dati non validi. Verificare campi obbligatori, password e indirizzi IP.");
      return;
    }
    EEPROM.put(0, next);
    if (!EEPROM.commit()) {
      Serial.println("Errore salvataggio EEPROM.");
      configServer.send(500, "text/plain; charset=utf-8", "Errore salvataggio EEPROM. Riprovare.");
      return;
    }
    configServer.sendHeader("Connection", "close");
    configServer.send(200, "text/plain; charset=utf-8", "Configurazione salvata. Riavvio in corso.");
    delay(500);
    ESP.restart();
  });
  configServer.begin();
}

bool requireOtaAuthentication()
{
  if (oserver.authenticate(config.otaUsername, config.otaPassword))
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
  ResetLeds();
  WiFi.persistent(false);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  EEPROM.begin(sizeof(Configuration));
  EEPROM.get(0, config);
  if (!validConfiguration(config)) {
    Serial.println("Configurazione assente o non valida.");
    startConfigurationMode();
    return;
  }

  WiFi.mode(WIFI_STA);
  if (config.ip[0]) {
    IPAddress ip, gateway, subnet;
    ip.fromString(config.ip);
    gateway.fromString(config.gateway);
    subnet.fromString(config.subnet);
    if (!WiFi.config(ip, gateway, subnet, gateway)) {
      Serial.println("Configurazione IP non valida.");
      startConfigurationMode();
      return;
    }
  } else if (!WiFi.config(IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0),
                          IPAddress(0, 0, 0, 0))) {
    Serial.println("Impossibile abilitare DHCP.");
    startConfigurationMode();
    return;
  }
  WiFi.setAutoReconnect(true);
  WiFi.begin(config.ssid, config.wifiPassword);
  wifiStartedAt = millis();

  client.setServer(config.mqttServer, 1883);
  if (!client.setBufferSize(512)) {
    Serial.println("Errore allocazione buffer MQTT; riavvio.");
    delay(1000);
    ESP.restart();
    return;
  }
  espClient.setNoDelay(true);
  espClient.setTimeout(1000);
  client.setSocketTimeout(1);
  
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
    if (!oserver.authenticate(config.otaUsername, config.otaPassword)) return;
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
  if (mqttAttempted && now - lastMqttAttempt < 30000) return;

  mqttAttempted = true;
  lastMqttAttempt = now;
  espClient.setTimeout(500);
  client.setSocketTimeout(1);
  ESP.wdtFeed();
  const char* username = config.mqttUsername[0] ? config.mqttUsername : nullptr;
  const char* password = config.mqttPassword[0] ? config.mqttPassword : nullptr;
  if (client.connect("GateClient", username, password)) {
    Serial.println("connected");
  } else {
    Serial.print("failed, rc=");
    Serial.print(client.state());
    Serial.println(" try again in 5 seconds");
    espClient.stop();
  }
  ESP.wdtFeed();
}

void handleOtaServices()
{
  oserver.handleClient();
  if (WiFi.status() != WL_CONNECTED) return;

  if (!otaStarted) {
    ArduinoOTA.setHostname("Gate");
    ArduinoOTA.setPassword(config.otaPassword);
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
    ESP.wdtFeed();
    yield();
    delay(1);
  }
}

boolean sendMQTT(unsigned char value)
{
  if (WiFi.status() != WL_CONNECTED || !client.connected()) {
    return false;
  }

  ESP.wdtFeed();
  boolean pub;
  String tempString;
  char buffertempString[100];
  tempString = "{\"Status\" : \"" + String(value)+"\", ";
  tempString += "\"Signal\" : \"" + String(WiFi.RSSI())+"\"";
  tempString += "}";
  tempString.toCharArray(buffertempString,100);
  Serial.println("Invio pacchetto MQTT.");
  pub = client.publish("Cancello", buffertempString);
  if (!pub) {
    Serial.println("Errore invio pacchetto MQTT.");
    espClient.stop();
  }
  yield();
  ESP.wdtFeed();
  return pub;  
}

void loop() 
{
  if (configurationMode) {
    configServer.handleClient();
    if (!configApTimeoutElapsed && millis() - configApStartedAt >= CONFIG_AP_TIMEOUT) {
      configApTimeoutElapsed = true;
    }
    if (configApTimeoutElapsed && WiFi.softAPgetStationNum() == 0) {
      Serial.println("Nessun dispositivo connesso all'access point; riavvio.");
      ESP.restart();
      return;
    }
    delay(1);
    return;
  }
  if (initialWifiConnection) {
    if (WiFi.status() == WL_CONNECTED) {
      initialWifiConnection = false;
    } else if (millis() - wifiStartedAt >= WIFI_CONNECT_TIMEOUT) {
      Serial.println("Connessione Wi-Fi fallita; avvio configurazione.");
      oserver.stop();
      startConfigurationMode();
      return;
    }
  }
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
