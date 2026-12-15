#include "tags.h"

// Record location: Classic block 4, NTAG pages 4-7 (same as tag_tool.cpp).
static const byte START = 4;
static MFRC522::MIFARE_Key key; // 'static' = private to this file

void tagsInit()
{
  for (byte i = 0; i < 6; i++)
    key.keyByte[i] = 0xFF; // factory default key A (Classic cards only)
}

static bool decodeRecord(const byte *b, BookRecord &out)
{
  if (b[0] != 0xB0 || b[1] != 0x01)
    return false;
  byte x = 0;
  for (int i = 0; i < 15; i++)
    x ^= b[i];
  if (x != b[15])
    return false;
  out.id = ((uint32_t)b[2] << 24) | ((uint32_t)b[3] << 16) | ((uint32_t)b[4] << 8) | b[5];
  out.side = (char)b[6];
  return true;
}

TagKind tagDetectKind(MFRC522 &r)
{
  auto t = r.PICC_GetType(r.uid.sak);
  if (t == MFRC522Constants::PICC_TYPE_MIFARE_1K)
    return KIND_CLASSIC;
  if (t == MFRC522Constants::PICC_TYPE_MIFARE_UL)
    return KIND_NTAG;
  return KIND_NONE;
}

bool tagReadRecord(MFRC522 &r, TagKind kind, BookRecord &out)
{
  if (kind == KIND_NONE)
    return false;

  if (kind == KIND_CLASSIC)
  {
    auto st = r.PCD_Authenticate(MFRC522Constants::PICC_CMD_MF_AUTH_KEY_A, START, &key, &(r.uid));
    if (st != MFRC522Constants::STATUS_OK)
      return false;
  }

  byte buf[18];
  byte size = sizeof(buf);
  auto st = r.MIFARE_Read(START, buf, &size); // 16 bytes: block 4, or pages 4-7
  if (st != MFRC522Constants::STATUS_OK)
    return false;

  return decodeRecord(buf, out);
}

bool tagWriteRecord(MFRC522 &r, TagKind kind, const BookRecord &rec)
{
  if (kind == KIND_NONE)
    return false;

  byte b[16] = {0xB0, 0x01, (byte)(rec.id >> 24), (byte)(rec.id >> 16), (byte)(rec.id >> 8), (byte)rec.id, (byte)rec.side};
  byte x = 0;
  for (int i = 0; i < 15; i++)
    x ^= b[i];
  b[15] = x;

  if (kind == KIND_CLASSIC)
  {
    auto st = r.PCD_Authenticate(MFRC522Constants::PICC_CMD_MF_AUTH_KEY_A, START, &key, &(r.uid));
    if (st != MFRC522Constants::STATUS_OK)
      return false;
    return r.MIFARE_Write(START, b, 16) == MFRC522Constants::STATUS_OK; // block 4 is plain data, not the sector trailer
  }

  for (byte p = 0; p < 4; p++) // NTAG: one 4-byte page at a time
    if (r.MIFARE_Ultralight_Write(START + p, b + 4 * p, 4) != MFRC522Constants::STATUS_OK)
      return false;
  return true;
}

String tagUidString(MFRC522 &r)
{
  String uid = "";
  for (byte b = 0; b < r.uid.size; b++)
  {
    if (r.uid.uidByte[b] < 0x10)
      uid += "0";
    uid += String(r.uid.uidByte[b], HEX);
  }
  return uid;
}
