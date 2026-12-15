#include "shelf.h"
#include <MFRC522DriverSPI.h>
#include <MFRC522DriverPinSimple.h>
#include <MFRC522Debug.h>
#include <Preferences.h>

// Chip-select (SDA) pins for readers 0..4. 'static' keeps all of this private to this file.
static MFRC522DriverPinSimple p0(5), p1(17), p2(16), p3(4), p4(13);
static MFRC522DriverSPI d0{p0}, d1{p1}, d2{p2}, d3{p3}, d4{p4};
static MFRC522 r0{d0}, r1{d1}, r2{d2}, r3{d3}, r4{d4};
static MFRC522DriverSPI *drivers[NUM_READERS] = {&d0, &d1, &d2, &d3}; // same order as readers[]

// Add &r4 here and bump NUM_READERS in config.h when the fifth reader works.
static MFRC522 *readers[] = {&r0, &r1, &r2, &r3};
static_assert(sizeof(readers) / sizeof(readers[0]) == NUM_READERS, "readers[] and NUM_READERS in config.h disagree");
static_assert(NUM_READERS <= 8, "reader bitmasks are 8 bits wide");

// Receiver gain, maximum first. Later steps are only used when sweeping.
const int GAIN_DB[GAIN_STEPS] = {48, 43, 38, 33, 23};
static const byte GAIN_MASK[GAIN_STEPS] = {
    MFRC522Constants::RxGain_48dB, MFRC522Constants::RxGain_43dB, MFRC522Constants::RxGain_38dB,
    MFRC522Constants::RxGain_33dB, MFRC522Constants::RxGain_23dB};

// Antenna drive strength: CWGsPReg / GsNReg values for low, default, high, max.
static const byte TX_CWGSP[4] = {0x10, 0x20, 0x30, 0x3F};
static const byte TX_GSN[4] = {0x44, 0x88, 0xC8, 0xF8};

static Tag tags[MAX_TAGS];
static ReaderStatus status[NUM_READERS];
static ReaderStats stats[NUM_READERS];
static ReaderConfig rcfg[NUM_READERS];
static ShelfConfig gcfg;
static bool fieldOn[NUM_READERS] = {};
static int scanning = 0;
static unsigned long cycleMs = 0;

// ---- Event log: a ring of the most recent things that happened ----
constexpr int EVENT_LOG = 80;
struct Event
{
  unsigned long ms;
  char text[48];
};
static Event events[EVENT_LOG];
static int eventHead = 0, eventCount = 0;

static void logEvent(const String &text)
{
  Event &e = events[eventHead];
  e.ms = millis();
  strncpy(e.text, text.c_str(), sizeof(e.text) - 1);
  e.text[sizeof(e.text) - 1] = 0;
  eventHead = (eventHead + 1) % EVENT_LOG;
  if (eventCount < EVENT_LOG)
    eventCount++;
}

int shelfEventCount() { return eventCount; }

bool shelfEvent(int i, unsigned long &ms, String &text)
{
  if (i < 0 || i >= eventCount)
    return false;
  const Event &e = events[(eventHead - 1 - i + 2 * EVENT_LOG) % EVENT_LOG];
  ms = e.ms;
  text = e.text;
  return true;
}

static unsigned long presentTimeout()
{
  // A sweeping cycle is slow, so never expire a tag in fewer than 3 cycles.
  return max((unsigned long)gcfg.presentTimeoutMs, 3 * cycleMs);
}

bool shelfReaderSees(int t, int r)
{
  return tags[t].used && (tags[t].everMask & (1 << r)) && millis() - tags[t].lastSeen[r] < presentTimeout();
}

bool shelfTagPresent(int t)
{
  for (int r = 0; r < NUM_READERS; r++)
    if (shelfReaderSees(t, r))
      return true;
  return false;
}

String shelfTagLabel(int i)
{
  const Tag &t = tags[i];
  return t.hasRecord ? "#" + String(t.book.id) + String(t.book.side) : t.uid;
}

static String uidStr(const byte *uid, byte size)
{
  String s = "";
  for (byte b = 0; b < size; b++)
  {
    if (uid[b] < 0x10)
      s += "0";
    s += String(uid[b], HEX);
  }
  return s;
}

static int findTag(const String &uid)
{
  for (int i = 0; i < MAX_TAGS; i++)
    if (tags[i].used && tags[i].uid == uid)
      return i;
  return -1;
}

// Find the entry for this UID, or claim a free (else the stalest) one.
static int tagIndex(const String &uid)
{
  int freeIdx = -1, oldest = 0;
  unsigned long oldestAge = 0, now = millis();
  for (int i = 0; i < MAX_TAGS; i++)
  {
    if (!tags[i].used)
    {
      if (freeIdx < 0)
        freeIdx = i;
      continue;
    }
    if (tags[i].uid == uid)
      return i;
    unsigned long age = now;
    for (int r = 0; r < NUM_READERS; r++)
      if (tags[i].everMask & (1 << r))
        age = min(age, now - tags[i].lastSeen[r]);
    if (age >= oldestAge)
    {
      oldestAge = age;
      oldest = i;
    }
  }
  int i = freeIdx >= 0 ? freeIdx : oldest;
  tags[i] = Tag();
  tags[i].used = true;
  tags[i].uid = uid;
  return i;
}

// ---- Tags read successfully before, kept in flash so they can be selected by name ----
struct Known
{
  byte size;
  byte uid[10];
  uint32_t id;
  char side;
};
static Known known[MAX_TAGS];
static int knownCount = 0;
static Preferences prefs;

static int findKnown(const byte *uid, byte size)
{
  for (int k = 0; k < knownCount; k++)
    if (known[k].size == size && memcmp(known[k].uid, uid, size) == 0)
      return k;
  return -1;
}

static void remember(const MFRC522::Uid &uid, const BookRecord &book)
{
  int k = findKnown(uid.uidByte, uid.size);
  if (k >= 0 && known[k].id == book.id && known[k].side == book.side)
    return; // already stored: don't wear the flash
  if (k < 0)
  {
    if (knownCount == MAX_TAGS)
      return;
    k = knownCount++;
  }
  known[k].size = uid.size;
  memcpy(known[k].uid, uid.uidByte, uid.size);
  known[k].id = book.id;
  known[k].side = book.side;
  prefs.putBytes("known", known, knownCount * sizeof(Known));
}

// Note that reader ri read this tag in the current pass.
static Tag &recordHit(int ri, const String &uid, uint32_t &seen, int &count)
{
  int i = tagIndex(uid);
  Tag &t = tags[i];
  t.lastSeen[ri] = millis();
  t.everMask |= 1 << ri;
  if (!(seen & (1UL << i)))
  {
    seen |= 1UL << i;
    t.hits[ri]++;
    t.reads[ri]++;
    stats[ri].tagReads++;
    count++;
  }
  return t;
}

static void setFail(int ri, const char *stage, MFRC522Constants::StatusCode code)
{
  snprintf(stats[ri].lastFail, sizeof(stats[ri].lastFail), "%s %s", stage, String(MFRC522Debug::GetStatusCodeName(code)).c_str());
}

// Fallback for when replies collide: skip anticollision and SELECT each memorised UID directly,
// so only that tag should carry on answering.
static void selectKnown(int ri, uint32_t &seen, int &count)
{
  MFRC522 &r = *readers[ri];
  bool first = true;
  for (int k = 0; k < knownCount; k++)
  {
    int existing = findTag(uidStr(known[k].uid, known[k].size));
    if (existing >= 0 && (seen & (1UL << existing)))
      continue; // already read in this pass

    MFRC522::Uid uid = {};
    uid.size = known[k].size;
    memcpy(uid.uidByte, known[k].uid, uid.size);

    byte atqa[2];
    byte atqaSize = sizeof(atqa);
    // In continuous mode the tags we halted earlier only wake up for WUPA.
    auto answer = (first && rcfg[ri].continuous) ? r.PICC_WakeupA(atqa, &atqaSize) : r.PICC_RequestA(atqa, &atqaSize);
    first = false;
    if (answer == MFRC522Constants::STATUS_TIMEOUT)
    {
      atqaSize = sizeof(atqa);
      answer = r.PICC_RequestA(atqa, &atqaSize);
      if (answer == MFRC522Constants::STATUS_TIMEOUT)
        return; // nothing left that is not already halted
    }

    if (r.PICC_Select(&uid, uid.size * 8) != MFRC522Constants::STATUS_OK)
      continue;
    r.uid = uid;
    Tag &t = recordHit(ri, tagUidString(r), seen, count);
    t.book = {known[k].id, known[k].side};
    t.hasRecord = true;
    stats[ri].fallbackReads++;
    r.PICC_HaltA();
  }
}

// One field-on pass at one gain: read and halt tags one by one until none answers.
// Returns how many different tags answered.
static int scanPass(int ri, byte gain)
{
  MFRC522 &r = *readers[ri];
  ReaderStats &st = stats[ri];
  bool cont = rcfg[ri].continuous;
  st.passes++;

  r.PCD_SetAntennaGain(gain);
  if (!fieldOn[ri])
  {
    r.PCD_AntennaOn();
    fieldOn[ri] = true;
    delay(gcfg.settleMs);
  }

  uint32_t seen = 0; // bit per tag index
  int count = 0, silent = 0, failed = 0;
  for (int attempt = 0; attempt < 24 && silent < 2 && failed < 4; attempt++)
  {
    byte atqa[2];
    byte atqaSize = sizeof(atqa);
    // Tags halted in the previous pass ignore REQA, so a field that stays on must wake them with WUPA.
    // Only the first request of a pass may do that, or we would keep waking the tags we just read.
    auto answer = (cont && attempt == 0) ? r.PICC_WakeupA(atqa, &atqaSize) : r.PICC_RequestA(atqa, &atqaSize);
    if (answer == MFRC522Constants::STATUS_TIMEOUT)
    {
      silent++;
      continue;
    }
    silent = 0;
    st.answered++;

    // Something answered but could not be read. The tags ignore the next request after this
    // (it only resets them), so one silent reply must not end the pass.
    if (answer == MFRC522Constants::STATUS_COLLISION)
    {
      st.collisions++;
    }
    else if (answer != MFRC522Constants::STATUS_OK)
    {
      st.otherErrors++;
      setFail(ri, "request:", answer);
      failed++;
      status[ri].failed++;
      continue;
    }

    auto selected = r.PICC_Select(&r.uid);
    if (selected != MFRC522Constants::STATUS_OK)
    {
      st.selectFails++;
      setFail(ri, "select:", selected);
      failed++;
      status[ri].failed++;
      continue;
    }

    Tag &t = recordHit(ri, tagUidString(r), seen, count);
    if (!t.hasRecord) // a UID's record only needs reading once
    {
      int k = findKnown(r.uid.uidByte, r.uid.size);
      if (k >= 0)
      {
        t.book = {known[k].id, known[k].side};
        t.hasRecord = true;
      }
      if (tagReadRecord(r, tagDetectKind(r), t.book)) // fresh data wins over memory
      {
        t.hasRecord = true;
        remember(r.uid, t.book);
      }
    }

    r.PICC_HaltA(); // halted tags ignore the next request, so another one can answer
    r.PCD_StopCrypto1();
  }

  if (failed && gcfg.knownFallback)
    selectKnown(ri, seen, count);

  if (!cont)
  {
    r.PCD_AntennaOff(); // field off resets the tags for the next pass
    fieldOn[ri] = false;
    delay(gcfg.offMs);
  }
  return count;
}

static int tagsSeenBy(int r)
{
  int n = 0;
  for (int i = 0; i < MAX_TAGS; i++)
    if (shelfReaderSees(i, r))
      n++;
  return n;
}

// Sweep when the reader is crowded, or when one of its books is also sighted elsewhere
// (its other tag, or another reader), because only the gain steps can tell which is nearer.
static bool (*sweepHint)(uint32_t) = nullptr;
void shelfSetSweepHint(bool (*wantsStrength)(uint32_t bookId)) { sweepHint = wantsStrength; }

static bool needsSweep(int ri)
{
  if (tagsSeenBy(ri) > gcfg.sweepAbove)
    return true;
  for (int i = 0; i < MAX_TAGS; i++)
  {
    if (!shelfReaderSees(i, ri) || !tags[i].hasRecord)
      continue;
    if (sweepHint && sweepHint(tags[i].book.id))
      return true;
    for (int j = 0; j < MAX_TAGS; j++)
      for (int r = 0; r < NUM_READERS; r++)
        if ((j != i || r != ri) && shelfReaderSees(j, r) && tags[j].hasRecord && tags[j].book.id == tags[i].book.id)
          return true;
  }
  return false;
}

static void applyTx(int ri)
{
  drivers[ri]->PCD_WriteRegister(MFRC522Constants::PCD_Register::CWGsPReg, TX_CWGSP[rcfg[ri].tx]); // default 0x20
  drivers[ri]->PCD_WriteRegister(MFRC522Constants::PCD_Register::GsNReg, TX_GSN[rcfg[ri].tx]);     // default 0x88
}

static void scanReader(int ri, void (*between)())
{
  scanning = ri;
  ReaderStatus &s = status[ri];
  const ReaderConfig &c = rcfg[ri];
  unsigned long started = millis();

  for (int g = 0; g < GAIN_STEPS; g++)
    s.perGain[g] = -1;
  s.sweeping = false;
  s.failed = 0;

  if (!c.enabled)
  {
    if (fieldOn[ri])
    {
      readers[ri]->PCD_AntennaOff();
      fieldOn[ri] = false;
    }
    s.tagCount = tagsSeenBy(ri);
    return;
  }

  applyTx(ri);

  if (c.gain >= 2) // fixed gain
  {
    int g = min((int)c.gain - 2, GAIN_STEPS - 1);
    s.perGain[g] = scanPass(ri, GAIN_MASK[g]);
    if (between)
      between();
  }
  else
  {
    s.perGain[0] = scanPass(ri, GAIN_MASK[0]);
    if (between)
      between();

    // Nothing at maximum gain can also mean a close tag is overloading the reader: try the others.
    if (c.gain == 1 || s.perGain[0] == 0 || needsSweep(ri))
    {
      s.sweeping = true;
      for (int g = 1; g < GAIN_STEPS; g++)
      {
        s.perGain[g] = scanPass(ri, GAIN_MASK[g]);
        if (between)
          between();
      }
    }
  }
  readers[ri]->PCD_SetAntennaGain(GAIN_MASK[0]);

  s.tagCount = tagsSeenBy(ri);
  stats[ri].scanMs = millis() - started;
}

// ---- Writing a book record onto a tag ----
struct WriteReq
{
  bool pending;
  int reader;
  uint32_t id;
  char side;
};
static WriteReq wr = {false, 0, 0, 'F'};
static String writeMsg = "";

bool shelfQueueWrite(int reader, uint32_t id, char side)
{
  if (reader < 0 || reader >= NUM_READERS || (side != 'F' && side != 'B') || wr.pending)
    return false;
  wr = {true, reader, id, side};
  writeMsg = "Queued: waiting for the current scan to finish...";
  return true;
}

String shelfWriteMessage() { return writeMsg; }

// Power-cycle the field and select whatever single tag answers (only safe with one tag in range).
static bool selectOnly(int ri)
{
  MFRC522 &r = *readers[ri];
  r.PCD_AntennaOff();
  delay(gcfg.offMs);
  r.PCD_AntennaOn();
  fieldOn[ri] = true;
  delay(gcfg.settleMs);
  byte atqa[2];
  byte size = sizeof(atqa);
  auto answer = r.PICC_RequestA(atqa, &size);
  if (answer != MFRC522Constants::STATUS_OK && answer != MFRC522Constants::STATUS_COLLISION)
    return false;
  return r.PICC_Select(&r.uid) == MFRC522Constants::STATUS_OK;
}

static void runPendingWrite()
{
  if (!wr.pending)
    return;
  WriteReq req = wr;
  wr.pending = false;

  MFRC522 &r = *readers[req.reader];
  String who = "reader " + String(req.reader);
  scanning = req.reader;
  applyTx(req.reader);
  r.PCD_SetAntennaGain(GAIN_MASK[0]);

  // Writing to the wrong tag would be hard to notice, so insist there is exactly one.
  int n = scanPass(req.reader, GAIN_MASK[0]);
  if (n != 1)
  {
    writeMsg = n == 0 ? "Failed: no tag in range of " + who + "."
                      : "Failed: " + String(n) + " tags in range of " + who + ". Leave exactly one.";
    return;
  }

  BookRecord rec{req.id, req.side};
  bool selected = selectOnly(req.reader);
  String uid = selected ? tagUidString(r) : "";
  bool wrote = selected && tagWriteRecord(r, tagDetectKind(r), rec);
  r.PICC_HaltA();
  r.PCD_StopCrypto1();

  BookRecord back{0, 0};
  bool verified = wrote && selectOnly(req.reader) && tagReadRecord(r, tagDetectKind(r), back) &&
                  back.id == rec.id && back.side == rec.side;
  MFRC522::Uid readUid = r.uid;
  r.PICC_HaltA();
  r.PCD_StopCrypto1();

  if (!rcfg[req.reader].continuous)
  {
    r.PCD_AntennaOff();
    fieldOn[req.reader] = false;
  }

  if (!selected)
    writeMsg = "Failed: could not select the tag.";
  else if (!wrote)
    writeMsg = "Failed: the tag refused the write (is it a supported NTAG or Mifare Classic?).";
  else if (!verified)
    writeMsg = "Wrote the tag but could not read it back to check. Try again.";
  else
  {
    remember(readUid, rec);
    int i = tagIndex(uid);
    tags[i].book = rec;
    tags[i].hasRecord = true;
    writeMsg = "Wrote #" + String(rec.id) + String(rec.side) + " to tag " + uid + " and checked it.";
    logEvent("wrote #" + String(rec.id) + String(rec.side) + " to " + uid);
  }
}

void shelfForgetKnown()
{
  prefs.remove("known");
  knownCount = 0;
  logEvent("forgot memorised tags");
}

void shelfInit()
{
  pinMode(RST_PIN, OUTPUT);
  digitalWrite(RST_PIN, HIGH);
  delay(50);

  tagsInit();

  prefs.begin("tags", false);
  knownCount = prefs.getBytes("known", known, sizeof(known)) / sizeof(Known);
  Serial.println("Memorised tags: " + String(knownCount));

  for (int i = 0; i < NUM_READERS; i++)
  {
    readers[i]->PCD_Init();
    Serial.print("Reader " + String(i) + " version: ");
    MFRC522Debug::PCD_DumpVersionToSerial(*readers[i], Serial); // expect 0x91 or 0x92
    readers[i]->PCD_SetAntennaGain(GAIN_MASK[0]);
    applyTx(i); // PCD_Init resets the drive registers, so set them after it
    readers[i]->PCD_AntennaOff();
    fieldOn[i] = false;
  }
}

void shelfScanAll(void (*between)())
{
  runPendingWrite(); // writes run even while paused

  if (gcfg.paused)
  {
    // Freeze presence while paused so books do not time out and vanish from the page.
    static unsigned long lastTick = 0;
    unsigned long now = millis();
    if (lastTick)
      for (int i = 0; i < MAX_TAGS; i++)
        for (int r = 0; r < NUM_READERS; r++)
          tags[i].lastSeen[r] += now - lastTick;
    lastTick = now;
    if (between)
      between();
    delay(30);
    return;
  }

  unsigned long start = millis();
  for (int i = 0; i < MAX_TAGS; i++)
    memset(tags[i].hits, 0, sizeof(tags[i].hits));

  for (int r = 0; r < NUM_READERS; r++)
    scanReader(r, between);

  cycleMs = millis() - start;

  for (int i = 0; i < MAX_TAGS; i++)
  {
    Tag &t = tags[i];
    if (!t.used)
      continue;

    // Event log: tags appearing, disappearing, and being missed by a reader that can see them.
    for (int r = 0; r < NUM_READERS; r++)
    {
      bool vis = shelfReaderSees(i, r), was = t.visMask & (1 << r);
      if (vis && !was)
        logEvent("R" + String(r) + " + " + shelfTagLabel(i));
      else if (!vis && was)
        logEvent("R" + String(r) + " - " + shelfTagLabel(i));
      else if (vis && rcfg[r].enabled && t.hits[r] == 0)
        logEvent("R" + String(r) + " missed " + shelfTagLabel(i));
      t.visMask = vis ? (t.visMask | (1 << r)) : (t.visMask & ~(1 << r));
    }

    // Smooth the hit/miss history so one dropped read does not move a book.
    bool fresh = true;
    for (int r = 0; r < NUM_READERS; r++)
      if (t.strength[r] > 0)
        fresh = false;
    bool present = shelfTagPresent(i);
    for (int r = 0; r < NUM_READERS; r++)
    {
      float hit = (float)t.hits[r] / (status[r].sweeping ? GAIN_STEPS : 1);
      if (!present)
        t.strength[r] = 0;
      else
        t.strength[r] = fresh ? hit : 0.8f * t.strength[r] + 0.2f * hit;
    }
  }
}

bool shelfSetReader(int r, const String &key, int v)
{
  if (r < 0 || r >= NUM_READERS)
    return false;
  ReaderConfig &c = rcfg[r];
  if (key == "enabled")
    c.enabled = v;
  else if (key == "gain")
    c.gain = constrain(v, 0, GAIN_STEPS + 1);
  else if (key == "tx")
    c.tx = constrain(v, 0, 3);
  else if (key == "field")
    c.continuous = v;
  else
    return false;
  logEvent("R" + String(r) + " " + key + "=" + String(v));
  return true;
}

bool shelfSetGlobal(const String &key, int v)
{
  if (key == "paused")
    gcfg.paused = v;
  else if (key == "timeout")
    gcfg.presentTimeoutMs = constrain(v, 500, 60000);
  else if (key == "sweep")
    gcfg.sweepAbove = constrain(v, 0, 20);
  else if (key == "fallback")
    gcfg.knownFallback = v;
  else if (key == "settle")
    gcfg.settleMs = constrain(v, 0, 200);
  else if (key == "off")
    gcfg.offMs = constrain(v, 0, 200);
  else
    return false;
  logEvent(key + "=" + String(v));
  return true;
}

void shelfDefaults()
{
  for (int r = 0; r < NUM_READERS; r++)
    rcfg[r] = ReaderConfig();
  gcfg = ShelfConfig();
  logEvent("settings reset to defaults");
}

void shelfResetStats()
{
  for (int r = 0; r < NUM_READERS; r++)
    stats[r] = ReaderStats();
  for (int i = 0; i < MAX_TAGS; i++)
    memset(tags[i].reads, 0, sizeof(tags[i].reads));
  logEvent("stats reset");
}

const Tag &shelfTag(int i) { return tags[i]; }
const ReaderStatus &shelfReader(int r) { return status[r]; }
const ReaderStats &shelfStats(int r) { return stats[r]; }
const ReaderConfig &shelfReaderConfig(int r) { return rcfg[r]; }
const ShelfConfig &shelfConfig() { return gcfg; }
int shelfScanningReader() { return scanning; }
unsigned long shelfCycleMs() { return cycleMs; }
int shelfKnownCount() { return knownCount; }

void shelfPrintSummary()
{
  static unsigned long lastPrint = 0;
  if (millis() - lastPrint < 2000)
    return;
  lastPrint = millis();

  for (int r = 0; r < NUM_READERS; r++)
  {
    Serial.print("[R" + String(r) + (status[r].sweeping ? " sweep" : "") + "]");
    for (int i = 0; i < MAX_TAGS; i++)
      if (shelfReaderSees(i, r))
        Serial.print(" " + shelfTagLabel(i));
    Serial.print("  ");
  }
  Serial.println("(" + String(cycleMs) + " ms)");
}
