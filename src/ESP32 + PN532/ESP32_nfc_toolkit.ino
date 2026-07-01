#include "arduino_secrets.h"

#include <SPI.h>
#include <Adafruit_PN532.h>
#include <WiFi.h>
#include <WebServer.h>

// --- PN532 SPI Setup ---
#define PN532_SS 5   // Slave Select (SS)
Adafruit_PN532 nfc(PN532_SS);

// --- WiFi Access Point ---
const char* ssid = "ESP32_NFC_TOOL";
const char* password = "12345678";

// --- Web Server ---
WebServer server(80);

// --- Data Buffers ---
uint8_t clonedData[16]; // Block 4 buffer
bool hasClonedData = false;
String lastCardUID = "";

void setup() {
  Serial.begin(115200);

  WiFi.softAP(ssid, password);
  Serial.println("ESP32 AP started.");

  SPI.begin(18, 19, 23, PN532_SS); // SCK, MISO, MOSI, SS
  nfc.begin();
  if (!nfc.getFirmwareVersion()) {
    Serial.println("PN532 not found via SPI.");
    while (1);
  }
  nfc.SAMConfig();
  Serial.println("PN532 Ready over SPI");

  server.on("/", handleRoot);
  server.on("/read", handleRead);
  server.on("/write", handleWrite);
  server.on("/clone", handleClone);
  server.on("/delete", handleDelete);
  server.on("/info", handleInfo);
  server.on("/dump", handleDump);
  server.begin();
}

void loop() {
  server.handleClient();
}

// --- Web UI ---
void handleRoot() {
  String html = R"rawliteral(
    <html><head>
    <style>
      body { background-color: black; color: lime; font-family: monospace; }
      button, input { background-color: lime; color: black; padding: 10px; margin: 5px; }
    </style>
    </head><body>
    <h1>PN532 NFC Toolkit</h1>
    <button onclick="location.href='/read'">Read Card</button>
    <button onclick="location.href='/clone'">Clone Last</button>
    <button onclick="location.href='/delete'">Delete Data</button>
    <button onclick="location.href='/info'">Card Info</button>
    <button onclick="location.href='/dump'">Dump All Data</button><br><br>
    <form action='/write' method='get'>
      <label>Write TEXT (max 16 chars):</label><br>
      <input type='text' name='text' maxlength='16'><br>
      <input type='submit' value='Write Custom Text'>
    </form>
    </body></html>
  )rawliteral";
  server.send(200, "text/html", html);
}

// --- Read Block 4 + Save to clonedData ---
void handleRead() {
  uint8_t uid[7], uidLength;

  if (nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLength)) {
    lastCardUID = "";
    for (uint8_t i = 0; i < uidLength; i++) {
      lastCardUID += String(uid[i], HEX);
    }

    uint8_t keya[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    if (!nfc.mifareclassic_AuthenticateBlock(uid, uidLength, 4, 0, keya)) {
      server.send(200, "text/plain", "Auth failed on block 4.");
      return;
    }

    uint8_t data[16];
    if (nfc.mifareclassic_ReadDataBlock(4, data)) {
      memcpy(clonedData, data, 16);
      hasClonedData = true;

      String dataStr = "";
      for (int i = 0; i < 16; i++) {
        dataStr += String(data[i], HEX) + " ";
      }
      server.send(200, "text/plain", "Card UID: " + lastCardUID + "\nBlock 4: " + dataStr);
    } else {
      server.send(200, "text/plain", "Read failed on block 4.");
    }
  } else {
    server.send(200, "text/plain", "No card detected.");
  }
}

// --- Clone Last Scanned Data ---
void handleClone() {
  if (!hasClonedData) {
    server.send(200, "text/plain", "No cloned data available. Read a card first.");
    return;
  }

  uint8_t uid[7], uidLength;
  if (nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLength)) {
    uint8_t keya[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    if (!nfc.mifareclassic_AuthenticateBlock(uid, uidLength, 4, 0, keya)) {
      server.send(200, "text/plain", "Auth failed on clone.");
      return;
    }

    if (nfc.mifareclassic_WriteDataBlock(4, clonedData)) {
      server.send(200, "text/plain", "Clone success on block 4.");
    } else {
      server.send(200, "text/plain", "Clone failed.");
    }
  } else {
    server.send(200, "text/plain", "No card detected.");
  }
}

// --- Write Custom HEX Data ---
void handleWrite() {
  if (!server.hasArg("text")) {
    server.send(400, "text/plain", "No text provided.");
    return;
  }

  String inputText = server.arg("text");

  // Convert text to 16-byte array
  uint8_t writeData[16] = {0};  // zero-filled
  int len = inputText.length();
  if (len > 16) len = 16;

  for (int i = 0; i < len; i++) {
    writeData[i] = inputText[i]; // direct ASCII
  }

  uint8_t uid[7], uidLength;
  if (nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLength)) {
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
  } else {
    server.send(200, "text/plain", "No card detected.");
  }
}


// --- Delete = Write Zeros ---
void handleDelete() {
  uint8_t uid[7], uidLength;
  if (nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLength)) {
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
  } else {
    server.send(200, "text/plain", "No card detected.");
  }
}

// --- Card Info: UID + Type ---
void handleInfo() {
  uint8_t uid[7], uidLength;
  if (nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLength)) {
    String uidStr = "";
    for (uint8_t i = 0; i < uidLength; i++) {
      uidStr += String(uid[i], HEX) + " ";
    }

    String cardType = (uidLength == 4) ? "MIFARE Classic" : "MIFARE Ultralight/NTAG";
    server.send(200, "text/plain", "UID: " + uidStr + "\nType: " + cardType + "\nUID Length: " + String(uidLength));
  } else {
    server.send(200, "text/plain", "No card detected.");
  }
}

// --- Dump All Blocks (MIFARE Classic Only) ---
void handleDump() {
  uint8_t uid[7], uidLength;
  if (nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLength)) {
    uint8_t keya[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    String dump = "Card Dump:\n";

    for (uint8_t block = 0; block < 64; block++) {
      if (!nfc.mifareclassic_AuthenticateBlock(uid, uidLength, block, 0, keya)) {
        dump += "Block " + String(block) + ": Auth Failed\n";
        continue;
      }

      uint8_t data[16];
      if (nfc.mifareclassic_ReadDataBlock(block, data)) {
        dump += "Block " + String(block) + ": ";
        for (int i = 0; i < 16; i++) {
          dump += String(data[i], HEX) + " ";
        }
        dump += "\n";
      } else {
        dump += "Block " + String(block) + ": Read Failed\n";
      }
    }

    server.send(200, "text/plain", dump);
  } else {
    server.send(200, "text/plain", "No card detected.");
  }
}
