#include "arduino_secrets.h"

#include <Wire.h>
#include <Adafruit_PN532.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>

// -------------------- PN532 I2C Setup --------------------
// NodeMCU ESP8266 default I2C:
// SDA -> D2 (GPIO4)
// SCL -> D1 (GPIO5)
#define PN532_IRQ   D5   // optional but required by this constructor style
#define PN532_RESET D6   // can be any free GPIO

Adafruit_PN532 nfc(PN532_IRQ, PN532_RESET);

// -------------------- WiFi Access Point --------------------
const char* ssid = "ESP8266_NFC_TOOL";
const char* password = "12345678";

// -------------------- Web Server --------------------
ESP8266WebServer server(80);

// -------------------- Buffers --------------------
String lastCardUID = "";
uint8_t lastReadBlock[16];
bool hasLastReadBlock = false;

// -------------------- Helpers --------------------
String bytesToHex(uint8_t* data, uint8_t len) {
  String out = "";
  for (uint8_t i = 0; i < len; i++) {
    if (data[i] < 0x10) out += "0";
    out += String(data[i], HEX);
    if (i < len - 1) out += " ";
  }
  out.toUpperCase();
  return out;
}

String uidToString(uint8_t* uid, uint8_t uidLength) {
  String s = "";
  for (uint8_t i = 0; i < uidLength; i++) {
    if (uid[i] < 0x10) s += "0";
    s += String(uid[i], HEX);
    if (i < uidLength - 1) s += " ";
  }
  s.toUpperCase();
  return s;
}

bool waitForCard(uint8_t* uid, uint8_t* uidLength, uint16_t timeoutMs = 5000) {
  uint32_t start = millis();
  while ((millis() - start) < timeoutMs) {
    if (nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, uidLength)) {
      return true;
    }
    delay(100);
  }
  return false;
}

// -------------------- Setup --------------------
void setup() {
  Serial.begin(115200);
  delay(100);

  Wire.begin(D2, D1); // SDA, SCL

  WiFi.softAP(ssid, password);
  Serial.println();
  Serial.println("ESP8266 AP started");
  Serial.print("AP IP: ");
  Serial.println(WiFi.softAPIP());

  nfc.begin();

  uint32_t versiondata = nfc.getFirmwareVersion();
  if (!versiondata) {
    Serial.println("PN532 not found via I2C.");
    while (1) {
      delay(1000);
    }
  }

  nfc.SAMConfig();
  Serial.println("PN532 Ready over I2C");

  server.on("/", handleRoot);
  server.on("/read", handleRead);
  server.on("/write", handleWrite);
  server.on("/delete", handleDelete);
  server.on("/info", handleInfo);
  server.on("/dump", handleDump);

  server.begin();
  Serial.println("Web server started");
}

// -------------------- Loop --------------------
void loop() {
  server.handleClient();
}

// -------------------- Web UI --------------------
void handleRoot() {
  String html = R"rawliteral(
    <html>
    <head>
      <meta name="viewport" content="width=device-width, initial-scale=1">
      <style>
        body { background-color: black; color: lime; font-family: monospace; padding: 20px; }
        button, input { background-color: lime; color: black; padding: 10px; margin: 5px; border: none; }
        input[type=text] { width: 250px; }
      </style>
    </head>
    <body>
      <h1>PN532 NFC Toolkit</h1>
      <button onclick="location.href='/read'">Read Card</button>
      <button onclick="location.href='/delete'">Delete Data</button>
      <button onclick="location.href='/info'">Card Info</button>
      <button onclick="location.href='/dump'">Dump All Data</button>
      <br><br>
      <form action='/write' method='get'>
        <label>Write TEXT (max 16 chars):</label><br>
        <input type='text' name='text' maxlength='16'><br>
        <input type='submit' value='Write Custom Text'>
      </form>
    </body>
    </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

// -------------------- Read Block 4 --------------------
void handleRead() {
  uint8_t uid[7];
  uint8_t uidLength = 0;

  if (!waitForCard(uid, &uidLength)) {
    server.send(200, "text/plain", "No card detected within timeout.");
    return;
  }

  lastCardUID = uidToString(uid, uidLength);

  uint8_t keya[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

  if (!nfc.mifareclassic_AuthenticateBlock(uid, uidLength, 4, 0, keya)) {
    server.send(200, "text/plain", "Auth failed on block 4.");
    return;
  }

  uint8_t data[16];
  if (nfc.mifareclassic_ReadDataBlock(4, data)) {
    memcpy(lastReadBlock, data, 16);
    hasLastReadBlock = true;

    String msg = "Card UID: " + lastCardUID + "\n";
    msg += "Block 4: " + bytesToHex(data, 16);
    server.send(200, "text/plain", msg);
  } else {
    server.send(200, "text/plain", "Read failed on block 4.");
  }
}

// -------------------- Write Custom Text --------------------
void handleWrite() {
  if (!server.hasArg("text")) {
    server.send(400, "text/plain", "No text provided.");
    return;
  }

  String inputText = server.arg("text");
  uint8_t writeData[16] = {0};

  int len = inputText.length();
  if (len > 16) len = 16;

  for (int i = 0; i < len; i++) {
    writeData[i] = (uint8_t)inputText[i];
  }

  uint8_t uid[7];
  uint8_t uidLength = 0;

  if (!waitForCard(uid, &uidLength)) {
    server.send(200, "text/plain", "No card detected within timeout.");
    return;
  }

  uint8_t keya[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

  if (!nfc.mifareclassic_AuthenticateBlock(uid, uidLength, 4, 0, keya)) {
    server.send(200, "text/plain", "Auth failed on write.");
    return;
  }

  if (nfc.mifareclassic_WriteDataBlock(4, writeData)) {
    server.send(200, "text/plain", "Write success: \"" + inputText + "\"");
  } else {
    server.send(200, "text/plain", "Write failed.");
  }
}

// -------------------- Delete Block 4 --------------------
void handleDelete() {
  uint8_t uid[7];
  uint8_t uidLength = 0;

  if (!waitForCard(uid, &uidLength)) {
    server.send(200, "text/plain", "No card detected within timeout.");
    return;
  }

  uint8_t keya[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

  if (!nfc.mifareclassic_AuthenticateBlock(uid, uidLength, 4, 0, keya)) {
    server.send(200, "text/plain", "Auth failed on delete.");
    return;
  }

  uint8_t zeroData[16] = {0};

  if (nfc.mifareclassic_WriteDataBlock(4, zeroData)) {
    server.send(200, "text/plain", "Block 4 data deleted.");
  } else {
    server.send(200, "text/plain", "Delete failed.");
  }
}

// -------------------- Card Info --------------------
void handleInfo() {
  uint8_t uid[7];
  uint8_t uidLength = 0;

  if (!waitForCard(uid, &uidLength)) {
    server.send(200, "text/plain", "No card detected within timeout.");
    return;
  }

  String uidStr = uidToString(uid, uidLength);
  String cardType = (uidLength == 4) ? "Likely MIFARE Classic" : "Possibly Ultralight / NTAG / other ISO14443A";

  String msg = "UID: " + uidStr + "\n";
  msg += "Type: " + cardType + "\n";
  msg += "UID Length: " + String(uidLength);

  server.send(200, "text/plain", msg);
}

// -------------------- Dump All Blocks --------------------
void handleDump() {
  uint8_t uid[7];
  uint8_t uidLength = 0;

  if (!waitForCard(uid, &uidLength, 7000)) {
    server.send(200, "text/plain", "No card detected within timeout.");
    return;
  }

  uint8_t keya[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  String dump = "Card Dump:\n";
  dump += "UID: " + uidToString(uid, uidLength) + "\n\n";

  for (uint8_t block = 0; block < 64; block++) {
    if (!nfc.mifareclassic_AuthenticateBlock(uid, uidLength, block, 0, keya)) {
      dump += "Block " + String(block) + ": Auth Failed\n";
      continue;
    }

    uint8_t data[16];
    if (nfc.mifareclassic_ReadDataBlock(block, data)) {
      dump += "Block " + String(block) + ": " + bytesToHex(data, 16) + "\n";
    } else {
      dump += "Block " + String(block) + ": Read Failed\n";
    }
  }

  server.send(200, "text/plain", dump);
}