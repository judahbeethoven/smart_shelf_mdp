#pragma once
// Everything about talking to tags (Classic cards and NTAG stickers) and decoding the book record.
// Knows nothing about slots, Wi-Fi or the web page.
#include <Arduino.h>
#include <MFRC522v2.h>

enum TagKind { KIND_NONE, KIND_CLASSIC, KIND_NTAG };

struct BookRecord
{
  uint32_t id;
  char side; // 'F' or 'B'
};

void tagsInit();                                                       // call once in setup()
TagKind tagDetectKind(MFRC522 &r);                                     // call after a tag has been selected
bool tagReadRecord(MFRC522 &r, TagKind kind, BookRecord &out);         // true if a valid record was read
String tagUidString(MFRC522 &r);                                       // hex UID of the selected tag
bool tagWriteRecord(MFRC522 &r, TagKind kind, const BookRecord &rec);  // write the record to the selected tag
