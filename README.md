# NFC-Toolkit-PN532
ESP32+PN532 and ESP8266+PN532 NFC setup.Think of it as a mini NFC/RFID toolkit you can build.

##  What is PN532?
- **PN532** is an NFC controller chip made by NXP.  
- It works at **13.56 MHz** and supports multiple NFC standards:
  - **ISO/IEC 14443A/B** (Mifare, transit cards, access cards)  
  - **FeliCa** (Japan’s transit cards)   
  - **NFC Tag Emulation** (pretend to be a card)

---

##  Why Use ESP32 with PN532?
The ESP32 adds Wi-Fi + processing power:
- **Read NFC cards/tags** and send data to a server.  
- **Emulate a card** for testing systems.  
- **Write NDEF data** like URLs, Wi-Fi credentials, or text.   
- **IoT security projects** such as door locks, attendance, or payments.  

---

##  Toolkit Features

1. **Card Reader**
   - Detect NFC card/tag UID.  
   - Dump sector data (Mifare Classic with keys).  
   - Log scans for attendance/security.  

2. **Card Emulator**
   - Pretend to be a Mifare card.  
   - Useful for testing access control systems.  

3. **NFC Writer**
   - Write NDEF records: URLs, Wi-Fi setup, text messages.  
   - Create smart business cards.  

4. **Save Cards**
   - This has the built in file system that can store the recent card details.
   - Can be used to save card's Uid,page/sector/block info.

   ---
