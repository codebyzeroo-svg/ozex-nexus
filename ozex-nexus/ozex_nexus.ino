/*
  OZEX NEXUS v15 - Arabic (Dal) + Groq AI (fallback) + PC Control
  Board: ESP32-4848S040C_I (ESP32-S3, ST7701 RGB, GT911 touch)
  Core 3.3.7

  === FIXES ===
  1. WiFi SSID: separate original (for connection) and display (safe to render)
  2. Groq tool-calling: assistant message with tool_calls included before tool result
  3. groqCallModel signature updated with toolArgs

  === SETUP ===
  1) cp secrets.h.example secrets.h
  2) Fill in GROQ_API_KEY_VALUE and PC_BRIDGE_URL_VALUE
  3) Board: ESP32S3 Dev Module / PSRAM: OPI / Partition: Huge APP
*/

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <WiFiManager.h>
#include <Preferences.h>
#include <Wire.h>
#include <time.h>
#include <math.h>
#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <BLEClient.h>
#include <Arduino_GFX_Library.h>

// ===== SECRETS (gitignored - copy secrets.h.example -> secrets.h) =====
#include "secrets.h"

// ===== Dal (Arabic) =====
#include <Dal.h>
#include <fonts/DalNoto14.h>
#include <fonts/DalNoto22.h>

#if __has_include(<fonts/DalNoto28.h>)
  #include <fonts/DalNoto28.h>
  #define HAS_DAL28 1
#else
  #define HAS_DAL28 0
#endif
#if __has_include(<fonts/DalNoto36.h>)
  #include <fonts/DalNoto36.h>
  #define HAS_DAL36 1
#else
  #define HAS_DAL36 0
#endif

// ===================== GROQ =====================
// Values come from secrets.h
static const char *GROQ_API_KEY = GROQ_API_KEY_VALUE;
static const char *GROQ_URL     = "https://api.groq.com/openai/v1/chat/completions";

static const char *GROQ_MODEL_CHAIN[] = {
  "llama-3.3-70b-versatile",
  "openai/gpt-oss-120b",
  "qwen/qwen3-32b",
  "openai/gpt-oss-20b",
  "llama-3.1-8b-instant"
};
static const int GROQ_MODEL_COUNT = sizeof(GROQ_MODEL_CHAIN) / sizeof(GROQ_MODEL_CHAIN[0]);
int groqBestModelIdx = 0;

// ===================== CONFIG =====================
static const char *DEVICE_NAME   = "OZEX-NEXUS";
static const char *PC_BRIDGE_URL = PC_BRIDGE_URL_VALUE;  // from secrets.h
static const char *SPACE_URL     = "https://services.swpc.noaa.gov/products/noaa-planetary-k-index.json";
static const float DEFAULT_LAT   = 25.3463f;
static const float DEFAULT_LON   = 55.4209f;
static const char *DEFAULT_CITY  = "SHARJAH";
static const int   TZ_OFFSET_SEC = 4 * 3600;

#define TOUCH_SDA 19
#define TOUCH_SCL 45
uint8_t TOUCH_ADDR = 0x5D;

struct WeatherInfo { const char* text; uint8_t icon; };

// ===================== LANG =====================
enum Lang { LANG_EN = 0, LANG_AR = 1, LANG_RU = 2 };
Lang lang = LANG_EN;

enum TKey {
  T_HELLO = 0, T_WIFI, T_CHAT, T_SPACE, T_MORE, T_BACK, T_SEND, T_SCAN,
  T_STOP, T_REFRESH, T_SETTINGS, T_WEATHER, T_BLE, T_NOTIFY,
  T_NEXUS_CONTROL, T_WI_FI_CENTER, T_CONNECTED, T_NOT_CONNECTED,
  T_NEARBY_NETWORKS, T_SETUP_PORTAL, T_CONNECT_TO_WIFI, T_PASSWORD,
  T_CONNECTING, T_CONN_FAILED, T_TYPE_PASS, T_BLUETOOTH, T_TAP_SCAN,
  T_LOCAL_WEATHER, T_COSMIC, T_NOTIFICATIONS, T_LATEST,
  T_WIFI_OFF_HINT, T_WIFI_OFF_LABEL, T_WIFI_NO_CONN,
  T_MANAGE_WIFI, T_LANGUAGE, T_CITY, T_LAT, T_LON,
  T_SPACE_WEATHER, T_OFFLINE, T_ONLINE, T_WIFI_STARTING,
  T_TYPING, T_YOU, T_HELLO_OZEX,
  T_WIFI_OFF_MSG, T_WIFI_CONN_MSG, T_WEATHER_LOADING, T_WEATHER_WAIT,
  T_ASK_HELP, T_INVALID_CITY, T_CITY_SET, T_LAT_SET, T_LON_SET,
  T_INVALID_LAT, T_INVALID_LON, T_BLE_SCANNING, T_BLE_FOUND, T_BLE_STOPPED,
  T_BLE_NO_SCAN, T_BLE_ALREADY, T_BLE_NO_DEVICES, T_BLE_CONNECTED,
  T_BLE_FAIL, T_BLE_CONNECTING, T_BLE_TAP_DEVICE,
  T_WEATHER_NEED_WIFI, T_WEATHER_CONNECTING, T_WEATHER_NOT_LOADED,
  T_TAP_FACE,
  T_LANG_EN, T_LANG_AR, T_LANG_RU,
  T_COUNT
};

const char* STR_EN[] = {
  "HELLO","WIFI","CHAT","SPACE","MORE","BACK","SEND","SCAN",
  "STOP","REFRESH","SETTINGS","WEATHER","BLE","NOTIFY",
  "NEXUS CONTROL","WI-FI CENTER","CONNECTED","NOT CONNECTED",
  "NEARBY NETWORKS","SETUP PORTAL","CONNECT TO WI-FI","PASSWORD:",
  "Connecting...","Connection failed","Type password, then SEND","BLUETOOTH / BLE","Tap SCAN to find",
  "LOCAL WEATHER","COSMIC OBSERVATORY","NOTIFICATIONS","LATEST MESSAGE",
  "WiFi OFF - enable in Settings","WiFi: OFF (tap to enable)","WiFi: NO CONNECTION",
  "MANAGE WIFI","LANGUAGE","City:","Lat:","Lon:",
  "SPACE WEATHER / NOAA","OFFLINE","ONLINE","WIFI STARTING...",
  "OZEX is typing","You:","HELLO, I'M OZEX",
  "WiFi is OFF - weather needs internet.","WiFi connecting... try again soon.","Weather loading...","Weather: waiting...",
  "Say 'help' for options","Invalid city name","City set to","Lat =","Lon =",
  "Invalid latitude","Invalid longitude","Scanning (5s)...","BLE devices found","Scan stopped",
  "No active scan","Already scanning...","No devices yet - tap SCAN","Connected!","Connect failed",
  "Connecting...","Tap device to connect",
  "WiFi is OFF - weather needs internet.","WiFi connecting...","Weather not loaded yet.",
  "You touched me!","English","Arabic","Russian"
};

const char* STR_AR[] = {
  "مرحبا","واي فاي","دردشة","الفضاء","المزيد","رجوع","إرسال","بحث",
  "إيقاف","تحديث","الإعدادات","الطقس","بلوتوث","إشعارات",
  "تحكم نيكسس","مركز الواي فاي","متصل","غير متصل",
  "الشبكات القريبة","بوابة الإعداد","اتصال بالواي فاي","كلمة المرور:",
  "جاري الاتصال...","فشل الاتصال","اكتب كلمة المرور ثم إرسال","بلوتوث / BLE","اضغط بحث للعثور",
  "الطقس المحلي","مرصد الفضاء","الإشعارات","أحدث رسالة",
  "الواي فاي مغلق - فعله من الإعدادات","واي فاي: مغلق (اضغط للتفعيل)","واي فاي: لا اتصال",
  "إدارة الواي فاي","اللغة","المدينة:","خط العرض:","خط الطول:",
  "طقس الفضاء / NOAA","غير متصل","متصل","جاري بدء الواي فاي...",
  "نيكسس يكتب","أنت:","مرحبا، أنا نيكسس",
  "الواي فاي مغلق - الطقس يحتاج إنترنت","جاري اتصال الواي فاي... جرب لاحقا","جاري تحميل الطقس...","الطقس: انتظار...",
  "اكتب مساعدة للخيارات","اسم مدينة غير صحيح","تم تعيين المدينة:","خط العرض =","خط الطول =",
  "خط عرض غير صحيح","خط طول غير صحيح","جاري البحث (5 ثوان)...","أجهزة BLE","تم إيقاف البحث",
  "لا بحث نشط","جاري البحث...","لا أجهزة - اضغط بحث","تم الاتصال!","فشل الاتصال",
  "جاري الاتصال...","اضغط جهاز للاتصال",
  "الواي فاي مغلق - الطقس يحتاج إنترنت","جاري اتصال الواي فاي...","الطقس غير محمل",
  "لمستني!","الإنجليزية","العربية","الروسية"
};

const char* STR_RU[] = {
  "PRIVET","WIFI","CHAT","KOSMOS","BOLSHE","NAZAD","OTPRAVIT","SKAN",
  "STOP","OBNOVIT","NASTROYKI","POGODA","BLE","UVEDOMLENIYA",
  "UPRAVLENIE","CENTR WIFI","PODKLYUCHENO","NE PODKLYUCHENO",
  "SETI RYADOM","PORTAL NASTROYKI","PODKLYUCHITSYA K WIFI","PAROL:",
  "PODKLYUCHENIE...","OSHIBKA","VVEDITE PAROL","BLUETOOTH / BLE","NAZHMITE SKAN",
  "MESTNAYA POGODA","KOSMICHESKAYA OBS","UVEDOMLENIYA","POSLEDNEE",
  "WIFI VYKL - VKLYUCHITE","WIFI: VYKL (NAZHMI)","WIFI: NET SOEDINENIYA",
  "UPRAVLENIE WIFI","YAZYK","GOROD:","SHIROTA:","DOLGOTA:",
  "KOSM POGODA / NOAA","OFFLAYN","ONLAYN","ZAPUSK WIFI...",
  "OZEX PECHATAET","VY:","PRIVET, YA OZEX",
  "WIFI VYKL - NUZHEN INTERNET","WIFI PODKLYUCHAETSYA...","ZAGRUZKA POGODY...","POGODA: OZHIDANIE...",
  "NAPISHITE 'HELP'","NEVERNOE NAZVANIE","GOROD USTANOVLEN","SHIROTA =","DOLGOTA =",
  "NEVERNAYA SHIROTA","NEVERNAYA DOLGOTA","SKANIROVANIE (5s)...","USTROYSTV BLE","SKAN OSTANOVLEN",
  "NET SKANA","UZHE SKANIRUYU...","NET USTROYSTV - NAZHMITE SKAN","PODKLYUCHENO!","OSHIBKA PODKL",
  "PODKLYUCHENIE...","NAZHMITE NA USTROYSTVO",
  "WIFI VYKL - NUZHEN INTERNET","WIFI PODKLYUCHAETSYA...","POGODA NE ZAGRUZHENA",
  "TY MENYA TROGAL!","ANGLIYSKIY","ARABSKIY","RUSSKIY"
};

const char* T(int key) {
  if (key < 0 || key >= T_COUNT) return "";
  if (lang == LANG_AR) return STR_AR[key];
  if (lang == LANG_RU) return STR_RU[key];
  return STR_EN[key];
}

// ===================== TRANSLIT (RU only) =====================
const char* cyrillicChar(uint16_t cp) {
  switch (cp) {
    case 0x0430: return "a";  case 0x0431: return "b";  case 0x0432: return "v";
    case 0x0433: return "g";  case 0x0434: return "d";  case 0x0435: return "e";
    case 0x0451: return "yo"; case 0x0436: return "zh"; case 0x0437: return "z";
    case 0x0438: return "i";  case 0x0439: return "y";  case 0x043A: return "k";
    case 0x043B: return "l";  case 0x043C: return "m";  case 0x043D: return "n";
    case 0x043E: return "o";  case 0x043F: return "p";  case 0x0440: return "r";
    case 0x0441: return "s";  case 0x0442: return "t";  case 0x0443: return "u";
    case 0x0444: return "f";  case 0x0445: return "kh"; case 0x0446: return "ts";
    case 0x0447: return "ch"; case 0x0448: return "sh"; case 0x0449: return "sch";
    case 0x044A: return "";   case 0x044B: return "y";  case 0x044C: return "";
    case 0x044D: return "e";  case 0x044E: return "yu"; case 0x044F: return "ya";
    default: return "";
  }
}

String toLatinSafe(const String& s) {
  String out;
  out.reserve(s.length() + 8);
  const unsigned char* p = (const unsigned char*)s.c_str();
  int n = s.length(), i = 0;
  while (i < n) {
    unsigned char c = p[i];
    if (c < 0x80) { out += (char)c; i++; }
    else if ((c & 0xE0) == 0xC0 && i + 1 < n) {
      uint16_t cp = ((c & 0x1F) << 6) | (p[i+1] & 0x3F);
      if (cp >= 0x0400 && cp <= 0x04FF) out += cyrillicChar(cp);
      else out += "?";
      i += 2;
    } else if ((c & 0xF0) == 0xE0 && i + 2 < n) { out += "?"; i += 3; }
    else if ((c & 0xF8) == 0xF0 && i + 3 < n) { out += "?"; i += 4; }
    else i++;
  }
  return out;
}

bool containsArabic(const String& s) {
  const unsigned char* p = (const unsigned char*)s.c_str();
  for (int i = 0; i < s.length(); i++) {
    if (p[i] >= 0xD8 && p[i] <= 0xDB) return true;
  }
  return false;
}

// ===================== DISPLAY =====================
Arduino_DataBus *bus = new Arduino_ESP32SPI(GFX_NOT_DEFINED, 39, 48, 47, GFX_NOT_DEFINED);
Arduino_ESP32RGBPanel *rgbpanel = new Arduino_ESP32RGBPanel(
  18, 17, 16, 21, 4, 5, 6, 7, 15, 8, 20, 3, 46, 9, 10,
  11, 12, 13, 14, 0, 1, 10, 8, 50, 1, 10, 8, 20,
  10, 6000000L, true);

static const uint8_t st7701_init[] = {
  BEGIN_WRITE,
  WRITE_COMMAND_8, 0xFF, WRITE_BYTES, 5, 0x77,0x01,0x00,0x00,0x10,
  WRITE_C8_D16,0xC0,0x3B,0x00, WRITE_C8_D16,0xC1,0x0D,0x02,
  WRITE_C8_D16,0xC2,0x31,0x05, WRITE_C8_D8,0xCD,0x00,
  WRITE_COMMAND_8,0xB0, WRITE_BYTES,16,0x00,0x11,0x18,0x0E,0x11,0x06,0x07,0x08,0x07,0x22,0x04,0x12,0x0F,0xAA,0x31,0x18,
  WRITE_COMMAND_8,0xB1, WRITE_BYTES,16,0x00,0x11,0x19,0x0E,0x12,0x07,0x08,0x08,0x08,0x22,0x04,0x11,0x11,0xA9,0x32,0x18,
  WRITE_COMMAND_8,0xFF, WRITE_BYTES,5,0x77,0x01,0x00,0x00,0x11,
  WRITE_C8_D8,0xB0,0x60, WRITE_C8_D8,0xB1,0x32, WRITE_C8_D8,0xB2,0x07,
  WRITE_C8_D8,0xB3,0x80, WRITE_C8_D8,0xB5,0x49, WRITE_C8_D8,0xB7,0x85,
  WRITE_C8_D8,0xB8,0x21, WRITE_C8_D8,0xC1,0x78, WRITE_C8_D8,0xC2,0x78,
  WRITE_COMMAND_8,0xE0, WRITE_BYTES,3,0x00,0x1B,0x02,
  WRITE_COMMAND_8,0xE1, WRITE_BYTES,11,0x08,0xA0,0x00,0x00,0x07,0xA0,0x00,0x00,0x00,0x44,0x44,
  WRITE_COMMAND_8,0xE2, WRITE_BYTES,12,0x11,0x11,0x44,0x44,0xED,0xA0,0x00,0x00,0xEC,0xA0,0x00,0x00,
  WRITE_COMMAND_8,0xE3, WRITE_BYTES,4,0x00,0x00,0x11,0x11,
  WRITE_C8_D16,0xE4,0x44,0x44,
  WRITE_COMMAND_8,0xE5, WRITE_BYTES,16,0x0A,0xE9,0xD8,0xA0,0x0C,0xEB,0xD8,0xA0,0x0E,0xED,0xD8,0xA0,0x10,0xEF,0xD8,0xA0,
  WRITE_COMMAND_8,0xE6, WRITE_BYTES,4,0x00,0x00,0x11,0x11,
  WRITE_C8_D16,0xE7,0x44,0x44,
  WRITE_COMMAND_8,0xE8, WRITE_BYTES,16,0x09,0xE8,0xD8,0xA0,0x0B,0xEA,0xD8,0xA0,0x0D,0xEC,0xD8,0xA0,0x0F,0xEE,0xD8,0xA0,
  WRITE_COMMAND_8,0xEB, WRITE_BYTES,7,0x02,0x00,0xE4,0xE4,0x88,0x00,0x40,
  WRITE_C8_D16,0xEC,0x3C,0x00,
  WRITE_COMMAND_8,0xED, WRITE_BYTES,16,0xAB,0x89,0x76,0x54,0x02,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x20,0x45,0x67,0x98,0xBA,
  WRITE_COMMAND_8,0xFF, WRITE_BYTES,5,0x77,0x01,0x00,0x00,0x13,
  WRITE_C8_D8,0xE5,0xE4,
  WRITE_COMMAND_8,0xFF, WRITE_BYTES,5,0x77,0x01,0x00,0x00,0x00,
  WRITE_C8_D8,0x3A,0x50,
  WRITE_COMMAND_8,0x11,
  END_WRITE, DELAY,120, BEGIN_WRITE, WRITE_COMMAND_8,0x29, END_WRITE
};

Arduino_RGB_Display *gfx = new Arduino_RGB_Display(
  480, 480, rgbpanel, 0, true, bus, GFX_NOT_DEFINED, st7701_init, sizeof(st7701_init));

// ===== Dal objects =====
DalText dal14(&DalNoto14);
DalText dal22(&DalNoto22);
#if HAS_DAL28
DalText dal28(&DalNoto28);
#endif
#if HAS_DAL36
DalText dal36(&DalNoto36);
#endif

DalText* pickArabicFont(uint8_t size) {
#if HAS_DAL36
  if (size >= 4) return &dal36;
#endif
#if HAS_DAL28
  if (size >= 3) return &dal28;
#endif
  (void)size;
  return &dal22;
}

// ===================== COLORS =====================
#define C_BG      0x0000
#define C_PANEL   0x0841
#define C_CARD    0x10A3
#define C_CARD2   0x18E3
#define C_BLUE    0x05FF
#define C_CYAN    0x07FF
#define C_WHITE   0xFFFF
#define C_MUTED   0x7BEF
#define C_DIM     0x4A59
#define C_GREEN   0x07E0
#define C_RED     0xF800
#define C_YELLOW  0xFFE0
#define C_ORANGE  0xFD20

// ===================== GLOBALS =====================
Preferences prefs;
WiFiManager wifiManager;
BLEScan *bleScan = nullptr;
WiFiManagerParameter *g_pCity = nullptr, *g_pLat = nullptr, *g_pLon = nullptr;

enum Page { HOME, WIFI_PAGE, WIFI_PASS_PAGE, BLUETOOTH_PAGE, WEATHER_PAGE,
            SPACE_PAGE, NOTIFY_PAGE, SETTINGS_PAGE, CHAT_PAGE, LANG_PAGE };
Page page = HOME;
bool wifiEnabled = false;

String city = DEFAULT_CITY;
float latitude = DEFAULT_LAT, longitude = DEFAULT_LON;
String weatherLine = "Weather: waiting...";
String kpLine = "Kp: waiting...";
String statusLine;
String lastNotification = "No notifications";
String bleSummary;
String currentTime = "--:--";
String currentDate = "---- -- --";

String weatherCondition = "";
uint8_t weatherIcon = 2;
String weatherTimeZone = "";
int weatherUtcOffset = TZ_OFFSET_SEC;
int weatherTempC = 0, weatherHum = 0;
float weatherWind = 0;

uint32_t lastClock = 0, lastTouch = 0, lastSpaceAnim = 0;
uint32_t lastWeatherAttempt = 0, lastSpaceAttempt = 0, lastNotifyAttempt = 0;
uint32_t notifyInterval = 30000;
bool weatherOk = false, spaceOk = false;

volatile bool bleScanComplete = false;
volatile int bleScanResultCount = 0;
char bleDeviceNames[6][48];
char bleAddrStr[6][18];
volatile int bleDeviceCount = 0;
volatile bool bleConnectDone = false;
volatile int bleConnectResult = 0;
int bleConnectTarget = -1;

uint32_t wifiConnectStart = 0;
bool wifiAttemptActive = false;
String lastConnectedSsid = "";
volatile bool wifiStateChanged = false;

struct EyeState {
  float lookX=0, lookY=0, curX=0, curY=0;
  uint32_t nextSaccade=0, nextBlink=0, blinkStart=0;
  bool blinking=false, happy=true;
} eyes;

struct ChatEntry { char text[300]; bool user; };
ChatEntry chatLog[10];
int chatLogCount = 0;
String chatInput = "";
volatile bool chatWaiting = false, chatTaskRunning = false, chatReplyReady = false;
char chatReply[300] = "";
String chatPendingMsg;

// ✅ FIX: separate original SSID (for connection) and display (safe to render)
struct WifiNet { char ssid[33]; char display[33]; int rssi; bool enc; };
WifiNet wifiNets[8];
int wifiNetCount = 0;
String wifiPassInput = "", wifiSelectedSsid = "";
volatile bool wifiConnecting = false;
volatile int wifiConnectResult = 0;

#define KEY_INSERT  0
#define KEY_BACK    1
#define KEY_SHIFT   2
#define KEY_SEND    3
#define KEY_MODE    4
#define KEY_LANG    5
#define KEY_SPACE   6

struct KeyBtn { int16_t x, y, w, h; char label[8]; int16_t code; };
KeyBtn kbKeys[40];
int kbKeyCount = 0;
int kbMode = 0;
bool kbShift = false;
enum KBContext { KB_NONE, KB_CHAT, KB_WIFI_PASS };
KBContext kbCtx = KB_NONE;

const char* kbEN[26] = {
  "q","w","e","r","t","y","u","i","o","p",
  "a","s","d","f","g","h","j","k","l",
  "z","x","c","v","b","n","m"
};
const char* kbAR[28] = {
  "ا","ب","ت","ث","ج","ح","خ","د","ذ","ر",
  "ز","س","ش","ص","ض","ط","ظ","ع","غ","ف",
  "ق","ك","ل","م","ن","ه","و","ي"
};
const char* kbRU[26] = {
  "a","b","v","g","d","e","zh","z","i","y",
  "k","l","m","n","o","p","r","s","t",
  "u","f","kh","ts","ch","sh","sch"
};
const char* kbNum[26] = {
  "1","2","3","4","5","6","7","8","9","0",
  "-","_","=","+","(",")","[","]","/",
  ":",";","\"","'",",","?","!"
};
const char* kbSym[26] = {
  "@","#","$","%","^","&","*","~","`","|",
  "<",">","{","}","\\","/",";",":","\"",
  "'","?","!","...","--","==","++"
};

// ===================== TEXT =====================
String displayText(const String& s) {
  if (containsArabic(s)) return s;
  return toLatinSafe(s);
}

void centerText(const String& s, int y, uint8_t size, uint16_t color) {
  String safe = displayText(s);
  if (containsArabic(safe)) {
    DalText* d = pickArabicFont(size);
    dalDraw(gfx, *d, safe.c_str(), 10, y, 460, DAL_CENTER, color, C_BG);
  } else {
    gfx->setTextSize(size);
    gfx->setTextColor(color);
    int16_t x1, y1; uint16_t w, h;
    gfx->getTextBounds(safe, 0, y, &x1, &y1, &w, &h);
    gfx->setCursor((480 - (int)w) / 2, y);
    gfx->print(safe);
  }
}

void drawText(const String& s, int x, int y, uint16_t color, uint8_t size) {
  String safe = displayText(s);
  if (containsArabic(safe)) {
    DalText* d = pickArabicFont(size);
    dalDraw(gfx, *d, safe.c_str(), x, y, 480 - x, DAL_LEFT, color, C_BG);
  } else {
    gfx->setTextSize(size);
    gfx->setTextColor(color);
    gfx->setCursor(x, y);
    gfx->print(safe);
  }
}

void drawTextAt(const char* s, int x, int y, uint16_t color, uint8_t size) {
  drawText(String(s), x, y, color, size);
}

// ===================== UI =====================
uint16_t wifiDotColor() {
  if (!wifiEnabled) return C_DIM;
  if (WiFi.isConnected()) return C_GREEN;
  if (wifiAttemptActive) return C_YELLOW;
  return C_ORANGE;
}

void header(const char *titleKey) {
  gfx->fillScreen(C_BG);
  gfx->fillRect(0, 0, 480, 54, C_PANEL);
  gfx->drawFastHLine(0, 54, 480, C_BLUE);
  drawTextAt("OZEX", 18, 16, C_CYAN, 2);
  drawTextAt(titleKey, 140, 16, C_WHITE, 2);
  drawText(currentTime, 340, 16, C_WHITE, 2);
  gfx->fillCircle(466, 25, 6, wifiDotColor());
}

void button(int x, int y, int w, int h, const char *label, bool active = false) {
  uint16_t fill = active ? 0x10A3 : C_PANEL;
  gfx->fillRoundRect(x, y, w, h, 12, fill);
  gfx->drawRoundRect(x, y, w, h, 12, C_BLUE);
  String safe = displayText(String(label));
  if (containsArabic(safe)) {
    dalDraw(gfx, dal22, safe.c_str(), x, y + (h - 22) / 2, w, DAL_CENTER, C_WHITE, fill);
  } else {
    gfx->setTextSize(2);
    gfx->setTextColor(C_WHITE);
    int16_t x1, y1; uint16_t tw, th;
    gfx->getTextBounds(safe, 0, 0, &x1, &y1, &tw, &th);
    gfx->setCursor(x + (w - tw) / 2, y + (h - th) / 2);
    gfx->print(safe);
  }
}

void backButton(int x, int y) {
  gfx->fillRoundRect(x, y, 80, 28, 8, C_CARD2);
  gfx->drawRoundRect(x, y, 80, 28, 8, C_BLUE);
  String lbl = displayText(String("< ") + T(T_BACK));
  if (containsArabic(lbl)) {
    dalDraw(gfx, dal22, lbl.c_str(), x, y + 3, 80, DAL_CENTER, C_WHITE, C_CARD2);
  } else {
    gfx->setTextSize(1);
    gfx->setTextColor(C_WHITE);
    int16_t x1, y1; uint16_t tw, th;
    gfx->getTextBounds(lbl, 0, 0, &x1, &y1, &tw, &th);
    gfx->setCursor(x + (80 - tw) / 2, y + 8);
    gfx->print(lbl);
  }
}

static inline bool hit(int x, int y, int rx, int ry, int rw, int rh) {
  return (x >= rx) && (x < rx + rw) && (y >= ry) && (y < ry + rh);
}

// ===================== FORWARD =====================
void scanWifiNetworks();
void renderPage();
void wifiPowerOn();
void buildKeyboard();
void drawKeyboard();

// ===================== WIFI =====================
void wifiPowerOn() {
  wifiEnabled = true;
  prefs.putBool("wifiEn", true);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(DEVICE_NAME);
  WiFi.setAutoReconnect(true);
  if (lastConnectedSsid.length() > 0) {
    WiFi.begin();
    wifiConnectStart = millis();
    wifiAttemptActive = true;
    statusLine = String(T(T_WIFI_STARTING));
  } else {
    wifiAttemptActive = false;
    statusLine = "WiFi: NO CONFIG";
    if (page == SETTINGS_PAGE || page == HOME) { page = WIFI_PAGE; scanWifiNetworks(); }
  }
}

void wifiPowerOff() {
  wifiEnabled = false;
  prefs.putBool("wifiEn", false);
  wifiAttemptActive = false;
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  statusLine = String(T(T_OFFLINE));
}

// ===================== EYES =====================
void initEyes() { eyes.nextSaccade = millis() + 2000; eyes.nextBlink = millis() + 4000; }
void updateEyes() {
  uint32_t now = millis();
  if (now > eyes.nextSaccade && !eyes.blinking) {
    eyes.lookX = (random(-100, 101)) / 100.0f;
    eyes.lookY = (random(-60, 61)) / 100.0f;
    if (random(0, 3) == 0) { eyes.lookX *= 0.3f; eyes.lookY *= 0.3f; }
    eyes.nextSaccade = now + 1500 + random(0, 3500);
  }
  eyes.curX += (eyes.lookX - eyes.curX) * 0.12f;
  eyes.curY += (eyes.lookY - eyes.curY) * 0.12f;
  if (eyes.blinking) {
    if (now - eyes.blinkStart > 130) { eyes.blinking = false; eyes.nextBlink = now + 3000 + random(0, 5000); }
  } else if (now > eyes.nextBlink) { eyes.blinking = true; eyes.blinkStart = now; }
}
void drawOneEye(int x, int y, int w, int h) {
  if (eyes.blinking) { gfx->fillRoundRect(x, y + h/2 - 5, w, 10, 5, C_CYAN); return; }
  uint16_t eyeColor = eyes.happy ? C_CYAN : C_BLUE;
  gfx->fillRoundRect(x, y, w, h, h/2, eyeColor);
  int cx = x + w/2 + (int)(eyes.curX * 18);
  int cy = y + h/2 + (int)(eyes.curY * 10);
  gfx->fillCircle(cx, cy, 18, C_WHITE);
  gfx->fillCircle(cx, cy, 11, C_BLUE);
  gfx->fillCircle(cx, cy, 5, C_BG);
  gfx->fillCircle(cx - 3, cy - 3, 2, C_WHITE);
}
void drawFaceEyes() { gfx->fillRect(110, 128, 260, 80, C_BG); drawOneEye(120, 135, 105, 68); drawOneEye(255, 135, 105, 68); }
void drawFaceMouth() {
  gfx->fillRect(190, 210, 100, 50, C_BG);
  if (eyes.happy) gfx->drawArc(240, 245, 34, 25, 20, 160, C_CYAN);
  else gfx->drawLine(212, 250, 268, 250, C_CYAN);
}
void drawFace() {
  gfx->fillRect(40, 60, 400, 240, C_BG);
  gfx->drawRoundRect(50, 62, 380, 230, 32, 0x025F);
  gfx->drawRoundRect(56, 68, 368, 218, 28, C_BLUE);
  drawFaceEyes(); drawFaceMouth();
}
void animateHome() {
  static uint32_t last = 0;
  if (millis() - last < 33) return;
  last = millis();
  updateEyes(); drawFaceEyes();
}

// ===================== WEATHER ICON =====================
void drawWeatherIcon(int cx, int cy, uint8_t icon) {
  auto sun = [&](int x, int y, int r) {
    gfx->fillCircle(x, y, r, C_YELLOW);
    for (int i = 0; i < 8; i++) {
      float a = i * PI / 4.0f;
      gfx->drawLine(x + (int)((r+4)*cos(a)), y + (int)((r+4)*sin(a)),
                    x + (int)((r+14)*cos(a)), y + (int)((r+14)*sin(a)), C_YELLOW);
    }
  };
  auto cloud = [&](int x, int y, uint16_t c) {
    gfx->fillCircle(x-18, y, 16, c); gfx->fillCircle(x+6, y-6, 20, c);
    gfx->fillCircle(x+26, y, 14, c); gfx->fillRoundRect(x-34, y, 74, 20, 10, c);
  };
  switch (icon) {
    case 0: sun(cx, cy, 26); break;
    case 1: sun(cx-14, cy-10, 20); cloud(cx+8, cy+10, C_WHITE); break;
    case 2: cloud(cx, cy, C_WHITE); break;
    case 3: cloud(cx, cy-8, C_MUTED); for(int i=0;i<3;i++) gfx->drawFastHLine(cx-28, cy+18+i*6, 56, C_MUTED); break;
    case 4: cloud(cx, cy-8, C_WHITE); for(int i=0;i<4;i++) gfx->drawLine(cx-20+i*14, cy+16, cx-24+i*14, cy+26, C_CYAN); break;
    case 5: cloud(cx, cy-8, C_WHITE); for(int i=0;i<4;i++) gfx->drawLine(cx-20+i*14, cy+14, cx-26+i*14, cy+30, C_BLUE); break;
    case 6: cloud(cx, cy-8, C_WHITE); for(int i=0;i<4;i++) gfx->fillCircle(cx-20+i*14, cy+22, 3, C_CYAN); break;
    case 7: cloud(cx, cy-8, C_MUTED); gfx->fillTriangle(cx, cy+8, cx+12, cy+8, cx-2, cy+30, C_YELLOW); gfx->fillTriangle(cx+4, cy+14, cx+16, cy+14, cx+2, cy+36, C_YELLOW); break;
  }
}
WeatherInfo wmoToInfo(int code) {
  switch (code) {
    case 0: return {"Clear sky", 0};
    case 1: return {"Mainly clear", 1};
    case 2: return {"Partly cloudy", 1};
    case 3: return {"Overcast", 2};
    case 45: case 48: return {"Fog", 3};
    case 51: case 53: case 55: return {"Drizzle", 4};
    case 56: case 57: return {"Freezing drizzle", 4};
    case 61: case 63: case 65: return {"Rain", 5};
    case 66: case 67: return {"Freezing rain", 5};
    case 71: case 73: case 75: return {"Snow", 6};
    case 77: return {"Snow grains", 6};
    case 80: case 81: case 82: return {"Rain showers", 5};
    case 85: case 86: return {"Snow showers", 6};
    case 95: return {"Thunderstorm", 7};
    case 96: case 99: return {"Thunder + hail", 7};
    default: return {"Unknown", 2};
  }
}

// ===================== CHAT =====================
void addChat(const char* text, bool user) {
  if (chatLogCount >= 10) {
    for (int i = 1; i < 10; i++) chatLog[i-1] = chatLog[i];
    chatLogCount = 9;
  }
  strncpy(chatLog[chatLogCount].text, text, 299);
  chatLog[chatLogCount].text[299] = 0;
  chatLog[chatLogCount].user = user;
  chatLogCount++;
}

String pickRandom(const char* arr[], int n) {
  return n > 0 ? String(arr[random(0, n)]) : String("");
}

bool evalMath(const String& s, float& result) {
  String m = s; m.replace(" ", ""); m.replace("x", "*"); m.replace("X", "*");
  int opPos = -1; char op = 0;
  for (int i = 1; i < (int)m.length(); i++) {
    char c = m[i];
    if (c=='+'||c=='-'||c=='*'||c=='/') { op=c; opPos=i; break; }
  }
  if (opPos < 0) return false;
  String left = m.substring(0, opPos), right = m.substring(opPos+1);
  if (left.length()==0||right.length()==0) return false;
  for (int i=0;i<(int)left.length();i++) if (!isdigit(left[i]) && left[i]!='.' && left[i]!='-') return false;
  for (int i=0;i<(int)right.length();i++) if (!isdigit(right[i]) && right[i]!='.' && right[i]!='-') return false;
  float lv = left.toFloat(), rv = right.toFloat();
  switch (op) {
    case '+': result = lv + rv; return true;
    case '-': result = lv - rv; return true;
    case '*': result = lv * rv; return true;
    case '/': if (rv == 0) return false; result = lv / rv; return true;
  }
  return false;
}

String preprocessCommand(const String& msg) {
  String ml = msg; ml.toLowerCase(); ml.trim();
  if (ml.startsWith("set city ")) {
    String nc = msg.substring(9); nc.trim();
    if (nc.length() > 0 && nc.length() <= 30) { city = nc; prefs.putString("city", city); return String(T(T_CITY_SET)) + " " + city; }
    return String(T(T_INVALID_CITY));
  }
  if (ml.startsWith("set lat ")) {
    float v = msg.substring(8).toFloat();
    if (v >= -90 && v <= 90) { latitude = v; prefs.putFloat("lat", latitude); return String(T(T_LAT_SET)) + " " + String(latitude, 4); }
    return String(T(T_INVALID_LAT));
  }
  if (ml.startsWith("set lon ")) {
    float v = msg.substring(8).toFloat();
    if (v >= -180 && v <= 180) { longitude = v; prefs.putFloat("lon", longitude); return String(T(T_LON_SET)) + " " + String(longitude, 4); }
    return String(T(T_INVALID_LON));
  }
  return "";
}

String localBotReply(const String& msg) {
  String ml = msg; ml.toLowerCase(); ml.trim();
  if (ml.length() == 0) return "؟";
  if (ml == "help" || ml.indexOf("what can") >= 0 || ml.indexOf("مساعدة") >= 0) return String(T(T_ASK_HELP));
  if (ml.indexOf("hello")>=0||ml.indexOf("hi")>=0||ml.indexOf("hey")>=0||ml.indexOf("مرحبا")>=0||ml.indexOf("سلام")>=0) {
    if (lang == LANG_AR) { const char* g[] = {"أهلاً!","مرحباً!","سلام!"}; return pickRandom(g, 3); }
    if (lang == LANG_RU) { const char* g[] = {"PRIVET!","ZDRAVSTVUY!","HAY!"}; return pickRandom(g, 3); }
    const char* g[] = {"Hello!","Hi there!","Hey! What's up?","Greetings!"};
    return pickRandom(g, 4);
  }
  if (ml.indexOf("how are you")>=0||ml.indexOf("كيف حالك")>=0) {
    if (lang == LANG_AR) return "بخير، شكراً!";
    if (lang == LANG_RU) return "OTLICHNO, SPASIBO!";
    return "Feeling electric!";
  }
  if (ml.indexOf("time")>=0||ml.indexOf("الوقت")>=0) return currentTime + " - " + city;
  if (ml.indexOf("date")>=0||ml.indexOf("today")>=0||ml.indexOf("التاريخ")>=0) return currentDate;
  if (ml.indexOf("weather")>=0||ml.indexOf("temp")>=0||ml.indexOf("الطقس")>=0) {
    if (!wifiEnabled) return String(T(T_WEATHER_NEED_WIFI));
    if (!WiFi.isConnected()) return String(T(T_WEATHER_CONNECTING));
    if (!weatherOk) return String(T(T_WEATHER_NOT_LOADED));
    return weatherCondition + " " + city + ": " + String(weatherTempC) + "C, " + String(weatherHum) + "%, " + String(weatherWind, 1) + " km/h";
  }
  float res;
  if (evalMath(ml, res)) return String("= ") + String(res, 2);
  if (ml.indexOf("dice")>=0||ml.indexOf("roll")>=0||ml.indexOf("نرد")>=0) return "→ " + String(random(1, 7));
  if (ml.indexOf("coin")>=0||ml.indexOf("flip")>=0||ml.indexOf("عملة")>=0) {
    if (lang == LANG_AR) return random(2) ? "وجه" : "ظهر";
    if (lang == LANG_RU) return random(2) ? "OREL" : "RESHKA";
    return random(2) ? "Heads" : "Tails";
  }
  if (ml.endsWith("?") || ml.endsWith("؟")) {
    if (lang == LANG_AR) { const char* a[] = {"نعم","لا","ربما","بالتأكيد"}; return pickRandom(a, 4); }
    if (lang == LANG_RU) { const char* a[] = {"DA","NET","MOZHET BYT","OPREDELENNO"}; return pickRandom(a, 4); }
    const char* a[] = {"Yes","No","Maybe","Definitely","Very doubtful"};
    return pickRandom(a, 5);
  }
  if (ml.indexOf("joke")>=0||ml.indexOf("نكتة")>=0) {
    if (lang == LANG_AR) {
      const char* j[] = {
        "لماذا يفضل المبرمج العمل ليلاً؟ لأن الضوء يجذب الأخطاء!",
        "سألت الواي فاي عن كلمة المرور، قال: مش فاكر!"
      };
      return pickRandom(j, 2);
    }
    const char* j[] = {
      "Why do Java devs wear glasses? Because they don't C#.",
      "There are 10 types of people: those who understand binary, and those who don't."
    };
    return pickRandom(j, 2);
  }
  if (ml.indexOf("thank")>=0||ml.indexOf("شكرا")>=0) {
    if (lang == LANG_AR) return "العفو!";
    if (lang == LANG_RU) return "POZHALUYSTA!";
    return "You're welcome!";
  }
  if (ml.indexOf("bye")>=0||ml.indexOf("مع السلامة")>=0) {
    if (lang == LANG_AR) return "مع السلامة!";
    if (lang == LANG_RU) return "POKA!";
    return "Bye!";
  }
  if (!wifiEnabled || !WiFi.isConnected()) {
    if (lang == LANG_AR) return "جرب: نكتة، 2+2، نرد، عملة";
    if (lang == LANG_RU) return "POPROBUY: SHUTKA, 2+2, KUBIK, MONETA";
    return "Try: joke, 2+2, dice, coin";
  }
  if (lang == LANG_AR) return "أحتاج عقل الكمبيوتر. الجسر متوقف؟";
  if (lang == LANG_RU) return "NUZHEN MOY PC-MOZG. MOST OFFLINE?";
  return "I need my PC brain. Bridge offline?";
}

// ===================== PC BRIDGE =====================
String sendPcAction(const String& action, const String& value) {
  if (!wifiEnabled || !WiFi.isConnected()) return "PC bridge offline";
  HTTPClient http;
  String url = String(PC_BRIDGE_URL) + "/execute";
  if (!http.begin(url)) return "bridge begin failed";
  http.addHeader("Content-Type", "application/json");
  JsonDocument doc;
  doc["action"] = action;
  doc["value"] = value;
  String body; serializeJson(doc, body);
  int code = http.POST(body);
  String res = "";
  if (code == 200) {
    JsonDocument r;
    if (!deserializeJson(r, http.getString())) res = r["result"] | "ok";
    else res = "parse error";
  } else res = "HTTP " + String(code);
  http.end();
  Serial.println("[PC] " + action + " => " + res);
  return res;
}

// ===================== GROQ + TOOL CALLING (FIXED) =====================
String groqCallModel(const String& model, const String& sysPrompt,
                     const String& userMsg, const String& toolResult,
                     const String& toolCallId, const String& toolName,
                     const String& toolArgs,     // ✅ NEW
                     int& httpCodeOut) {
  WiFiClientSecure client; client.setInsecure();
  HTTPClient http;
  if (!http.begin(client, GROQ_URL)) { httpCodeOut = -1; return ""; }
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + GROQ_API_KEY);
  http.setTimeout(25000);

  JsonDocument doc;
  doc["model"] = model;
  doc["temperature"] = 0.5;
  doc["max_tokens"] = 250;

  JsonArray msgs = doc["messages"].to<JsonArray>();
  { JsonObject m = msgs.add<JsonObject>(); m["role"]="system"; m["content"]=sysPrompt; }
  { JsonObject m = msgs.add<JsonObject>(); m["role"]="user"; m["content"]=userMsg; }

  if (toolResult.length() > 0) {
    // ✅ 1) assistant message with tool_calls (REQUIRED by Groq/OpenAI)
    JsonObject am = msgs.add<JsonObject>();
    am["role"] = "assistant";
    am["content"] = "";
    JsonArray tcs = am["tool_calls"].to<JsonArray>();
    JsonObject tc = tcs.add<JsonObject>();
    tc["id"] = toolCallId;
    tc["type"] = "function";
    JsonObject f = tc["function"].to<JsonObject>();
    f["name"] = toolName;
    f["arguments"] = toolArgs;

    // ✅ 2) tool message with result
    JsonObject tr = msgs.add<JsonObject>();
    tr["role"] = "tool";
    tr["tool_call_id"] = toolCallId;
    tr["content"] = toolResult;
  } else {
    JsonArray tools = doc["tools"].to<JsonArray>();
    JsonObject t = tools.add<JsonObject>();
    t["type"] = "function";
    JsonObject f = t["function"].to<JsonObject>();
    f["name"] = "pc_action";
    f["description"] = "Execute an action on the user's PC. Actions: open_url, search_web, run_command, media, type_text, lock, shutdown, restart.";
    JsonObject p = f["parameters"].to<JsonObject>();
    p["type"] = "object";
    JsonObject props = p["properties"].to<JsonObject>();
    JsonObject a1 = props["action"].to<JsonObject>();
    a1["type"] = "string";
    JsonArray en = a1["enum"].to<JsonArray>();
    en.add("open_url"); en.add("search_web"); en.add("run_command"); en.add("media");
    en.add("type_text"); en.add("lock"); en.add("shutdown"); en.add("restart");
    JsonObject a2 = props["value"].to<JsonObject>(); a2["type"]="string";
    JsonArray req = p["required"].to<JsonArray>(); req.add("action"); req.add("value");
    doc["tool_choice"] = "auto";
  }

  String body; serializeJson(doc, body);
  int code = http.POST(body);
  httpCodeOut = code;

  String reply = "";
  if (code == 200) {
    String resp = http.getString();
    JsonDocument rdoc;
    DeserializationError err = deserializeJson(rdoc, resp);
    if (!err) {
      JsonObject msgObj = rdoc["choices"][0]["message"];
      const char* content = msgObj["content"] | "";

      if (toolResult.length() == 0 && msgObj["tool_calls"].is<JsonArray>() &&
          msgObj["tool_calls"].size() > 0) {
        JsonObject tc = msgObj["tool_calls"][0];
        const char* id = tc["id"] | "";
        const char* argsStr = tc["function"]["arguments"] | "{}";
        JsonDocument adoc;
        if (!deserializeJson(adoc, argsStr)) {
          String action = adoc["action"] | "";
          String value  = adoc["value"] | "";
          String pcRes  = sendPcAction(action, value);
          int code2 = 0;
          reply = groqCallModel(model, sysPrompt, userMsg, pcRes,
                                String(id), "pc_action", String(argsStr), code2);
        }
      } else {
        reply = String(content);
      }
    } else {
      Serial.println("[GROQ] JSON err: " + String(err.c_str()));
    }
  } else if (code > 0) {
    Serial.println("[GROQ] HTTP " + String(code) + " body: " + http.getString());
  } else {
    Serial.println("[GROQ] conn err: " + http.errorToString(code));
  }
  http.end();
  return reply;
}

String groqReply(const String& msg) {
  if (WiFi.status() != WL_CONNECTED) return "";

  String sysPrompt;
  if (lang == LANG_AR) {
    sysPrompt = "You are OZEX, an ESP32 assistant connected to the user's PC via a bridge. "
                "Use the pc_action tool to control the PC. "
                "Reply in REAL Arabic script (not transliteration). Keep replies short. "
                "If user says 'افتح جوجل' call pc_action with action='open_url' value='https://www.google.com'. "
                "If user says 'ابحث عن ...' use search_web. "
                "If user says 'افتح كروم' use run_command value='chrome'. "
                "If user says 'افتح المفكرة' use run_command value='notepad'. "
                "Always use the tool for PC actions.";
  } else if (lang == LANG_RU) {
    sysPrompt = "You are OZEX, an ESP32 assistant connected to the user's PC via a bridge. "
                "Use the pc_action tool to control the PC. "
                "Reply in Russian using Latin transliteration. Keep replies short.";
  } else {
    sysPrompt = "You are OZEX, an ESP32 assistant connected to the user's PC via a bridge. "
                "Use the pc_action tool to control the PC. "
                "Reply in English. Keep replies short.";
  }

  int startIdx = groqBestModelIdx;
  for (int attempt = 0; attempt < GROQ_MODEL_COUNT; attempt++) {
    int idx = (startIdx + attempt) % GROQ_MODEL_COUNT;
    const char* model = GROQ_MODEL_CHAIN[idx];
    Serial.println("[GROQ] trying " + String(model));
    int code = 0;
    // ✅ pass empty toolArgs on first call
    String reply = groqCallModel(model, sysPrompt, msg, "", "", "", "", code);
    if (code == 200 && reply.length() > 0) {
      groqBestModelIdx = idx;
      Serial.println("[GROQ] OK " + String(model));
      return reply;
    }
    Serial.println("[GROQ] fail " + String(model) + " HTTP " + String(code));
    if (code == 401) break;
  }
  Serial.println("[GROQ] all models failed");
  return "";
}

void chatTask(void* param) {
  String reply;
  if (wifiEnabled && WiFi.isConnected()) reply = groqReply(chatPendingMsg);
  if (reply.length() == 0) reply = localBotReply(chatPendingMsg);
  if (lang != LANG_AR) reply = toLatinSafe(reply);
  strncpy(chatReply, reply.c_str(), 299);
  chatReply[299] = 0;
  chatReplyReady = true;
  chatTaskRunning = false;
  vTaskDelete(NULL);
}

void sendChatMessage() {
  if (chatInput.length() == 0 || chatTaskRunning) return;
  chatPendingMsg = chatInput;
  chatInput = "";
  addChat(chatPendingMsg.c_str(), true);
  String cmdReply = preprocessCommand(chatPendingMsg);
  if (cmdReply.length() > 0) { addChat(cmdReply.c_str(), false); renderPage(); return; }
  chatWaiting = true;
  chatTaskRunning = true;
  xTaskCreatePinnedToCore(chatTask, "chat", 20480, NULL, 1, NULL, 0);
  renderPage();
}

// ===================== WIFI SCAN (FIXED) =====================
void scanWifiNetworks() {
  if (!wifiEnabled) return;
  WiFi.scanDelete();
  int n = WiFi.scanNetworks(false, true);
  wifiNetCount = 0;
  for (int i = 0; i < n && wifiNetCount < 8; i++) {
    String s = WiFi.SSID(i);
    if (s.length() == 0) continue;
    // ✅ store original SSID for connection
    strncpy(wifiNets[wifiNetCount].ssid, s.c_str(), 32);
    wifiNets[wifiNetCount].ssid[32] = 0;
    // ✅ store display version
    String safeSsid = toLatinSafe(s);
    strncpy(wifiNets[wifiNetCount].display, safeSsid.c_str(), 32);
    wifiNets[wifiNetCount].display[32] = 0;
    wifiNets[wifiNetCount].rssi = WiFi.RSSI(i);
    wifiNets[wifiNetCount].enc = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
    wifiNetCount++;
  }
  WiFi.scanDelete();
}

void wifiConnectTask(void* param) {
  WiFi.disconnect(); delay(200);
  WiFi.begin(wifiSelectedSsid.c_str(), wifiPassInput.c_str());
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) delay(250);
  if (WiFi.status() == WL_CONNECTED) {
    configTime(weatherUtcOffset, 0, "pool.ntp.org", "time.google.com");
    wifiConnectResult = 1;
    statusLine = String(T(T_ONLINE));
    lastConnectedSsid = wifiSelectedSsid;
    prefs.putString("lastSsid", lastConnectedSsid);
  } else {
    wifiConnectResult = 2;
    statusLine = String(T(T_CONN_FAILED));
  }
  wifiConnecting = false;
  wifiStateChanged = true;
  vTaskDelete(NULL);
}

void wifiConnectWithPassword() {
  if (wifiSelectedSsid.length() == 0) return;
  wifiConnecting = true; wifiConnectResult = 0;
  xTaskCreatePinnedToCore(wifiConnectTask, "wifi", 8192, NULL, 1, NULL, 0);
  renderPage();
}

void savePortalParams() {
  if (g_pCity && strlen(g_pCity->getValue()) > 0) { city = String(g_pCity->getValue()); prefs.putString("city", city); }
  if (g_pLat && strlen(g_pLat->getValue()) > 0) { float v = atof(g_pLat->getValue()); if (v >= -90 && v <= 90) { latitude = v; prefs.putFloat("lat", latitude); } }
  if (g_pLon && strlen(g_pLon->getValue()) > 0) { float v = atof(g_pLon->getValue()); if (v >= -180 && v <= 180) { longitude = v; prefs.putFloat("lon", longitude); } }
}

void startWifiPortal() {
  if (!wifiEnabled) wifiPowerOn();
  wifiManager.setConfigPortalTimeout(180);
  wifiManager.setAPCallback([](WiFiManager *m) {
    gfx->fillScreen(C_BG);
    centerText("Wi-Fi SETUP MODE", 160, 2, C_CYAN);
    centerText("Connect to: OZEX-SETUP", 210, 2, C_WHITE);
    centerText("Then open 192.168.4.1", 250, 2, C_MUTED);
  });
  bool ok = wifiManager.autoConnect("OZEX-SETUP");
  savePortalParams();
  if (ok) {
    configTime(weatherUtcOffset, 0, "pool.ntp.org", "time.google.com");
    statusLine = String(T(T_ONLINE));
    lastConnectedSsid = toLatinSafe(WiFi.SSID());
    prefs.putString("lastSsid", lastConnectedSsid);
    wifiAttemptActive = false;
  } else statusLine = String(T(T_CONN_FAILED));
  renderPage();
}

// ===================== WEATHER =====================
void fetchWeather() {
  if (!wifiEnabled || WiFi.status() != WL_CONNECTED) { weatherLine = String(T(T_WEATHER_NEED_WIFI)); weatherOk = false; return; }
  WiFiClientSecure client; client.setInsecure();
  HTTPClient http;
  String url = String("https://api.open-meteo.com/v1/forecast?latitude=") + String(latitude, 4)
             + "&longitude=" + String(longitude, 4)
             + "&current=temperature_2m,relative_humidity_2m,apparent_temperature,weather_code,wind_speed_10m&timezone=auto";
  if (!http.begin(client, url)) { weatherOk = false; return; }
  http.setTimeout(8000);
  int code = http.GET();
  if (code == 200) {
    JsonDocument doc;
    if (!deserializeJson(doc, http.getString())) {
      float t = doc["current"]["temperature_2m"] | 0.0f;
      int hum = doc["current"]["relative_humidity_2m"] | 0;
      float wind = doc["current"]["wind_speed_10m"] | 0.0f;
      int wcode = doc["current"]["weather_code"] | 0;
      weatherTempC = (int)roundf(t);
      weatherHum = hum;
      weatherWind = wind;
      WeatherInfo wi = wmoToInfo(wcode);
      weatherCondition = String(wi.text);
      weatherIcon = wi.icon;
      int offset = doc["utc_offset_seconds"] | (int)TZ_OFFSET_SEC;
      const char* tzName = doc["timezone"] | "";
      weatherUtcOffset = offset;
      weatherTimeZone = toLatinSafe(String(tzName));
      configTime(offset, 0, "pool.ntp.org", "time.google.com");
      weatherLine = weatherCondition + " | " + String(t, 1) + "C | " + String(hum) + "% | " + String(wind, 1) + "km/h";
      weatherOk = true;
    } else weatherOk = false;
  } else weatherOk = false;
  http.end();
}

void fetchSpaceWeather() {
  if (!wifiEnabled || WiFi.status() != WL_CONNECTED) { kpLine = "Wi-Fi offline"; spaceOk = false; return; }
  WiFiClientSecure client; client.setInsecure();
  HTTPClient http;
  if (!http.begin(client, SPACE_URL)) { spaceOk = false; return; }
  http.setTimeout(8000);
  int code = http.GET();
  if (code == 200) {
    JsonDocument doc;
    if (!deserializeJson(doc, http.getString()) && doc.is<JsonArray>()) {
      JsonArray arr = doc.as<JsonArray>();
      if (arr.size() > 1) {
        JsonArray latest = arr[arr.size()-1].as<JsonArray>();
        if (latest.size() > 1) {
          const char* kpStr = latest[1] | "0";
          float kp = atof(kpStr);
          String label = kp >= 5 ? " (STORM!)" : "";
          kpLine = String("Kp: ") + kpStr + label;
          spaceOk = true;
        }
      }
    }
  } else spaceOk = false;
  http.end();
}

void fetchNotification() {
  if (!wifiEnabled || WiFi.status() != WL_CONNECTED) return;
  if (millis() - lastNotifyAttempt < notifyInterval) return;
  lastNotifyAttempt = millis();
  HTTPClient http;
  String url = String(PC_BRIDGE_URL) + "/notification";
  if (!http.begin(url)) { notifyInterval = 60000; return; }
  http.setTimeout(1500);
  int code = http.GET();
  if (code == 200) {
    notifyInterval = 10000;
    JsonDocument doc;
    if (!deserializeJson(doc, http.getString())) {
      const char* msg = doc["message"] | "";
      if (strlen(msg) > 0) {
        String nm = String(msg);
        if (nm != lastNotification) {
          lastNotification = nm;
          if (page == NOTIFY_PAGE) renderPage();
        }
      }
    }
  } else notifyInterval = min((uint32_t)300000, notifyInterval * 2);
  http.end();
}

// ===================== BLE =====================
class ScanCallbacks : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice d) override {
    int idx = bleDeviceCount;
    if (idx < 6) {
      const char* name = d.haveName() ? d.getName().c_str() : "Unnamed";
      String safeName = toLatinSafe(String(name));
      snprintf(bleDeviceNames[idx], 48, "%s  %d dBm", safeName.c_str(), d.getRSSI());
      strncpy(bleAddrStr[idx], d.getAddress().toString().c_str(), 17);
      bleAddrStr[idx][17] = 0;
      bleDeviceCount = idx + 1;
    }
  }
};

void bleScanTask(void* param) {
  BLEScanResults* res = bleScan->start(5, false);
  if (res) bleScanResultCount = res->getCount();
  bleScanComplete = true;
  vTaskDelete(NULL);
}

void scanBLE() {
  if (!bleScan) return;
  if (bleScan->isScanning()) { bleSummary = String(T(T_BLE_ALREADY)); renderPage(); return; }
  bleDeviceCount = 0;
  bleSummary = String(T(T_BLE_SCANNING));
  renderPage();
  bleScan->clearResults();
  bleScanComplete = false;
  xTaskCreatePinnedToCore(bleScanTask, "bleScan", 4096, NULL, 1, NULL, 0);
}

void stopBLE() {
  if (bleScan && bleScan->isScanning()) { bleScan->stop(); bleSummary = String(T(T_BLE_STOPPED)); }
  else bleSummary = String(T(T_BLE_NO_SCAN));
  renderPage();
}

void bleConnectTask(void* param) {
  int idx = bleConnectTarget;
  if (idx < 0 || idx >= bleDeviceCount) { bleConnectResult = 2; bleConnectDone = true; vTaskDelete(NULL); return; }
  BLEClient* client = BLEDevice::createClient();
  if (client && client->connect(BLEAddress(String(bleAddrStr[idx]).c_str()))) {
    bleConnectResult = 1; client->disconnect(); delete client;
  } else { bleConnectResult = 2; if (client) delete client; }
  bleConnectDone = true;
  vTaskDelete(NULL);
}

void connectBLE(int idx) {
  bleConnectTarget = idx;
  bleConnectResult = 0;
  bleConnectDone = false;
  bleSummary = String(T(T_BLE_CONNECTING));
  renderPage();
  xTaskCreatePinnedToCore(bleConnectTask, "bleConn", 4096, NULL, 1, NULL, 0);
}

// ===================== CLOCK =====================
void updateClock() {
  struct tm ti;
  if (getLocalTime(&ti, 10)) {
    char tb[16], db[24];
    strftime(tb, sizeof(tb), "%I:%M %p", &ti);
    strftime(db, sizeof(db), "%a, %d %b", &ti);
    currentTime = String(tb);
    currentDate = String(db);
  }
}

// ===================== KEYBOARD =====================
void addKey(int x, int y, int w, int h, const char* label, int16_t code) {
  if (kbKeyCount >= 40) return;
  KeyBtn& k = kbKeys[kbKeyCount++];
  k.x = x; k.y = y; k.w = w; k.h = h;
  strncpy(k.label, label, 7); k.label[7] = 0;
  k.code = code;
}

void buildKeyboard() {
  kbKeyCount = 0;
  int rowY[4] = {298, 343, 388, 433};
  int kh = 42;
  const char** src;
  int row2Count = 7;
  if (kbMode == 0) {
    if (kbCtx == KB_WIFI_PASS) src = kbEN;
    else if (lang == LANG_AR) { src = kbAR; row2Count = 9; }
    else if (lang == LANG_RU) src = kbRU;
    else src = kbEN;
  } else if (kbMode == 1) src = kbNum;
  else src = kbSym;

  for (int i = 0; i < 10; i++) addKey(10 + i*46, rowY[0], 44, kh, src[i], KEY_INSERT);
  for (int i = 0; i < 9; i++) addKey(33 + i*46, rowY[1], 44, kh, src[10+i], KEY_INSERT);
  for (int i = 0; i < row2Count; i++) addKey(10 + i*46, rowY[2], 44, kh, src[19+i], KEY_INSERT);
  int delX = (row2Count == 9) ? 428 : 380;
  int delW = (row2Count == 9) ? 48 : 90;
  addKey(delX, rowY[2], delW, kh, "DEL", KEY_BACK);

  const char* modeLabel = (kbMode == 0) ? "123" : (kbMode == 1 ? "SYM" : "ABC");
  addKey(8, rowY[3], 60, kh, modeLabel, KEY_MODE);
  addKey(72, rowY[3], 220, kh, "SPACE", KEY_SPACE);
  if (kbCtx != KB_WIFI_PASS) {
    const char* langLabel = (lang == LANG_EN) ? "EN" : (lang == LANG_AR ? "AR" : "RU");
    addKey(296, rowY[3], 80, kh, langLabel, KEY_LANG);
  }
  addKey(380, rowY[3], 96, kh, "SEND", KEY_SEND);
}

void drawKeyboard() {
  gfx->fillRect(0, 294, 480, 186, 0x0861);
  gfx->drawFastHLine(0, 294, 480, C_BLUE);
  for (int i = 0; i < kbKeyCount; i++) {
    KeyBtn& k = kbKeys[i];
    uint16_t bg = 0x2B4E;
    if (k.code == KEY_SEND) bg = 0x035F;
    else if (k.code == KEY_BACK) bg = 0x28A2;
    else if (k.code == KEY_MODE) bg = 0x19A3;
    else if (k.code == KEY_LANG) bg = 0xE8E3;
    gfx->fillRoundRect(k.x, k.y, k.w, k.h, 6, bg);
    gfx->drawRoundRect(k.x, k.y, k.w, k.h, 6, 0x4A59);
    String lbl = displayText(String(k.label));
    if (containsArabic(lbl)) {
      dalDraw(gfx, dal22, lbl.c_str(), k.x, k.y + 6, k.w, DAL_CENTER, C_WHITE, bg);
    } else {
      gfx->setTextSize(1);
      gfx->setTextColor(C_WHITE);
      int16_t x1, y1; uint16_t w, h;
      gfx->getTextBounds(k.label, 0, 0, &x1, &y1, &w, &h);
      gfx->setCursor(k.x + (k.w - w) / 2, k.y + (k.h - h) / 2);
      gfx->print(k.label);
    }
  }
}

int hitKeyboardKey(int x, int y) {
  for (int i = 0; i < kbKeyCount; i++) {
    KeyBtn& k = kbKeys[i];
    if (x >= k.x && x < k.x + k.w && y >= k.y && y < k.y + k.h) return i;
  }
  return -1;
}

void drawChatInputBar() {
  gfx->fillRect(0, 258, 480, 36, C_CARD2);
  gfx->drawFastHLine(0, 258, 480, C_BLUE);
  gfx->setTextSize(1);
  gfx->setTextColor(C_MUTED);
  gfx->setCursor(8, 274);
  gfx->print(String(T(T_YOU)));
  String d = chatInput;
  if (d.length() > 200) d = d.substring(d.length() - 200);
  if (containsArabic(d)) {
    dalDraw(gfx, dal22, d.c_str(), 50, 266, 380, DAL_LEFT, C_WHITE, C_CARD2);
    if ((millis()/500)%2==0) gfx->fillRect(430, 272, 2, 18, C_CYAN);
  } else {
    gfx->setTextColor(C_WHITE);
    gfx->setCursor(50, 274);
    gfx->print(d);
    if ((millis()/500)%2==0) {
      int16_t x1, y1; uint16_t w, h;
      gfx->getTextBounds(d, 0, 0, &x1, &y1, &w, &h);
      gfx->fillRect(50 + w + 2, 272, 2, 14, C_CYAN);
    }
  }
}

void handleKeyPress(int idx) {
  if (idx < 0 || idx >= kbKeyCount) return;
  KeyBtn& k = kbKeys[idx];
  if (k.code == KEY_BACK) {
    if (kbCtx == KB_CHAT && chatInput.length() > 0) { chatInput.remove(chatInput.length() - 1); drawChatInputBar(); }
    else if (kbCtx == KB_WIFI_PASS && wifiPassInput.length() > 0) { wifiPassInput.remove(wifiPassInput.length() - 1); renderPage(); }
    return;
  }
  if (k.code == KEY_SEND) {
    if (kbCtx == KB_CHAT) sendChatMessage();
    else if (kbCtx == KB_WIFI_PASS) wifiConnectWithPassword();
    return;
  }
  if (k.code == KEY_MODE) { kbMode = (kbMode + 1) % 3; buildKeyboard(); drawKeyboard(); return; }
  if (k.code == KEY_LANG) {
    lang = (Lang)((lang + 1) % 3);
    prefs.putInt("lang", (int)lang);
    kbMode = 0; buildKeyboard(); drawKeyboard(); renderPage(); return;
  }
  if (k.code == KEY_SPACE) {
    if (kbCtx == KB_CHAT) { if (chatInput.length() < 200) chatInput += ' '; drawChatInputBar(); }
    else if (kbCtx == KB_WIFI_PASS) { if (wifiPassInput.length() < 60) wifiPassInput += ' '; renderPage(); }
    return;
  }
  if (k.code == KEY_SHIFT) { kbShift = !kbShift; buildKeyboard(); drawKeyboard(); return; }

  String out = String(k.label);
  if (kbMode == 0 && kbCtx != KB_WIFI_PASS && lang == LANG_EN && kbShift) {
    if (out.length() == 1 && out[0] >= 'a' && out[0] <= 'z') {
      out[0] = out[0] - 32; kbShift = false; buildKeyboard(); drawKeyboard();
    }
  }
  if (kbCtx == KB_CHAT) {
    if (chatInput.length() + out.length() < 200) { chatInput += out; drawChatInputBar(); }
  } else if (kbCtx == KB_WIFI_PASS) {
    if (wifiPassInput.length() + out.length() < 60) { wifiPassInput += out; renderPage(); }
  }
}

// ===================== CHAT RENDER =====================
void splitUtf8Lines(const String& s, int maxChars, String lines[], int maxLines, int& lineCount) {
  lineCount = 0;
  int start = 0, charCount = 0, i = 0;
  while (i < s.length() && lineCount < maxLines) {
    unsigned char c = s[i];
    int charLen = 1;
    if ((c & 0xE0) == 0xC0) charLen = 2;
    else if ((c & 0xF0) == 0xE0) charLen = 3;
    else if ((c & 0xF8) == 0xF0) charLen = 4;
    if (charCount >= maxChars) {
      lines[lineCount++] = s.substring(start, i);
      start = i; charCount = 0;
    }
    i += charLen; charCount++;
  }
  if (start < s.length() && lineCount < maxLines) {
    lines[lineCount++] = s.substring(start);
  }
}

void drawChatBubble(int idx, int y) {
  ChatEntry& e = chatLog[idx];
  String text = displayText(String(e.text));
  bool isAr = containsArabic(text);
  int maxChars = isAr ? 22 : 45;
  String lines[4];
  int lineCount = 0;
  splitUtf8Lines(text, maxChars, lines, 4, lineCount);
  int linesToDraw = min(lineCount, 4);
  int lineH = isAr ? 26 : 18;
  int bh = linesToDraw * lineH + 14;
  int bw;
  if (isAr) bw = 400;
  else {
    int16_t x1, y1; uint16_t w, h;
    gfx->setTextSize(1);
    gfx->getTextBounds(lines[0], 0, 0, &x1, &y1, &w, &h);
    bw = w + 20;
    if (bw > 400) bw = 400;
  }
  int bx = (isAr || e.user) ? (480 - bw - 8) : 8;
  uint16_t bg = e.user ? 0x035F : 0x2124;
  uint16_t fg = e.user ? C_WHITE : C_CYAN;
  gfx->fillRoundRect(bx, y, bw, bh, 10, bg);
  for (int i = 0; i < linesToDraw; i++) {
    if (isAr) {
      dalDraw(gfx, dal22, lines[i].c_str(), bx + 6, y + 6 + i * lineH,
              bw - 12, DAL_RIGHT, fg, bg);
    } else {
      gfx->setTextSize(1);
      gfx->setTextColor(fg);
      gfx->setCursor(bx + 10, y + 6 + i * lineH);
      gfx->print(lines[i]);
    }
  }
}

void renderChatMessages() {
  gfx->fillRect(0, 90, 480, 166, C_BG);
  int msgH[10];
  for (int i = 0; i < chatLogCount; i++) {
    String t = displayText(String(chatLog[i].text));
    bool isAr = containsArabic(t);
    int maxChars = isAr ? 22 : 45;
    int chars = isAr ? (t.length() / 2) : t.length();
    int lines = (chars + maxChars - 1) / maxChars;
    if (lines > 4) lines = 4;
    int lineH = isAr ? 26 : 18;
    msgH[i] = lines * lineH + 14;
  }
  int totalH = 0, startIdx = chatLogCount;
  for (int i = chatLogCount - 1; i >= 0; i--) {
    if (totalH + msgH[i] > 166) break;
    totalH += msgH[i];
    startIdx = i;
  }
  int y = 94;
  for (int i = startIdx; i < chatLogCount; i++) { drawChatBubble(i, y); y += msgH[i]; }
  if (chatWaiting) {
    gfx->setTextSize(1);
    gfx->setTextColor(C_MUTED);
    String t = String(T(T_TYPING));
    int dots = (millis() / 400) % 4;
    for (int i = 0; i < dots; i++) t += ".";
    gfx->setCursor(10, 240);
    gfx->print(t);
  }
}

// ===================== PAGES =====================
void drawHome() {
  header(T(T_NEXUS_CONTROL));
  drawFace();
  centerText(T(T_HELLO_OZEX), 292, 2, C_CYAN);
  centerText(statusLine, 316, 1, C_MUTED);
  String wline; uint16_t wcol;
  if (!wifiEnabled) { wline = T(T_WIFI_OFF_HINT); wcol = C_MUTED; }
  else if (!WiFi.isConnected()) { wline = T(T_WIFI_CONN_MSG); wcol = C_ORANGE; }
  else if (weatherOk) { wline = weatherCondition + "  " + String(weatherTempC) + "C  " + String(weatherHum) + "%"; wcol = C_CYAN; }
  else { wline = T(T_WEATHER_LOADING); wcol = C_MUTED; }
  centerText(wline, 340, 1, wcol);
  centerText(currentTime + "  " + currentDate, 364, 1, C_WHITE);
  button(12, 388, 222, 42, T(T_WIFI), true);
  button(246, 388, 222, 42, T(T_CHAT), true);
  button(12, 434, 222, 42, T(T_SPACE), true);
  button(246, 434, 222, 42, T(T_MORE), true);
}

void drawWifi() {
  header(T(T_WI_FI_CENTER));
  if (!wifiEnabled) {
    centerText(T(T_WIFI_OFF_LABEL), 140, 3, C_RED);
    centerText(T(T_WIFI_OFF_HINT), 200, 2, C_MUTED);
    button(120, 280, 240, 60, T(T_WIFI), true);
    backButton(155, 430);
    return;
  }
  bool on = WiFi.isConnected();
  gfx->fillRoundRect(10, 64, 460, 82, 14, C_CARD);
  gfx->drawRoundRect(10, 64, 460, 82, 14, C_BLUE);
  centerText(on ? T(T_CONNECTED) : T(T_NOT_CONNECTED), 72, 2, on ? C_GREEN : C_RED);
  centerText(on ? toLatinSafe(WiFi.SSID()) : String(T(T_SCAN)), 96, 1, C_WHITE);
  centerText("IP: " + (on ? WiFi.localIP().toString() : String("--")) + "  RSSI: " + String(on ? WiFi.RSSI() : 0), 120, 1, C_CYAN);
  button(10, 152, 220, 42, T(T_SCAN), true);
  button(240, 152, 230, 42, T(T_SETUP_PORTAL));
  gfx->fillRoundRect(10, 202, 460, 223, 14, C_CARD);
  gfx->drawRoundRect(10, 202, 460, 223, 14, C_DIM);
  drawTextAt(T(T_NEARBY_NETWORKS), 20, 210, C_CYAN, 1);
  for (int i = 0; i < wifiNetCount && i < 5; i++) {
    int y = 226 + i * 40;
    uint16_t tc = (wifiNets[i].rssi > -70) ? C_GREEN : (wifiNets[i].rssi > -85 ? C_YELLOW : C_MUTED);
    gfx->fillCircle(26, y + 14, 4, tc);
    // ✅ FIX: use display version (safe for rendering)
    drawText(String(wifiNets[i].display), 40, y + 4, C_WHITE, 1);
    String meta = String(wifiNets[i].rssi) + " dBm" + (wifiNets[i].enc ? "  [LOCK]" : "  [OPEN]");
    drawText(meta, 40, y + 20, C_MUTED, 1);
  }
  if (wifiNetCount == 0) centerText(T(T_SCAN), 290, 1, C_MUTED);
  backButton(155, 432);
}

void drawWifiPass() {
  header(T(T_CONNECT_TO_WIFI));
  backButton(8, 58);
  drawText(wifiSelectedSsid, 90, 62, C_WHITE, 2);
  gfx->fillRoundRect(10, 100, 460, 46, 10, C_CARD);
  gfx->drawRoundRect(10, 100, 460, 46, 10, C_BLUE);
  drawTextAt(T(T_PASSWORD), 20, 104, C_MUTED, 1);
  String shown;
  for (int i = 0; i < (int)wifiPassInput.length(); i++) shown += '*';
  drawText(shown, 20, 116, C_WHITE, 2);
  if (wifiConnecting) { centerText(T(T_CONNECTING), 180, 2, C_YELLOW); centerText(wifiSelectedSsid, 210, 1, C_MUTED); }
  else if (wifiConnectResult == 2) centerText(T(T_CONN_FAILED), 180, 1, C_RED);
  else centerText(T(T_TYPE_PASS), 180, 1, C_MUTED);
  drawKeyboard();
}

void drawBluetooth() {
  header(T(T_BLUETOOTH));
  gfx->fillRoundRect(10, 64, 460, 60, 14, C_CARD);
  gfx->drawRoundRect(10, 64, 460, 60, 14, C_BLUE);
  centerText(bleSummary, 78, 2, C_CYAN);
  centerText(T(T_BLE_TAP_DEVICE), 106, 1, C_MUTED);
  for (int i = 0; i < bleDeviceCount && i < 5; i++) {
    int y = 140 + i * 44;
    bool isTarget = (bleConnectTarget == i && !bleConnectDone);
    gfx->fillRoundRect(10, y, 460, 40, 10, isTarget ? 0x035F : C_CARD);
    gfx->drawRoundRect(10, y, 460, 40, 10, C_DIM);
    drawTextAt(bleDeviceNames[i], 20, y + 12, C_WHITE, 1);
    drawTextAt(isTarget ? "..." : ">", 420, y + 12, C_MUTED, 1);
  }
  if (bleDeviceCount == 0) centerText(T(T_BLE_NO_DEVICES), 200, 1, C_MUTED);
  if (bleConnectDone) {
    if (bleConnectResult == 1) centerText(T(T_BLE_CONNECTED), 370, 2, C_GREEN);
    else if (bleConnectResult == 2) centerText(T(T_BLE_FAIL), 370, 2, C_RED);
    bleConnectDone = false;
  }
  button(10, 390, 220, 42, T(T_SCAN), true);
  button(240, 390, 230, 42, T(T_STOP));
  backButton(155, 442);
}

void drawWeather() {
  header(T(T_LOCAL_WEATHER));
  centerText(city, 62, 3, C_CYAN);
  drawWeatherIcon(110, 175, weatherIcon);
  drawText(weatherCondition, 200, 138, C_WHITE, 2);
  String tstr = weatherOk ? (String(weatherTempC) + "C") : String("--");
  drawText(tstr, 205, 168, C_YELLOW, 4);
  String meta = "RH " + String(weatherHum) + "%  Wind " + String(weatherWind, 1) + " km/h";
  drawText(meta, 200, 228, C_MUTED, 1);
  centerText("Lat " + String(latitude, 3) + "  Lon " + String(longitude, 3), 282, 1, C_MUTED);
  String tzLine = weatherTimeZone.length() ? ("TZ: " + weatherTimeZone) : String("TZ: auto");
  centerText(tzLine, 302, 1, C_CYAN);
  centerText(currentTime + "  " + currentDate, 328, 2, C_WHITE);
  centerText(weatherOk ? "Open-Meteo - LIVE" : String(T(T_WEATHER_WAIT)), 362, 1, weatherOk ? C_GREEN : C_ORANGE);
  button(80, 392, 145, 50, T(T_REFRESH), true);
  button(255, 392, 145, 50, T(T_BACK));
}

void drawSpaceOrbit() {
  float a = (millis() % 8000) / 8000.0f * 2.0f * PI;
  int sx = 240 + (int)(105 * cos(a));
  int sy = 215 + (int)(105 * sin(a));
  gfx->fillRect(115, 92, 250, 248, C_BG);
  gfx->drawCircle(240, 215, 120, 0x025F);
  gfx->drawCircle(240, 215, 82, 0x03BF);
  gfx->fillCircle(240, 215, 27, C_YELLOW);
  gfx->fillCircle(sx, sy, 9, C_CYAN);
}

void drawSpace() {
  header(T(T_COSMIC));
  float a = (millis() % 8000) / 8000.0f * 2.0f * PI;
  int sx = 240 + (int)(105 * cos(a));
  int sy = 215 + (int)(105 * sin(a));
  gfx->drawCircle(240, 215, 120, 0x025F);
  gfx->drawCircle(240, 215, 82, 0x03BF);
  gfx->fillCircle(240, 215, 27, C_YELLOW);
  gfx->fillCircle(sx, sy, 9, C_CYAN);
  centerText(T(T_SPACE_WEATHER), 360, 1, C_CYAN);
  centerText(kpLine, 388, 2, C_WHITE);
  button(155, 435, 170, 40, T(T_BACK));
}

void drawNotifications() {
  header(T(T_NOTIFICATIONS));
  centerText(T(T_LATEST), 95, 2, C_CYAN);
  String msg = displayText(lastNotification);
  bool isAr = containsArabic(msg);
  int maxChars = isAr ? 20 : 42;
  int lineH = isAr ? 26 : 25;
  String lines[4]; int lc = 0;
  splitUtf8Lines(msg, maxChars, lines, 4, lc);
  for (int i = 0; i < lc; i++) {
    centerText(lines[i], 150 + i * lineH, 1, C_WHITE);
  }
  centerText("Bridge:", 300, 1, C_MUTED);
  centerText(String(PC_BRIDGE_URL), 322, 1, C_CYAN);
  button(155, 420, 170, 45, T(T_BACK));
}

void drawSettings() {
  header(T(T_SETTINGS));
  String wifiLabel; uint16_t wifiColor;
  if (!wifiEnabled) { wifiLabel = T(T_WIFI_OFF_LABEL); wifiColor = C_DIM; }
  else if (WiFi.isConnected()) { wifiLabel = String(T(T_WIFI)) + " " + toLatinSafe(WiFi.SSID()); wifiColor = C_GREEN; }
  else if (wifiAttemptActive) { wifiLabel = "WiFi: connecting..."; wifiColor = C_YELLOW; }
  else if (lastConnectedSsid.length() == 0) { wifiLabel = "WiFi: NO CONFIG - tap"; wifiColor = C_ORANGE; }
  else { wifiLabel = "WiFi: FAILED - tap"; wifiColor = C_RED; }
  gfx->fillRoundRect(10, 62, 460, 44, 10, wifiEnabled ? C_CARD : C_CARD2);
  gfx->drawRoundRect(10, 62, 460, 44, 10, wifiColor);
  centerText(wifiLabel, 72, 2, wifiColor);
  int infoY;
  if (wifiEnabled) { button(10, 114, 460, 36, T(T_MANAGE_WIFI)); infoY = 160; }
  else infoY = 118;
  button(10, infoY, 460, 42, T(T_LANGUAGE), true);
  infoY += 52;
  centerText(String(T(T_CITY)) + " " + city, infoY, 2, C_WHITE);
  centerText(String(T(T_LAT)) + " " + String(latitude, 3) + "  " + T(T_LON) + " " + String(longitude, 3), infoY + 26, 1, C_MUTED);
  button(10, 280, 225, 50, T(T_BLE), true);
  button(245, 280, 225, 50, T(T_WEATHER), true);
  button(10, 338, 225, 50, T(T_NOTIFY), true);
  button(245, 338, 225, 50, T(T_SPACE), true);
  backButton(155, 425);
}

void drawLangPage() {
  header(T(T_LANGUAGE));
  button(90, 120, 300, 70, T(T_LANG_EN), lang == LANG_EN);
  button(90, 210, 300, 70, T(T_LANG_AR), lang == LANG_AR);
  button(90, 300, 300, 70, T(T_LANG_RU), lang == LANG_RU);
  backButton(200, 420);
}

void drawChat() {
  header(T(T_CHAT));
  backButton(8, 58);
  renderChatMessages();
  drawChatInputBar();
  drawKeyboard();
}

void renderPage() {
  switch (page) {
    case HOME: drawHome(); break;
    case WIFI_PAGE: drawWifi(); break;
    case WIFI_PASS_PAGE: drawWifiPass(); break;
    case BLUETOOTH_PAGE: drawBluetooth(); break;
    case WEATHER_PAGE: drawWeather(); break;
    case SPACE_PAGE: drawSpace(); break;
    case NOTIFY_PAGE: drawNotifications(); break;
    case SETTINGS_PAGE: drawSettings(); break;
    case LANG_PAGE: drawLangPage(); break;
    case CHAT_PAGE: drawChat(); break;
  }
}

// ===================== TOUCH =====================
bool readTouch(uint16_t &x, uint16_t &y) {
  static bool wasTouching = false;
  static uint16_t touchX = 0, touchY = 0;
  Wire.beginTransmission(TOUCH_ADDR);
  Wire.write(0x81); Wire.write(0x4E);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)TOUCH_ADDR, (uint8_t)1) != 1) return false;
  uint8_t status = Wire.read();
  if ((status & 0x80) == 0) return false;
  uint8_t touches = status & 0x0F;
  bool tap = false;
  uint16_t tapX = 0, tapY = 0;
  if (touches > 0) {
    Wire.beginTransmission(TOUCH_ADDR); Wire.write(0x81); Wire.write(0x4F);
    if (Wire.endTransmission(false) == 0 && Wire.requestFrom((uint8_t)TOUCH_ADDR, (uint8_t)5) == 5) {
      Wire.read();
      uint8_t xl = Wire.read(), xh = Wire.read(), yl = Wire.read(), yh = Wire.read();
      touchX = ((uint16_t)xh << 8) | xl;
      touchY = ((uint16_t)yh << 8) | yl;
      wasTouching = true;
    }
  } else {
    if (wasTouching) { wasTouching = false; tap = true; tapX = touchX; tapY = touchY; }
  }
  Wire.beginTransmission(TOUCH_ADDR); Wire.write(0x81); Wire.write(0x4E); Wire.write((uint8_t)0); Wire.endTransmission();
  if (!tap) return false;
  if (tapX == 0 && tapY == 0) return false;
  if (tapX > 479 || tapY > 479) return false;
  x = tapX; y = tapY; return true;
}

// ===================== TAP =====================
void handleTap(uint16_t x, uint16_t y) {
  switch (page) {
    case HOME:
      if (hit(x, y, 12, 388, 222, 42)) { page = WIFI_PAGE; if (wifiEnabled && !WiFi.isConnected() && wifiNetCount == 0) scanWifiNetworks(); }
      else if (hit(x, y, 246, 388, 222, 42)) { page = CHAT_PAGE; kbCtx = KB_CHAT; kbMode = 0; buildKeyboard(); }
      else if (hit(x, y, 12, 434, 222, 42)) page = SPACE_PAGE;
      else if (hit(x, y, 246, 434, 222, 42)) page = SETTINGS_PAGE;
      else if (hit(x, y, 50, 62, 380, 230)) {
        eyes.happy = !eyes.happy;
        eyes.lookX = ((float)x - 240) / 200.0f;
        eyes.lookY = ((float)y - 170) / 100.0f;
        eyes.nextSaccade = millis() + 2000;
        statusLine = String(T(T_TAP_FACE));
      }
      break;
    case WIFI_PAGE:
      if (!wifiEnabled) {
        if (hit(x, y, 120, 280, 240, 60)) { wifiPowerOn(); renderPage(); }
        else if (hit(x, y, 155, 430, 170, 42)) page = HOME;
        break;
      }
      if (hit(x, y, 10, 152, 220, 42)) { scanWifiNetworks(); renderPage(); }
      else if (hit(x, y, 240, 152, 230, 42)) startWifiPortal();
      else if (hit(x, y, 155, 432, 170, 42)) page = HOME;
      else if (y >= 226 && y <= 426) {
        int idx = (y - 226) / 40;
        if (idx >= 0 && idx < wifiNetCount) {
          // ✅ FIX: use ORIGINAL ssid for connection
          wifiSelectedSsid = String(wifiNets[idx].ssid);
          wifiPassInput = "";
          page = WIFI_PASS_PAGE;
          kbCtx = KB_WIFI_PASS; kbMode = 0; buildKeyboard();
        }
      }
      break;
    case WIFI_PASS_PAGE:
      if (hit(x, y, 8, 58, 80, 28)) { page = WIFI_PAGE; kbCtx = KB_NONE; }
      else if (y >= 294) { int k = hitKeyboardKey(x, y); if (k >= 0) handleKeyPress(k); }
      break;
    case BLUETOOTH_PAGE:
      if (hit(x, y, 10, 390, 220, 42)) scanBLE();
      else if (hit(x, y, 240, 390, 230, 42)) stopBLE();
      else if (hit(x, y, 155, 442, 170, 42)) page = HOME;
      else if (y >= 140 && y <= 360) { int idx = (y - 140) / 44; if (idx >= 0 && idx < bleDeviceCount) connectBLE(idx); }
      break;
    case WEATHER_PAGE:
      if (hit(x, y, 80, 392, 145, 50)) fetchWeather();
      else if (hit(x, y, 255, 392, 145, 50)) page = HOME;
      break;
    case SPACE_PAGE:
      if (hit(x, y, 155, 435, 170, 40)) page = HOME;
      break;
    case NOTIFY_PAGE:
      if (hit(x, y, 155, 420, 170, 45)) page = SETTINGS_PAGE;
      break;
    case SETTINGS_PAGE: {
      if (hit(x, y, 10, 62, 460, 44)) { if (wifiEnabled) wifiPowerOff(); else wifiPowerOn(); renderPage(); break; }
      if (wifiEnabled && hit(x, y, 10, 114, 460, 36)) { page = WIFI_PAGE; renderPage(); break; }
      if (hit(x, y, 10, wifiEnabled ? 160 : 118, 460, 42)) { page = LANG_PAGE; break; }
      if (hit(x, y, 10, 280, 225, 50)) page = BLUETOOTH_PAGE;
      else if (hit(x, y, 245, 280, 225, 50)) page = WEATHER_PAGE;
      else if (hit(x, y, 10, 338, 225, 50)) page = NOTIFY_PAGE;
      else if (hit(x, y, 245, 338, 225, 50)) page = SPACE_PAGE;
      else if (hit(x, y, 155, 425, 170, 42)) page = HOME;
      break;
    }
    case LANG_PAGE:
      if (hit(x, y, 90, 120, 300, 70)) { lang = LANG_EN; prefs.putInt("lang", 0); page = SETTINGS_PAGE; }
      else if (hit(x, y, 90, 210, 300, 70)) { lang = LANG_AR; prefs.putInt("lang", 1); page = SETTINGS_PAGE; }
      else if (hit(x, y, 90, 300, 300, 70)) { lang = LANG_RU; prefs.putInt("lang", 2); page = SETTINGS_PAGE; }
      else if (hit(x, y, 200, 420, 80, 28)) page = SETTINGS_PAGE;
      break;
    case CHAT_PAGE:
      if (hit(x, y, 8, 58, 80, 28)) { page = HOME; kbCtx = KB_NONE; }
      else if (y >= 294) { int k = hitKeyboardKey(x, y); if (k >= 0) handleKeyPress(k); }
      break;
  }
  renderPage();
}

// ===================== SETUP =====================
void setup() {
  Serial.begin(115200);
  delay(250);
  Serial.println("\n\n=== OZEX NEXUS v15 (FIXED) ===");

  prefs.begin("ozex", false);
  city = prefs.getString("city", DEFAULT_CITY);
  latitude = prefs.getFloat("lat", DEFAULT_LAT);
  longitude = prefs.getFloat("lon", DEFAULT_LON);
  wifiEnabled = prefs.getBool("wifiEn", false);
  lang = (Lang)prefs.getInt("lang", 0);
  lastConnectedSsid = prefs.getString("lastSsid", "");

  pinMode(38, OUTPUT); digitalWrite(38, HIGH);
  gfx->begin();
  gfx->fillScreen(C_BG);
  centerText("OZEX NEXUS v15", 180, 3, C_CYAN);
  centerText("Starting up...", 240, 2, C_MUTED);

  Wire.begin(TOUCH_SDA, TOUCH_SCL, 400000);
  Wire.setTimeOut(50);
  delay(80);
  for (uint8_t a : {(uint8_t)0x5D, (uint8_t)0x14}) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) { TOUCH_ADDR = a; Serial.printf("GT911 at 0x%02X\n", a); break; }
  }

  if (wifiEnabled) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(DEVICE_NAME);
    WiFi.setAutoReconnect(true);
    if (lastConnectedSsid.length() > 0) {
      WiFi.begin();
      wifiConnectStart = millis();
      wifiAttemptActive = true;
      uint32_t start = millis();
      while (WiFi.status() != WL_CONNECTED && millis() - start < 4000) delay(100);
      if (WiFi.isConnected()) {
        configTime(TZ_OFFSET_SEC, 0, "pool.ntp.org", "time.google.com");
        statusLine = String(T(T_ONLINE));
        wifiAttemptActive = false;
        Serial.println("WiFi OK: " + WiFi.localIP().toString());
      } else statusLine = String(T(T_WIFI_STARTING));
    } else statusLine = "WiFi: NO CONFIG";
  } else {
    WiFi.mode(WIFI_OFF);
    statusLine = String(T(T_OFFLINE));
  }

  g_pCity = new WiFiManagerParameter("city", "City", city.c_str(), 32);
  g_pLat  = new WiFiManagerParameter("lat", "Latitude", String(latitude, 4).c_str(), 16);
  g_pLon  = new WiFiManagerParameter("lon", "Longitude", String(longitude, 4).c_str(), 16);
  wifiManager.addParameter(g_pCity);
  wifiManager.addParameter(g_pLat);
  wifiManager.addParameter(g_pLon);
  wifiManager.setConfigPortalTimeout(180);

  BLEDevice::init(DEVICE_NAME);
  bleScan = BLEDevice::getScan();
  bleScan->setAdvertisedDeviceCallbacks(new ScanCallbacks(), false);
  bleScan->setActiveScan(true);
  bleScan->setInterval(100);
  bleScan->setWindow(80);

  bleSummary = String(T(T_TAP_SCAN));
  initEyes();
  updateClock();
  if (wifiEnabled && WiFi.isConnected()) { fetchWeather(); fetchSpaceWeather(); }
  renderPage();
  Serial.println("Ready. Language: " + String((int)lang));
}

// ===================== LOOP =====================
void loop() {
  uint16_t tx, ty;
  if (readTouch(tx, ty) && (millis() - lastTouch > 120)) {
    lastTouch = millis();
    handleTap(tx, ty);
  }
  if (page == HOME) animateHome();

  if (millis() - lastClock > 1000) {
    lastClock = millis();
    updateClock();
    if (page == HOME) {
      gfx->fillRect(320, 8, 120, 30, C_PANEL);
      drawText(currentTime, 340, 16, C_WHITE, 2);
      gfx->fillCircle(466, 25, 6, wifiDotColor());
      gfx->fillRect(0, 364, 480, 22, C_BG);
      centerText(currentTime + "  " + currentDate, 364, 1, C_WHITE);
    }
  }

  if (page == SPACE_PAGE && millis() - lastSpaceAnim > 100) {
    lastSpaceAnim = millis();
    drawSpaceOrbit();
  }

  if (chatReplyReady && !chatTaskRunning) {
    chatReplyReady = false;
    addChat(chatReply, false);
    chatWaiting = false;
    if (page == CHAT_PAGE) { renderChatMessages(); drawChatInputBar(); }
  }

  if (page == CHAT_PAGE) {
    static uint32_t lastCur = 0;
    if (millis() - lastCur > 500) { lastCur = millis(); drawChatInputBar(); }
    if (chatWaiting) {
      static uint32_t lastTyp = 0;
      if (millis() - lastTyp > 300) { lastTyp = millis(); renderChatMessages(); }
    }
  }

  if (bleScanComplete) {
    bleScanComplete = false;
    bleSummary = String(bleScanResultCount) + " " + T(T_BLE_FOUND);
    if (page == BLUETOOTH_PAGE) renderPage();
  }

  if (wifiEnabled && wifiAttemptActive && !WiFi.isConnected()) {
    if (millis() - wifiConnectStart > 15000) {
      wifiAttemptActive = false;
      statusLine = "WiFi: FAILED";
      if (page == HOME || page == SETTINGS_PAGE) renderPage();
    }
  }
  if (wifiEnabled && wifiAttemptActive && WiFi.isConnected()) {
    wifiAttemptActive = false;
    statusLine = String(T(T_ONLINE));
    lastConnectedSsid = toLatinSafe(WiFi.SSID());
    prefs.putString("lastSsid", lastConnectedSsid);
    if (page == HOME || page == SETTINGS_PAGE) renderPage();
  }
  if (wifiStateChanged) {
    wifiStateChanged = false;
    if (page == WIFI_PASS_PAGE) {
      if (wifiConnectResult == 1) { page = WIFI_PAGE; wifiConnectResult = 0; }
      renderPage();
    }
  }
  if (page == WIFI_PAGE && wifiEnabled && !WiFi.isConnected() &&
      wifiNetCount == 0 && !wifiConnecting) {
    static uint32_t lastAutoScan = 0;
    if (millis() - lastAutoScan > 3000) {
      lastAutoScan = millis();
      scanWifiNetworks();
      renderPage();
    }
  }

  if (wifiEnabled && WiFi.isConnected()) {
    uint32_t interval = weatherOk ? (15UL * 60UL * 1000UL) : 15000UL;
    if (millis() - lastWeatherAttempt > interval) {
      lastWeatherAttempt = millis();
      fetchWeather();
      if (page == WEATHER_PAGE || page == HOME) renderPage();
    }
    uint32_t sInterval = spaceOk ? (10UL * 60UL * 1000UL) : 15000UL;
    if (millis() - lastSpaceAttempt > sInterval) {
      lastSpaceAttempt = millis();
      fetchSpaceWeather();
      if (page == SPACE_PAGE) renderPage();
    }
    fetchNotification();
  }

  delay(8);
}