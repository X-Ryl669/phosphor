#ifdef BOARD_TOUCH349

#include "Assistant.h"
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <WebSocketsClient.h>
#include <WiFi.h>
#include <cJSON.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <freertos/semphr.h>
#include <math.h>
#include <opus.h>
#include "Mic.h"
#include "Radio.h"
#include "Settings.h"

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

// The Mozilla roots the core already carries (the radio verifies its HTTPS streams with the same bundle).
extern const uint8_t crt_bundle_start[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t crt_bundle_end[] asm("_binary_x509_crt_bundle_end");

static constexpr int FRAME_MS = 60;
static constexpr int FRAME = MIC_RATE * FRAME_MS / 1000;  // 960 samples up
static constexpr int OUT_MAX = 48000 * 120 / 1000;       // a 120 ms frame down, decoded at 48 kHz
static constexpr int MIC_GAIN_DB = 36, SOFT_GAIN = 2;
static constexpr uint32_t CONNECT_MS = 10000, ANSWER_MS = 30000, LISTEN_MAX_MS = 30000;
static constexpr uint32_t AWAY_CLOSE_MS = 30000, ACTIVATE_POLL_MS = 5000;

// ---------------------------------------------------------------------------------------------------------------
// Shared state (UI thread <-> assistant task)

static SemaphoreHandle_t mx = nullptr;
static volatile AssistState st = AssistState::Off;
static volatile uint32_t st_ms = 0;
static volatile float level_v = 0;
static volatile bool active = false, want_press = false, want_release = false, want_tap = false, want_leave = false;
static volatile bool connecting = false;
static String heard, said, act_code, err_text;
static String client_id, device_id;
static char ota_url[208] = "";
static char lang_tag[8] = "en-US";
static TaskHandle_t task = nullptr;

static void lock() { xSemaphoreTake(mx, portMAX_DELAY); }
static void unlock() { xSemaphoreGive(mx); }
static void put(String &dst, const String &v)
{
  lock();
  dst = v;
  unlock();
}
static String get(const String &src)
{
  lock();
  String s = src;
  unlock();
  return s;
}
static void setState(AssistState s)
{
  st = s;
  st_ms = millis();
}
static void fail(const String &why)
{
  Serial.printf("assistant: %s\n", why.c_str());
  put(err_text, why);
  setState(AssistState::Error);
}

// ---------------------------------------------------------------------------------------------------------------
// Task-only state

static String ws_url, ws_token, session_id;
static bool have_conn = false;
static WebSocketsClient *ws = nullptr;
static bool ws_wanted = false, ws_open = false, session = false, listen_sent = false, stop_pending = false, drop_audio = false;
static uint32_t ws_start_ms = 0, last_use_ms = 0, left_ms = 0, act_poll_ms = 0, retry_ms = 0;
static int ws_fails = 0;
static OpusEncoder *enc = nullptr;
static OpusDecoder *dec = nullptr;
static int16_t *pcm_in = nullptr, *pcm_out = nullptr;

// encoded frames waiting for the session (recording starts before the connection is up)
struct Pkt {
  uint16_t n;
  uint8_t d[318];
};
static constexpr int QN = 512;  // 30 s
static Pkt *q = nullptr;
static int q_head = 0, q_tail = 0;
static bool q_any = false;

static float rmsLevel(const int16_t *s, int n)
{
  if (n <= 0) return 0;
  double sq = 0;
  for (int i = 0; i < n; i++) sq += (double)s[i] * s[i];
  float db = 10 * log10f((float)(sq / n) / (32768.0f * 32768.0f) + 1e-10f);
  return constrain((db + 55) / 40, 0.0f, 1.0f);  // -55 dBFS = 0, -15 dBFS = 1
}

// ---------------------------------------------------------------------------------------------------------------
// HTTP: OTA address and activation

static void addHeaders(HTTPClient &http)
{
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Device-Id", device_id);
  http.addHeader("Client-Id", client_id);
  http.addHeader("User-Agent", "phosphor/" FW_VERSION);
  http.addHeader("Accept-Language", lang_tag);
  http.addHeader("Activation-Version", "1");
}

static int post(const String &url, const String &body, String &resp)
{
  NetworkClientSecure tls;
  NetworkClient plain;
  HTTPClient http;
  http.setTimeout(8000);
  http.setConnectTimeout(6000);
  bool ok;
  if (url.startsWith("https://")) {
    tls.useBuiltinCACertBundle();
    ok = http.begin(tls, url);
  } else {
    ok = http.begin(plain, url);
  }
  if (!ok) return -1;
  addHeaders(http);
  int code = http.POST(body);
  resp = code > 0 ? http.getString() : HTTPClient::errorToString(code);
  http.end();
  return code;
}

// Asks the OTA address: the WebSocket and its token, or an activation code. True when it answered.
static bool otaCheck()
{
  char body[640];
  String mac = device_id;
  snprintf(body, sizeof(body),
           "{\"version\":2,\"language\":\"%s\",\"flash_size\":16777216,\"minimum_free_heap_size\":%u,\"mac_address\":\"%s\","
           "\"uuid\":\"%s\",\"chip_model_name\":\"esp32s3\",\"application\":{\"name\":\"phosphor\",\"version\":\"%s\"},"
           "\"board\":{\"type\":\"waveshare-s3-touch-lcd-3.49\",\"name\":\"phosphor\",\"ssid\":\"%s\",\"rssi\":%d,"
           "\"ip\":\"%s\",\"mac\":\"%s\"}}",
           lang_tag, (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), mac.c_str(), client_id.c_str(),
           FW_VERSION, WiFi.SSID().c_str(), (int)WiFi.RSSI(), WiFi.localIP().toString().c_str(), mac.c_str());
  String resp;
  int code = post(ota_url, body, resp);
  if (code != 200) {
    fail(code < 0 ? "server: " + resp : "server: HTTP " + String(code));
    return false;
  }
  cJSON *root = cJSON_Parse(resp.c_str());
  if (!root) {
    fail("server: bad answer");
    return false;
  }
  have_conn = false;
  cJSON *w = cJSON_GetObjectItem(root, "websocket");
  if (cJSON_IsObject(w)) {
    cJSON *u = cJSON_GetObjectItem(w, "url"), *t = cJSON_GetObjectItem(w, "token");
    if (cJSON_IsString(u)) {
      ws_url = u->valuestring;
      ws_token = cJSON_IsString(t) ? t->valuestring : "";
      have_conn = true;
    }
  }
  cJSON *a = cJSON_GetObjectItem(root, "activation");
  String c;
  if (cJSON_IsObject(a)) {
    cJSON *cd = cJSON_GetObjectItem(a, "code");
    if (cJSON_IsString(cd)) c = cd->valuestring;
  }
  cJSON_Delete(root);
  put(act_code, c);
  if (c.length()) {
    Serial.printf("assistant: activation code %s\n", c.c_str());
    setState(AssistState::Activate);
    act_poll_ms = millis();
    return true;
  }
  if (!have_conn) {
    fail("server: no WebSocket");
    return false;
  }
  Serial.printf("assistant: server %s\n", ws_url.c_str());
  setState(AssistState::Ready);
  return true;
}

// 200 = linked, 202 = not yet.
static void activatePoll()
{
  String resp;
  int code = post(String(ota_url) + "activate", "{}", resp);
  if (code == 200) {
    Serial.println("assistant: activated");
    put(act_code, "");
    otaCheck();
  } else if (code != 202) {
    Serial.printf("assistant: activate HTTP %d\n", code);
  }
}

// ---------------------------------------------------------------------------------------------------------------
// WebSocket

static void sendJson(cJSON *o)
{
  char *s = cJSON_PrintUnformatted(o);
  if (s) {
    if (ws) ws->sendTXT(s);
    cJSON_free(s);
  }
  cJSON_Delete(o);
}

static void sendSimple(const char *type, const char *state = nullptr)
{
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "session_id", session_id.c_str());
  cJSON_AddStringToObject(o, "type", type);
  if (state) cJSON_AddStringToObject(o, "state", state);
  if (!strcmp(type, "listen")) cJSON_AddStringToObject(o, "mode", "manual");
  sendJson(o);
}

static void sendHello()
{
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "type", "hello");
  cJSON_AddNumberToObject(o, "version", 1);
  cJSON_AddStringToObject(o, "transport", "websocket");
  cJSON *ap = cJSON_AddObjectToObject(o, "audio_params");
  cJSON_AddStringToObject(ap, "format", "opus");
  cJSON_AddNumberToObject(ap, "sample_rate", MIC_RATE);
  cJSON_AddNumberToObject(ap, "channels", 1);
  cJSON_AddNumberToObject(ap, "frame_duration", FRAME_MS);
  sendJson(o);
}

static void speakEnd()
{
  if (Radio_PcmActive()) Radio_PcmEnd();
  level_v = 0;
}

static void onText(const char *txt)
{
  cJSON *o = cJSON_Parse(txt);
  if (!o) return;
  const cJSON *t = cJSON_GetObjectItem(o, "type");
  const char *type = cJSON_IsString(t) ? t->valuestring : "";
  if (!strcmp(type, "hello")) {
    const cJSON *sid = cJSON_GetObjectItem(o, "session_id");
    session_id = cJSON_IsString(sid) ? sid->valuestring : "";
    session = true;
    connecting = false;
    ws_fails = 0;
  } else if (!strcmp(type, "stt")) {
    const cJSON *x = cJSON_GetObjectItem(o, "text");
    if (cJSON_IsString(x)) put(heard, x->valuestring);
  } else if (!strcmp(type, "tts")) {
    const cJSON *s = cJSON_GetObjectItem(o, "state");
    const char *state = cJSON_IsString(s) ? s->valuestring : "";
    if (!strcmp(state, "start")) {
      drop_audio = st == AssistState::Listening;  // a new question is being asked: drop the old answer
      if (!drop_audio) {
        put(said, "");
        Radio_PcmBegin();
        setState(AssistState::Speaking);
      }
    } else if (!strcmp(state, "sentence_start")) {
      const cJSON *x = cJSON_GetObjectItem(o, "text");
      if (cJSON_IsString(x) && !drop_audio) put(said, x->valuestring);
    } else if (!strcmp(state, "stop")) {
      if (st == AssistState::Speaking) {
        speakEnd();
        setState(AssistState::Ready);
      }
      drop_audio = false;
    }
    last_use_ms = millis();
  }
  cJSON_Delete(o);
}

static void onAudio(const uint8_t *data, size_t len)
{
  if (drop_audio || !dec) return;
  if (st == AssistState::Thinking) {  // audio before "tts start"
    Radio_PcmBegin();
    setState(AssistState::Speaking);
  }
  if (st != AssistState::Speaking) return;
  int n = opus_decode(dec, data, (opus_int32)len, pcm_out, OUT_MAX, 0);
  if (n <= 0) return;
  level_v = rmsLevel(pcm_out, n);
  Radio_PcmWrite(pcm_out, n);
  last_use_ms = millis();
}

static void wsEvent(WStype_t type, uint8_t *payload, size_t length)
{
  switch (type) {
    case WStype_CONNECTED:
      ws_open = true;
      sendHello();
      break;
    case WStype_DISCONNECTED:
      if (ws_open) Serial.println("assistant: disconnected");
      ws_open = session = false;
      break;
    case WStype_TEXT: onText((const char *)payload); break;
    case WStype_BIN: onAudio(payload, length); break;
    default: break;
  }
}

static void wsClose()
{
  ws_wanted = false;
  if (ws) ws->disconnect();
  ws_open = session = false;
  connecting = false;
}

static bool wsOpen()
{
  if (ws_open || connecting) return true;
  String u = ws_url;
  bool tls = u.startsWith("wss://");
  if (!tls && !u.startsWith("ws://")) return false;
  u = u.substring(tls ? 6 : 5);
  int slash = u.indexOf('/');
  String hostport = slash < 0 ? u : u.substring(0, slash), path = slash < 0 ? "/" : u.substring(slash);
  int colon = hostport.indexOf(':');
  String host = colon < 0 ? hostport : hostport.substring(0, colon);
  uint16_t port = colon < 0 ? (tls ? 443 : 80) : hostport.substring(colon + 1).toInt();
  if (!ws) {
    ws = new WebSocketsClient();
    ws->onEvent(wsEvent);
  }
  String hdr = "Authorization: Bearer " + ws_token + "\r\nProtocol-Version: 1\r\nDevice-Id: " + device_id + "\r\nClient-Id: " + client_id;
  ws->setExtraHeaders(hdr.c_str());
  ws->setReconnectInterval(5000);
  if (tls) ws->beginSslWithBundle(host.c_str(), port, path.c_str(), crt_bundle_start, crt_bundle_end - crt_bundle_start, "");
  else ws->begin(host.c_str(), port, path.c_str(), "");
  connecting = true;
  ws_wanted = true;
  ws_start_ms = millis();
  return true;
}

// ---------------------------------------------------------------------------------------------------------------
// The talk

static void flushQueue()
{
  if (!session) return;
  if (!listen_sent) {
    sendSimple("listen", "start");
    listen_sent = true;
  }
  while (q_tail != q_head) {
    ws->sendBIN(q[q_tail].d, q[q_tail].n);
    q_tail = (q_tail + 1) % QN;
  }
  if (stop_pending) {
    sendSimple("listen", "stop");
    stop_pending = false;
  }
}

static void startListening()
{
  if (st == AssistState::Speaking) {
    if (session) sendSimple("abort");
    speakEnd();
    drop_audio = true;
  }
  if (Radio_On() || Radio_State() != RadioState::Off) {
    Radio_Stop();
    for (int i = 0; i < 100 && Radio_State() != RadioState::Off; i++) delay(10);
  }
  String note;
  if (!Mic_Start(MIC_GAIN_DB, &note)) {
    fail("mic: " + note);
    return;
  }
  opus_encoder_ctl(enc, OPUS_RESET_STATE);
  q_head = q_tail = 0;
  q_any = false;
  listen_sent = stop_pending = false;
  put(heard, "");
  put(said, "");
  setState(AssistState::Listening);
  wsOpen();
  last_use_ms = millis();
}

static void stopListening(bool send)
{
  Mic_Stop();
  level_v = 0;
  if (!send || !q_any) {
    if (listen_sent && session) sendSimple("listen", "stop");
    setState(AssistState::Ready);
    return;
  }
  stop_pending = true;
  setState(AssistState::Thinking);
  flushQueue();
}

static void recordFrame()
{
  if (!Mic_ReadMono(pcm_in, FRAME, SOFT_GAIN, 200)) return;
  level_v = rmsLevel(pcm_in, FRAME);
  int nh = (q_head + 1) % QN;
  if (nh == q_tail) return;  // full: 30 s of speech without a server
  int n = opus_encode(enc, pcm_in, FRAME, q[q_head].d, sizeof(q[0].d));
  if (n <= 0) return;
  q[q_head].n = n;
  q_head = nh;
  q_any = true;
}

static void assistTask(void *)
{
  enc = (OpusEncoder *)heap_caps_malloc(opus_encoder_get_size(1), MALLOC_CAP_SPIRAM);
  dec = (OpusDecoder *)heap_caps_malloc(opus_decoder_get_size(1), MALLOC_CAP_SPIRAM);
  pcm_in = (int16_t *)heap_caps_malloc(FRAME * 2, MALLOC_CAP_SPIRAM);
  pcm_out = (int16_t *)heap_caps_malloc(OUT_MAX * 2, MALLOC_CAP_SPIRAM);
  q = (Pkt *)heap_caps_malloc(sizeof(Pkt) * QN, MALLOC_CAP_SPIRAM);
  if (!enc || !dec || !pcm_in || !pcm_out || !q || opus_encoder_init(enc, MIC_RATE, 1, OPUS_APPLICATION_VOIP) != OPUS_OK ||
      opus_decoder_init(dec, 48000, 1) != OPUS_OK) {
    fail("no memory for the voice");
    vTaskDelete(nullptr);
    return;
  }
  opus_encoder_ctl(enc, OPUS_SET_COMPLEXITY(0));
  opus_encoder_ctl(enc, OPUS_SET_DTX(1));
  for (;;) {
    bool online = WiFi.status() == WL_CONNECTED;
    if (want_leave) {
      want_leave = false;
      want_press = want_release = false;
      if (st == AssistState::Listening) stopListening(false);
      if (st == AssistState::Speaking || st == AssistState::Thinking) {
        if (session) sendSimple("abort");
        speakEnd();
        drop_audio = true;
        setState(AssistState::Ready);
      }
      left_ms = millis();
    }
    if (want_tap) {
      want_tap = false;
      if (st == AssistState::Speaking) {
        if (session) sendSimple("abort");
        speakEnd();
        drop_audio = true;
        setState(AssistState::Ready);
      } else if (st == AssistState::Error) {
        setState(have_conn ? AssistState::Ready : AssistState::Off);
      }
    }
    // connection details from the OTA address
    if (active && online && (st == AssistState::Off || (st == AssistState::Ready && !have_conn))) {
      setState(AssistState::Checking);
      otaCheck();
    }
    if (st == AssistState::Activate && active && online && millis() - act_poll_ms > ACTIVATE_POLL_MS) {
      act_poll_ms = millis();
      activatePoll();
    }
    if (want_press) {
      want_press = false;
      if (st == AssistState::Ready || st == AssistState::Speaking || st == AssistState::Thinking) startListening();
    }
    if (want_release) {
      want_release = false;
      if (st == AssistState::Listening) stopListening(true);
    }
    if (st == AssistState::Listening) {
      recordFrame();
      if (millis() - st_ms > LISTEN_MAX_MS) stopListening(true);
    }
    if (ws && ws_wanted) ws->loop();
    // keep the connection open while the page is shown, so a press can talk at once (the TLS handshake blocks ~1 s)
    if (active && online && have_conn && st == AssistState::Ready && !ws_wanted && (int32_t)(millis() - retry_ms) >= 0) wsOpen();
    if (connecting && !session && millis() - ws_start_ms > CONNECT_MS) {
      wsClose();
      retry_ms = millis() + 20000;
      if (++ws_fails >= 2) have_conn = false;  // maybe a stale token: ask the OTA address again
      if (st == AssistState::Listening) Mic_Stop();
      if (st == AssistState::Listening || st == AssistState::Thinking)
        fail(L("server not reachable", "sunucuya ulaşılamadı", "server non raggiungibile"));
    }
    if (session && (listen_sent || st == AssistState::Thinking)) flushQueue();
    if (st == AssistState::Thinking && millis() - st_ms > ANSWER_MS) fail(L("no answer", "cevap yok", "nessuna risposta"));
    if (st == AssistState::Thinking && !session && !connecting) fail(L("connection lost", "bağlantı koptu", "connessione persa"));
    if (st == AssistState::Speaking && !ws_open) {
      speakEnd();
      setState(AssistState::Ready);
    }
    // close the connection a while after the page was left
    if (ws_wanted && !active && st == AssistState::Ready && millis() - left_ms > AWAY_CLOSE_MS) wsClose();
    bool busy = st == AssistState::Listening || st == AssistState::Speaking || connecting;
    if (!busy) delay(st == AssistState::Thinking || ws_open ? 5 : 30);
    else if (st != AssistState::Listening) delay(1);
  }
}

// ---------------------------------------------------------------------------------------------------------------
// UI side

void Assistant_Begin()
{
  mx = xSemaphoreCreateMutex();
  Preferences prefs;
  prefs.begin("assist", false);
  client_id = prefs.getString("uuid", "");
  if (client_id.length() != 36) {
    uint8_t b[16];
    esp_fill_random(b, sizeof(b));
    b[6] = (b[6] & 0x0F) | 0x40;  // version 4
    b[8] = (b[8] & 0x3F) | 0x80;
    char s[40];
    snprintf(s, sizeof(s), "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", b[0], b[1], b[2], b[3],
             b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    client_id = s;
    prefs.putString("uuid", client_id);
  }
  prefs.end();
}

static constexpr int TASK_STACK = 48 * 1024;

void Assistant_Enter()
{
  device_id = WiFi.macAddress();
  device_id.toLowerCase();
  String url = settings::assistOta();
  if (strcmp(url.c_str(), ota_url)) {  // a new server: start over
    strlcpy(ota_url, url.c_str(), sizeof(ota_url));
    if (st != AssistState::Off && st != AssistState::Listening && st != AssistState::Speaking) st = AssistState::Off;
  }
  strlcpy(lang_tag, L("en-US", "tr-TR", "it-IT"), sizeof(lang_tag));
  active = true;
  if (!task) {
    // libopus works on the stack: 48 KB in PSRAM keeps internal RAM for TLS (the TCB stays internal)
    StackType_t *stack = (StackType_t *)heap_caps_malloc(TASK_STACK, MALLOC_CAP_SPIRAM);
    static StaticTask_t tcb;
    if (stack) task = xTaskCreateStaticPinnedToCore(assistTask, "assist", TASK_STACK, nullptr, 2, stack, &tcb, 0);
  }
}

void Assistant_Leave()
{
  if (!active) return;
  active = false;
  want_leave = true;
}

void Assistant_PressStart() { want_press = true; }
void Assistant_PressEnd() { want_release = true; }
void Assistant_Tap() { want_tap = true; }

AssistState Assistant_State() { return st; }
uint32_t Assistant_StateMs() { return st_ms; }
float Assistant_Level() { return level_v; }
bool Assistant_Connecting() { return connecting; }
String Assistant_Heard() { return mx ? get(heard) : String(); }
String Assistant_Said() { return mx ? get(said) : String(); }
String Assistant_Code() { return mx ? get(act_code) : String(); }
String Assistant_Error() { return mx ? get(err_text) : String(); }

String Assistant_Json()
{
  static const char *const NAMES[] = { "off", "checking", "activate", "ready", "listening", "thinking", "speaking", "error" };
  cJSON *o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "state", NAMES[(int)st]);
  cJSON_AddStringToObject(o, "server", ota_url);
  cJSON_AddStringToObject(o, "code", Assistant_Code().c_str());
  cJSON_AddStringToObject(o, "heard", Assistant_Heard().c_str());
  cJSON_AddStringToObject(o, "said", Assistant_Said().c_str());
  cJSON_AddStringToObject(o, "error", Assistant_Error().c_str());
  cJSON_AddBoolToObject(o, "connected", session);
  cJSON_AddStringToObject(o, "client_id", client_id.c_str());
  char *s = cJSON_PrintUnformatted(o);
  String out = s ? s : "{}";
  if (s) cJSON_free(s);
  cJSON_Delete(o);
  return out;
}

#endif
