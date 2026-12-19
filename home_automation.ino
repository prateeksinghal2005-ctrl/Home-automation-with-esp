#include "BluetoothSerial.h"
#include "esp_bt_device.h"

BluetoothSerial SerialBT;

#define RELAY_ON  LOW
#define RELAY_OFF HIGH
#define SOUND_SENSOR 27
#define LEN(a) (sizeof(a) / sizeof(a[0]))

const int relayPins[4] = {21, 19, 18, 5};
bool relayState[4] = {false, false, false, false};

// ===== YAHAN APNE NAAM BADAL SAKTE HO =====
const char* ON_WORDS[]  = {"on","chalu","chaalu","jalao","jala","chala","chalao","start",
                           "चालू","जला","जलाओ","चला","चलाओ","खोल","ऑन","आन"};
const char* OFF_WORDS[] = {"off","band","bandh","bujha","bujhao","stop",
                           "बंद","बन्द","बुझा","बुझाओ","ऑफ"};
const char* ALL_WORDS[] = {"all","sab","sabhi","everything","सब","सभी","ऑल"};

const char* R1[] = {"1","one","ek","एक","light","lite","bulb","batti","लाइट","बल्ब","बत्ती"};
const char* R2[] = {"2","two","do","दो","fan","pankha","पंखा","फैन"};
const char* R3[] = {"3","three","teen","तीन","tube","tubelight","ट्यूब"};
const char* R4[] = {"4","four","char","chaar","चार","plug","socket","charger","प्लग","चार्जर"};
// ==========================================

bool inList(const String &w, const char* const* list, size_t n) {
  for (size_t i = 0; i < n; i++) {
    if (w == list[i]) return true;
  }
  return false;
}

void sendStatus() {
  String data = "STATUS:";
  for (int i = 0; i < 4; i++) data += relayState[i] ? "1" : "0";
  SerialBT.println(data);
  Serial.println(data);
}

void setRelay(int relay, bool state) {
  if (relay < 1 || relay > 4) return;
  relayState[relay - 1] = state;
  digitalWrite(relayPins[relay - 1], state ? RELAY_ON : RELAY_OFF);
  Serial.printf("Relay %d %s\n", relay, state ? "ON" : "OFF");
}

void setAll(bool state) {
  for (int i = 1; i <= 4; i++) setRelay(i, state);
  sendStatus();
}

// Purane single-letter commands
void processCommand(char cmd) {
  switch (cmd) {
    case 'A': setRelay(1, true);  break;
    case 'B': setRelay(2, true);  break;
    case 'C': setRelay(3, true);  break;
    case 'D': setRelay(4, true);  break;
    case 'a': setRelay(1, false); break;
    case 'b': setRelay(2, false); break;
    case 'c': setRelay(3, false); break;
    case 'd': setRelay(4, false); break;
    case 'E': setAll(true);  return;
    case 'e': setAll(false); return;
    default: return;
  }
  sendStatus();
}

// Bole hue text ko samajhna
void processText(String t) {
  t.toLowerCase();
  t.trim();
  t.replace("tube light", "tube");
  t.replace("ट्यूब लाइट", "ट्यूब");
  Serial.println("Heard: " + t);

  int action = 0;        // 1 = ON, 2 = OFF
  bool all = false;
  bool target[4] = {false, false, false, false};

  int start = 0;
  while (start < (int)t.length()) {
    int sp = t.indexOf(' ', start);
    if (sp < 0) sp = t.length();
    String w = t.substring(start, sp);
    start = sp + 1;
    if (w.length() == 0) continue;

    if (action == 0 && inList(w, ON_WORDS,  LEN(ON_WORDS)))  action = 1;
    if (action == 0 && inList(w, OFF_WORDS, LEN(OFF_WORDS))) action = 2;
    if (inList(w, ALL_WORDS, LEN(ALL_WORDS))) all = true;
    if (inList(w, R1, LEN(R1))) target[0] = true;
    if (inList(w, R2, LEN(R2))) target[1] = true;
    if (inList(w, R3, LEN(R3))) target[2] = true;
    if (inList(w, R4, LEN(R4))) target[3] = true;
  }

  if (action == 0) {
    SerialBT.println("SAMAJH NAHI AAYA: " + t);
    return;
  }

  bool state = (action == 1);

  if (all) {
    setAll(state);
    return;
  }

  bool any = false;
  for (int i = 0; i < 4; i++) {
    if (target[i]) { setRelay(i + 1, state); any = true; }
  }

  if (any) sendStatus();
  else SerialBT.println("KISKO? " + t);
}

// Bluetooth se line padhna (newline ya 300ms ruk jane par command maana jayega)
String rxBuf = "";
unsigned long lastRx = 0;

void handleLine(String s) {
  s.trim();
  if (s.length() == 0) return;
  if (s.length() == 1) processCommand(s[0]);
  else processText(s);
}

void handleBluetooth() {
  while (SerialBT.available()) {
    char c = SerialBT.read();
    lastRx = millis();
    if (c == '\n' || c == '\r') {
      handleLine(rxBuf);
      rxBuf = "";
    } else {
      rxBuf += c;
    }
  }
  if (rxBuf.length() > 0 && millis() - lastRx > 300) {
    handleLine(rxBuf);
    rxBuf = "";
  }
}

// Clap detection
const unsigned long CLAP_WAIT = 700;
int clapCount = 0;
bool lastSoundState = HIGH;
unsigned long lastClapTime = 0;

void detectClaps() {
  int soundState = digitalRead(SOUND_SENSOR);

  if (lastSoundState == HIGH && soundState == LOW) {
    unsigned long now = millis();
    if (now - lastClapTime > 150) {
      clapCount++;
      lastClapTime = now;
      Serial.printf("Clap: %d\n", clapCount);
    }
  }
  lastSoundState = soundState;

  if (clapCount > 0 && millis() - lastClapTime > CLAP_WAIT) {
    if (clapCount == 1) setAll(true);
    else setAll(false);
    clapCount = 0;
  }
}

void setup() {
  Serial.begin(115200);

  for (int i = 0; i < 4; i++) {
    pinMode(relayPins[i], OUTPUT);
    digitalWrite(relayPins[i], RELAY_OFF);
  }

  pinMode(SOUND_SENSOR, INPUT);
  lastSoundState = digitalRead(SOUND_SENSOR);

  SerialBT.begin("ESP32_HOME");

  // Bluetooth MAC address print karo (app me chahiye hoga)
  const uint8_t* mac = esp_bt_dev_get_address();
  Serial.printf("BT MAC: %02X:%02X:%02X:%02X:%02X:%02X\n",
                mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

  Serial.println("READY");
}

void loop() {
  handleBluetooth();
  detectClaps();
}
