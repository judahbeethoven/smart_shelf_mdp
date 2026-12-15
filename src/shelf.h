#pragma once
// The readers: scans every tag in range of each one. Knows nothing about slots, Wi-Fi or the web page.
#include <Arduino.h>
#include "config.h"
#include "tags.h"

struct Tag
{
  bool used = false;
  String uid;
  bool hasRecord = false; // true if a valid book record was decoded
  BookRecord book{0, 0};
  unsigned long lastSeen[NUM_READERS] = {};
  uint8_t everMask = 0;  // readers that have ever seen it
  uint8_t visMask = 0;   // readers that saw it recently, as of the last cycle (for the event log)
  uint8_t hits[NUM_READERS] = {}; // gain passes that read it in the current/last cycle
  uint32_t reads[NUM_READERS] = {}; // total reads since the stats were reset
  // 0..1, smoothed: share of a reader's gain passes that read it. A near tag survives low gain,
  // so when a reader sweeps, nearer tags score higher.
  float strength[NUM_READERS] = {};
};

constexpr int GAIN_STEPS = 5;
extern const int GAIN_DB[GAIN_STEPS]; // step 0 is maximum gain

// ---- Settings you can change from the web page (not saved: they reset on reboot) ----
struct ReaderConfig
{
  bool enabled = true;
  uint8_t gain = 0;       // 0 = auto (sweep when crowded), 1 = always sweep, 2.. = fixed at GAIN_DB[gain-2]
  uint8_t tx = BOOST_TX ? 3 : 1; // antenna drive: 0 low, 1 chip default, 2 high, 3 max
  bool continuous = false; // true = never switch this reader's field off, wake tags with WUPA instead
};

struct ShelfConfig
{
  bool paused = false;
  uint16_t presentTimeoutMs = PRESENT_TIMEOUT_MS;
  uint8_t sweepAbove = SWEEP_ABOVE_TAGS;
  bool knownFallback = true; // select memorised UIDs directly when replies are garbled
  uint8_t settleMs = 10;     // wait after switching a field on, before talking to tags
  uint8_t offMs = 6;         // wait after switching a field off
};

struct ReaderStatus
{
  int tagCount = 0;      // tags this reader currently sees
  bool sweeping = false; // did its last scan sweep the gain?
  int perGain[GAIN_STEPS] = {}; // tags read at each gain step of the last scan (-1 = step not run)
  int failed = 0;        // times in the last scan something answered but could not be read
};

struct ReaderStats // totals since the last reset
{
  uint32_t passes = 0;       // field-on passes (one per gain step)
  uint32_t answered = 0;     // requests that got any answer
  uint32_t collisions = 0;   // answers that reported several tags at once
  uint32_t selectFails = 0;  // answered, but the tag could not be selected
  uint32_t otherErrors = 0;  // answered with a damaged reply
  uint32_t tagReads = 0;     // successful tag reads (once per tag per pass)
  uint32_t fallbackReads = 0; // of those, reads that needed the memorised-UID fallback
  uint32_t scanMs = 0;       // duration of the last scan of this reader (includes serving the web page)
  char lastFail[28] = "";
};

void shelfInit();                       // reset line, init + version-check every reader
void shelfScanAll(void (*between)());   // one full cycle; calls between() between gain passes (may be nullptr)
const Tag &shelfTag(int i);             // 0..MAX_TAGS-1, check .used
bool shelfTagPresent(int i);            // seen by any reader recently
bool shelfReaderSees(int tag, int reader);
const ReaderStatus &shelfReader(int r);
const ReaderStats &shelfStats(int r);
const ReaderConfig &shelfReaderConfig(int r);
const ShelfConfig &shelfConfig();
bool shelfSetReader(int r, const String &key, int value); // enabled, gain, tx, field
bool shelfSetGlobal(const String &key, int value);        // paused, timeout, sweep, fallback, settle, off
// Readers that can hear a book for which this returns true always sweep their gain (the book's
// position depends on signal strength, which only a sweep measures).
void shelfSetSweepHint(bool (*wantsStrength)(uint32_t bookId));
bool shelfQueueWrite(int reader, uint32_t id, char side); // write a book record to the one tag in front of that reader
String shelfWriteMessage();                                // progress / result of the last write
void shelfForgetKnown();                                   // clear the memorised UIDs from flash
void shelfDefaults();
void shelfResetStats();
int shelfScanningReader();              // reader currently being scanned
unsigned long shelfCycleMs();           // duration of the last full cycle
int shelfKnownCount();                  // tags memorised in flash
String shelfTagLabel(int i);            // "#5F" or the UID
int shelfEventCount();
bool shelfEvent(int i, unsigned long &ms, String &text); // i = 0 is the newest
void shelfPrintSummary();               // one-line debug summary every ~2 s
