#include "locate.h"
#include "shelf.h"

constexpr int MAX_BOOKS = 16;
constexpr int MASKS = 1 << NUM_SLOTS;
constexpr float STAY_BONUS = 0.1f; // favour a book's current slot, to stop flapping
constexpr float UNSURE_MARGIN = 0.15f;
static_assert(NUM_SLOTS == NUM_READERS, "one slot per reader");

static int32_t slotBook[NUM_SLOTS];
static bool slotUnsure[NUM_SLOTS];
static float slotSignal[NUM_SLOTS];
static uint32_t unplaced[MAX_BOOKS];
static int unplacedCount = 0;
static bool started = false;

// Best one-book-per-slot assignment, by dynamic programming over the set of used slots.
void locateUpdate()
{
  if (!started)
  {
    for (int s = 0; s < NUM_SLOTS; s++)
      slotBook[s] = -1;
    started = true;
  }

  uint32_t ids[MAX_BOOKS];
  float score[MAX_BOOKS][NUM_SLOTS] = {}; // how strongly reader s hears book b
  int n = 0;

  for (int i = 0; i < MAX_TAGS; i++)
  {
    const Tag &t = shelfTag(i);
    if (!t.used || !t.hasRecord || !shelfTagPresent(i))
      continue;
    int b = 0;
    while (b < n && ids[b] != t.book.id)
      b++;
    if (b == n)
    {
      if (n == MAX_BOOKS)
        continue;
      ids[n++] = t.book.id;
    }
    for (int s = 0; s < NUM_SLOTS; s++)
      score[b][s] = max(score[b][s], t.strength[s]);
  }

  static float best[MASKS], next[MASKS];
  static int8_t choice[MAX_BOOKS][MASKS]; // slot given to book b to reach this mask, -1 = unplaced

  for (int m = 0; m < MASKS; m++)
    best[m] = m ? -1e9f : 0;

  for (int b = 0; b < n; b++)
  {
    for (int m = 0; m < MASKS; m++)
    {
      next[m] = best[m]; // leave this book unplaced
      choice[b][m] = -1;
    }
    for (int s = 0; s < NUM_SLOTS; s++)
    {
      if (score[b][s] <= 0)
        continue;
      // The 1 makes placing every book matter more than any difference in signal.
      float value = 1 + score[b][s] + (slotBook[s] == (int32_t)ids[b] ? STAY_BONUS : 0);
      for (int m = 0; m < MASKS; m++)
      {
        int to = m | (1 << s);
        if (to != m && best[m] + value > next[to])
        {
          next[to] = best[m] + value;
          choice[b][to] = s;
        }
      }
    }
    memcpy(best, next, sizeof(best));
  }

  int mask = 0;
  for (int m = 1; m < MASKS; m++)
    if (best[m] > best[mask])
      mask = m;

  for (int s = 0; s < NUM_SLOTS; s++)
  {
    slotBook[s] = -1;
    slotUnsure[s] = false;
    slotSignal[s] = 0;
  }
  unplacedCount = 0;
  for (int b = n - 1; b >= 0; b--)
  {
    int s = choice[b][mask];
    if (s < 0)
    {
      unplaced[unplacedCount++] = ids[b];
      continue;
    }
    slotBook[s] = ids[b];
    slotSignal[s] = score[b][s];
    mask &= ~(1 << s);
    for (int other = 0; other < NUM_SLOTS; other++)
      if (other != s && score[b][other] > 0 && score[b][other] > score[b][s] - UNSURE_MARGIN)
        slotUnsure[s] = true;
  }
}

int32_t locateBookInSlot(int slot) { return started ? slotBook[slot] : -1; }
bool locateUnsure(int slot) { return slotUnsure[slot]; }
float locateSignal(int slot) { return slotSignal[slot]; }
int locateUnplacedCount() { return unplacedCount; }
uint32_t locateUnplaced(int i) { return unplaced[i]; }
