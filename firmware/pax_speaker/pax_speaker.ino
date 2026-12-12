/*
  Pax Speaker — ESP32-C3 Super Mini
  ---------------------------------
  Phone mic page  →  Pax servers (mailbox)  →  this ESP32  →  pax-cloud (Pax's brain)
                  →  this ESP32 speaks the answer on GPIO 3  →  HW-104 amp  →  speaker

  First boot: the ESP32 makes a Wi-Fi network called "Pax-Setup". Join it on your phone,
  open http://192.168.4.1 and type your Wi-Fi + your Pax username and password.
  To redo setup later: hold the BOOT button while you plug it in (keep holding ~3 seconds).

  Libraries (Arduino IDE → Library Manager):  ESP8266Audio, ArduinoJson (v7)
  The SAM voice files (ESP8266SAM by Earle F. Philhower, III, GPL-3.0) are already in this folder.
  Board: "ESP32C3 Dev Module", USB CDC On Boot: Enabled
*/
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <AudioOutput.h>
#include "ESP8266SAM.h"

// ---------------- pins ----------------
#define SPEAKER_PIN 3      // PWM audio out → HW-104 input (through the little filter in the README)
#define LED_PIN     8      // Super Mini blue LED (on when LOW)
#define BOOT_PIN    9      // BOOT button (LOW when pressed)

// ---------------- Pax servers ----------------
const char* SUPABASE_URL = "https://qndffjoyewpnatlrpwub.supabase.co";
// public "anon" key: it's the same one the Pax website uses, safe to be public
const char* ANON_KEY = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJpc3MiOiJzdXBhYmFzZSIsInJlZiI6InFuZGZmam95ZXdwbmF0bHJwd3ViIiwicm9sZSI6ImFub24iLCJpYXQiOjE3OTUxMzU4NTQsImV4cCI6MjExMDcxMTg1NH0.v7NiQVmI19_gkZcdNBTOrGFjodZp_7JburxxudoLE_w";

const uint32_t POLL_MS = 1500;      // how often to check for new things you said
const uint8_t  VOLUME  = 85;        // 0–100 (turn the HW-104 knob for the rest)

// ---------------- saved settings ----------------
Preferences prefs;
String wifiSsid, wifiPass, paxUser, paxPass, token;

// conversation memory that pax-cloud hands back each time
String ctxName, ctxTopic, ctxMore = "[]";

// ======================================================================
//  Audio: SAM voice → 8-bit PWM on GPIO 3
// ======================================================================
class AudioOutputPWM : public AudioOutput {
public:
  bool begin() override {
    t0 = 0; n = 0;
    return true;
  }
  bool ConsumeSample(int16_t sample[2]) override {
    int64_t now = esp_timer_get_time();
    if (t0 == 0) t0 = now;
    // wait until it's this sample's turn (SAM makes 22050 samples a second)
    if (now < t0 + (n * 1000000LL) / hertz) return false;
    n++;
    int32_t s = ((int32_t)sample[0] * VOLUME) / 100;
    int duty = 128 + (s >> 8);
    if (duty < 0) duty = 0;
    if (duty > 255) duty = 255;
    pwmWrite(duty);
    return true;
  }
  bool stop() override { pwmWrite(128); return true; }
  static void pwmBegin() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(SPEAKER_PIN, 78125, 8);           // 78 kHz carrier: far above hearing
#else
    ledcSetup(0, 78125, 8);
    ledcAttachPin(SPEAKER_PIN, 0);
#endif
    pwmWrite(128);                                // 128 = silence (middle)
  }
  static void pwmWrite(int duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(SPEAKER_PIN, duty);
#else
    ledcWrite(0, duty);
#endif
  }
private:
  int64_t t0 = 0;
  int64_t n = 0;
};

AudioOutputPWM audioOut;
ESP8266SAM sam;

// SAM only understands plain letters, numbers and simple punctuation
String cleanForSpeech(const String& in) {
  String out;
  out.reserve(in.length());
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (isalnum((unsigned char)c) || c == ' ' || c == '.' || c == ',' || c == '?' || c == '!' || c == '\'' || c == '-') out += c;
    else if (c == '\n' || c == ':' || c == ';' || c == '/' || c == '(' || c == ')') out += ' ';
    else if (c == '&') out += " and ";
    else if (c == '%') out += " percent";
    else if (c == '+') out += " plus ";
    else if (c == '=') out += " equals ";
  }
  // squash repeated spaces
  String sq;
  bool sp = false;
  for (size_t i = 0; i < out.length(); i++) {
    if (out[i] == ' ') { if (!sp && sq.length()) sq += ' '; sp = true; }
    else { sq += out[i]; sp = false; }
  }
  sq.trim();
  return sq;
}

// speak any length of text, in small pieces SAM can handle
void speak(const String& text) {
  String t = cleanForSpeech(text);
  if (t.length() > 500) t = t.substring(0, 500);
  Serial.printf("Pax says: %s\n", t.c_str());
  digitalWrite(LED_PIN, LOW);
  const int MAXC = 80;
  int start = 0;
  while (start < (int)t.length()) {
    int end = min((int)t.length(), start + MAXC);
    if (end < (int)t.length()) {
      // break at the end of a sentence if we can, otherwise at a space
      int cut = -1;
      for (int i = end; i > start + 20; i--) { char c = t[i - 1]; if (c == '.' || c == '?' || c == '!' || c == ',') { cut = i; break; } }
      if (cut < 0) for (int i = end; i > start + 10; i--) if (t[i - 1] == ' ') { cut = i; break; }
      if (cut > 0) end = cut;
    }
    String piece = t.substring(start, end);
    piece.trim();
    if (piece.length()) {
      if (!sam.Say(&audioOut, piece.c_str())) Serial.printf("(couldn't say: %s)\n", piece.c_str());
      audioOut.stop();
    }
    start = end;
  }
  audioOut.stop();
  digitalWrite(LED_PIN, HIGH);
}

// ======================================================================
//  Setup page ("Pax-Setup" Wi-Fi)
// ======================================================================
String htmlEscape(const String& s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '"') o += "&quot;"; else if (c == '&') o += "&amp;"; else o += c;
  }
  return o;
}

void runSetupPortal() {
  Serial.println("Starting setup Wi-Fi: Pax-Setup  →  http://192.168.4.1");
  WiFi.mode(WIFI_AP);
  WiFi.softAP("Pax-Setup");
  WebServer server(80);
  bool saved = false;

  server.on("/", HTTP_GET, [&]() {
    String page =
      "<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'>"
      "<title>Pax Speaker setup</title><style>body{font-family:sans-serif;background:#0b0f19;color:#e8ecf5;max-width:420px;margin:30px auto;padding:0 16px}"
      "input{width:100%;padding:12px;margin:6px 0 14px;border-radius:10px;border:1px solid #334;background:#141a2b;color:#fff;box-sizing:border-box;font-size:16px}"
      "button{width:100%;padding:14px;border:0;border-radius:12px;background:#3b82f6;color:#fff;font-size:17px}</style>"
      "<h2>Pax Speaker setup</h2><form method=post action=/save>"
      "<b>Your Wi-Fi</b><input name=ssid placeholder='Wi-Fi name' value=\"" + htmlEscape(wifiSsid) + "\">"
      "<input name=wpass type=password placeholder='Wi-Fi password'>"
      "<b>Your Pax account</b><input name=user placeholder='Pax username' value=\"" + htmlEscape(paxUser) + "\">"
      "<input name=ppass type=password placeholder='Pax password'>"
      "<button>Save</button></form><p style='opacity:.6'>Use the same Pax account you sign in with on the phone page.</p>";
    server.send(200, "text/html", page);
  });
  server.on("/save", HTTP_POST, [&]() {
    prefs.putString("ssid", server.arg("ssid"));
    if (server.arg("wpass").length()) prefs.putString("wpass", server.arg("wpass"));
    prefs.putString("user", server.arg("user"));
    if (server.arg("ppass").length()) prefs.putString("ppass", server.arg("ppass"));
    prefs.remove("token");
    server.send(200, "text/html", "<meta name=viewport content='width=device-width'><body style='font-family:sans-serif'><h2>Saved!</h2>The Pax speaker is restarting. Join your normal Wi-Fi again.");
    saved = true;
  });

  uint32_t blink = 0;
  while (!saved) {
    server.handleClient();
    if (millis() - blink > 300) { blink = millis(); digitalWrite(LED_PIN, !digitalRead(LED_PIN)); }
    delay(2);
  }
  delay(1500);
  ESP.restart();
}

// ======================================================================
//  Talking to the Pax servers
// ======================================================================
WiFiClientSecure tls;

// POST some JSON; returns the HTTP code and fills `out`
int postJson(const String& path, const String& body, String& out, uint32_t timeoutMs = 15000) {
  HTTPClient http;
  http.setReuse(true);
  http.setTimeout(timeoutMs);
  http.setConnectTimeout(10000);
  if (!http.begin(tls, String(SUPABASE_URL) + path)) { out = ""; return -1; }
  http.addHeader("Content-Type", "application/json");
  http.addHeader("apikey", ANON_KEY);
  http.addHeader("Authorization", String("Bearer ") + ANON_KEY);
  int code = http.POST(body);
  out = code > 0 ? http.getString() : "";
  http.end();
  return code;
}

bool login() {
  JsonDocument req;
  req["p_username"] = paxUser;
  req["p_password"] = paxPass;
  String body, resp;
  serializeJson(req, body);
  int code = postJson("/rest/v1/rpc/pax_login", body, resp);
  JsonDocument doc;
  if (code == 200 && !deserializeJson(doc, resp) && doc["token"].is<const char*>()) {
    token = doc["token"].as<String>();
    prefs.putString("token", token);
    Serial.println("Signed in to Pax.");
    return true;
  }
  Serial.printf("Pax sign-in failed (%d): %s\n", code, resp.c_str());
  return false;
}

bool signedOut(int code, const String& resp) {
  return (code == 401 || code == 403 || code == 400) && resp.indexOf("Not signed in") >= 0;
}

// ask the mailbox if the phone heard anything. returns true and fills id/text if so
bool nextMessage(long& id, String& text) {
  JsonDocument req;
  req["p_token"] = token;
  String body, resp;
  serializeJson(req, body);
  int code = postJson("/rest/v1/rpc/pax_speaker_next", body, resp);
  if (signedOut(code, resp)) { login(); return false; }
  if (code != 200) { if (code != -1) Serial.printf("mailbox %d: %s\n", code, resp.c_str()); return false; }
  JsonDocument doc;
  if (deserializeJson(doc, resp) || doc.isNull() || !doc["id"].is<long>()) return false;
  id = doc["id"].as<long>();
  text = doc["text"].as<String>();
  return text.length() > 0;
}

// send what you said to Pax's brain in the cloud and get its answer
String askPax(const String& text) {
  JsonDocument req;
  req["token"] = token;
  req["username"] = paxUser;
  req["text"] = text;
  req["teach"] = true;                     // like the website: what you say teaches Pax
  JsonObject ctx = req["ctx"].to<JsonObject>();
  if (ctxName.length()) ctx["name"] = ctxName; else ctx["name"] = nullptr;
  ctx["lastTopic"] = ctxTopic;
  JsonDocument more;
  if (!deserializeJson(more, ctxMore) && more.is<JsonArray>()) ctx["more"] = more.as<JsonArray>();
  else ctx["more"].to<JsonArray>();
  String body, resp;
  serializeJson(req, body);

  for (int attempt = 0; attempt < 2; attempt++) {
    int code = postJson("/functions/v1/pax-cloud", body, resp, 50000);   // first answer can be slow (cold start)
    JsonDocument doc;
    if (code > 0 && !deserializeJson(doc, resp)) {
      if (doc["error"].is<const char*>()) {
        String err = doc["error"].as<String>();
        Serial.printf("pax-cloud error: %s\n", err.c_str());
        if (err.indexOf("sign in") >= 0 && attempt == 0 && login()) {
          req["token"] = token; body = ""; serializeJson(req, body);
          continue;
        }
        return "Sorry, my brain had a hiccup.";
      }
      if (!doc["ctx"].isNull()) {
        ctxName = doc["ctx"]["name"].is<const char*>() ? doc["ctx"]["name"].as<String>() : String("");
        ctxTopic = doc["ctx"]["lastTopic"] | "";
        ctxMore = ""; serializeJson(doc["ctx"]["more"], ctxMore);
        if (ctxMore == "null" || ctxMore.isEmpty()) ctxMore = "[]";
      }
      String answer = doc["text"] | "";
      return answer.length() ? answer : String("Tell me more!");
    }
    Serial.printf("pax-cloud %d: %s\n", code, resp.substring(0, 200).c_str());
  }
  return "Sorry, I couldn't reach my brain.";
}

void sendReply(long id, const String& reply) {
  JsonDocument req;
  req["p_token"] = token;
  req["p_id"] = id;
  req["p_reply"] = reply;
  String body, resp;
  serializeJson(req, body);
  postJson("/rest/v1/rpc/pax_speaker_done", body, resp);
}

// ======================================================================
void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);
  pinMode(BOOT_PIN, INPUT_PULLUP);
  delay(300);

  AudioOutputPWM::pwmBegin();
  disableCore0WDT();       // speaking keeps the CPU busy; don't let the watchdog reset it mid-sentence
  sam.SetVoice(ESP8266SAM::VOICE_SAM);

  prefs.begin("paxspk", false);
  // hold BOOT at power-up for ~3 s → forget settings
  if (digitalRead(BOOT_PIN) == LOW) {
    uint32_t t = millis();
    while (digitalRead(BOOT_PIN) == LOW && millis() - t < 3000) delay(10);
    if (millis() - t >= 3000) { prefs.clear(); Serial.println("Settings cleared."); }
  }
  wifiSsid = prefs.getString("ssid", "");
  wifiPass = prefs.getString("wpass", "");
  paxUser  = prefs.getString("user", "");
  paxPass  = prefs.getString("ppass", "");
  token    = prefs.getString("token", "");

  if (wifiSsid.isEmpty() || paxUser.isEmpty() || paxPass.isEmpty()) runSetupPortal();

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
  Serial.printf("Connecting to %s", wifiSsid.c_str());
  uint32_t t = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t < 20000) { delay(300); Serial.print('.'); digitalWrite(LED_PIN, !digitalRead(LED_PIN)); }
  Serial.println();
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Couldn't join Wi-Fi.");
    speak("I can't find your wifi. Join Pax setup on your phone.");
    runSetupPortal();
  }
  digitalWrite(LED_PIN, HIGH);
  Serial.printf("Wi-Fi OK: %s\n", WiFi.localIP().toString().c_str());

  tls.setInsecure();   // see README: skips checking the server's certificate
  if (token.isEmpty() && !login()) {
    speak("I couldn't sign in to Pax. Check your username and password.");
    runSetupPortal();
  }
  speak("Hi, I'm Pax. Talk to me from your phone.");
}

void loop() {
  static uint32_t lastPoll = 0;
  if (WiFi.status() != WL_CONNECTED) { WiFi.reconnect(); delay(2000); return; }
  if (millis() - lastPoll < POLL_MS) { delay(20); return; }
  lastPoll = millis();

  long id;
  String heard;
  if (!nextMessage(id, heard)) return;
  Serial.printf("You said: %s\n", heard.c_str());
  digitalWrite(LED_PIN, LOW);
  String reply = askPax(heard);
  sendReply(id, reply);        // so the phone can show it too
  speak(reply);
  lastPoll = millis();
}
