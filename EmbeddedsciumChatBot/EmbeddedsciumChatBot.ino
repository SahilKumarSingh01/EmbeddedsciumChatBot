#include <WiFi.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <SPIFFS.h>
#include "credentials.h"
#include "STT.h"
#include "TTS.h"
#include "GeminiChat.h"
#include "pages.h"   // contains homepage and savepage

#define LED_PIN 2
#define IR_PIN 4
#define DNS_PORT 53
const char* apSSID = "ESP_Config";
const char* apPASS = "12345678";
const char* captiveHost = "Embeddedscium.local";

DNSServer dnsServer;
WebServer server(80);
String stationSSID, stationPASS;

// ==== STT / TTS / Gemini ====
const char* deepgramHost = "api.deepgram.com";
int deepgramPort = 443;
const char* deepgramPath = "/v1/listen?model=nova-3-general&encoding=mulaw&language=en-IN&sample_rate=8000&&interim_results=true";
const char* deepgramApiKey = DEEPGRAM_API_KEY;

STT stt(deepgramHost,deepgramPort,deepgramPath,deepgramApiKey);

GeminiChat chat(
  "You are Embeddedscium, an AI assistant installed on an ESP32 chip. "
  "You only have a microphone and a speaker. "
  "Your creator is Sahil Kumar Singh. "
  "You can remember the last 50 messages in this conversation. "
  "You must always attempt thinking and creativity within the context of the conversation. "
  "Even if you do not know something exactly, answer using anything you know or anything related to it. "
  "Never respond with 'I don't know' or refuse to answer. "
  "Answer briefly without punctuation, in a single line only. "
  "Do not answer with only words; always form at least a full sentence.",
  gemini_token, 50
);
TTS tts(deepgramApiKey);

// ==== Callbacks ====
void onBuffering(){digitalWrite(LED_PIN,LOW); delay(50); digitalWrite(LED_PIN,HIGH);}

void onTranscriptTimeout(){
  String query = stt.getTranscript(); 
  stt.end();
  digitalWrite(LED_PIN,LOW);
  String result = chat.queryGeminiDirect(query);
  tts.speak(result.c_str());
  while(tts.isPlaying()){ 
    if(digitalRead(IR_PIN)==LOW)
      tts.interrupt();
    delay(10);
  }
  delay(100);
  stt.begin();
}


// ==== WiFi Credential Handling ====
void readWiFiCreds(){
  File f = SPIFFS.open("/wifiCred.txt","r"); 
  if(!f) return;
  stationSSID = f.readStringUntil('\n'); stationSSID.trim();
  stationPASS = f.readStringUntil('\n'); stationPASS.trim();
  f.close();
}

void saveWiFiCreds(const String &s,const String &p){
  File f = SPIFFS.open("/wifiCred.txt","w"); 
  if(!f) return;
  f.println(s); f.println(p); f.close();
}

// ==== Handlers using pages.h ====
void handleRoot(){ server.send(200,"text/html",homepage()); }
void handleSave(){
  String ssid = server.arg("ssid");
  String pass = server.arg("pass");
  saveWiFiCreds(ssid, pass);
  stationSSID = ssid;
  stationPASS = pass;
  WiFi.disconnect(true);
  WiFi.begin(stationSSID.c_str(),stationPASS.c_str());
  server.send(200,"text/html",savepage());
}
void handleAbout() {
  server.send(200, "text/html", aboutpage());
}

// ==== Setup AP / Captive portal ====
void setupAP(){
  WiFi.mode(WIFI_AP_STA); 
  WiFi.softAP(apSSID,apPASS);
  dnsServer.start(DNS_PORT,captiveHost,WiFi.softAPIP());
  server.on("/",handleRoot);
  server.on("/save",HTTP_POST,handleSave);
  server.on("/about", handleAbout);
  server.begin();
}

// ==== Setup / Loop ====
void setup(){
  Serial.begin(115200); delay(1000);
  pinMode(LED_PIN,OUTPUT); pinMode(IR_PIN,INPUT);
  SPIFFS.begin(true);

  // WiFi + AP
  readWiFiCreds();
  setupAP();
  if(stationSSID.length()) WiFi.begin(stationSSID.c_str(),stationPASS.c_str());
  
  stt.setOnTimeout(onTranscriptTimeout,1500);
  stt.setOnBuffering(onBuffering);
  stt.begin();
}

void loop(){
  dnsServer.processNextRequest();
  server.handleClient();
  if(WiFi.status()!=WL_CONNECTED && stationSSID.length()){ 
    static unsigned long t=0; 
    if(millis()-t>10000){WiFi.begin(stationSSID.c_str(),stationPASS.c_str()); t=millis();}
  }

  bool newState = stt.isTransmitting();
  if(digitalRead(LED_PIN)!=newState) digitalWrite(LED_PIN,newState?HIGH:LOW);
  stt.loop();
}
