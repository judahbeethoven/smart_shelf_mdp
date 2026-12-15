#include <Arduino.h>
#include "shelf.h"
#include "locate.h"
#include "net.h"
#include "web.h"

void setup()
{
  Serial.begin(115200);
  delay(2000);
  Serial.println("Smart shelf starting");

  shelfInit();
  netBegin();
  webBegin();
}

void loop()
{
  shelfScanAll(webHandle); // serve web requests between reader scans
  locateUpdate();
  webHandle();
  shelfPrintSummary();
}

// #include <MFRC522v2.h>
// #include <MFRC522DriverSPI.h>
// // #include <MFRC522DriverI2C.h>
// #include <MFRC522DriverPinSimple.h>
// #include <MFRC522Debug.h>

// MFRC522DriverPinSimple ss_pin(4);

// MFRC522DriverSPI driver{ss_pin};
// MFRC522 mfrc522{driver};

// void setup()
// {
//   Serial.begin(115200);
//   delay(2000);

//   pinMode(21, OUTPUT);
//   digitalWrite(21, HIGH);
//   delay(50);

//   mfrc522.PCD_Init();
//   mfrc522.PCD_SetAntennaGain(0b01110000);
//   MFRC522Debug::PCD_DumpVersionToSerial(mfrc522, Serial);
// }

// void loop()
// {
//   mfrc522.PCD_AntennaOff();
//   delay(10);
//   mfrc522.PCD_AntennaOn();
//   delay(10);

//   String found[5];
//   int count = 0;

//   for (int attempt = 0; attempt < 6 && count < 5; attempt++)
//   {
//     if (!mfrc522.PICC_IsNewCardPresent() || !mfrc522.PICC_ReadCardSerial())
//       continue;

//     String uid = "";
//     for (byte i = 0; i < mfrc522.uid.size; i++)
//     {
//       if (mfrc522.uid.uidByte[i] < 0x10)
//         uid += "0";
//       uid += String(mfrc522.uid.uidByte[i], HEX);
//     }

//     bool seen = false;
//     for (int j = 0; j < count; j++)
//       if (found[j] == uid)
//         seen = true;
//     if (!seen)
//       found[count++] = uid;

//     mfrc522.PICC_HaltA(); // silence this tag so another can answer
//   }

//   Serial.print("Tags nearby: ");
//   Serial.print(count);
//   for (int j = 0; j < count; j++)
//   {
//     Serial.print("  [" + found[j] + "]");
//   }
//   Serial.println();

//   delay(500);
// }
