# Smart Shelf: progress report

Status as of 2026-12-15. Sections follow the four marked criteria: Project Progress, Problem Analysis, Concept Generation, Basic System Design.

**One-line summary:** a shelf that knows which book is in which slot. Each book carries one RFID tag, readers under the slots scan them, and an ESP32 hosts a live web dashboard on its own Wi-Fi network.

**How to read the evidence in this document.** *Verified on the bench* means we saw it happen on the hardware. *Built, not yet bench-tested* means the firmware compiles and the page was checked with sample data, but we have not run it on the shelf yet. We say which is which, because the second group is where the remaining risk is.

---

## 1. Project Progress (2 marks)

### Where the project is today

| Area | State | Evidence |
|---|---|---|
| Reading tags with the RC522 readers (NTAG stickers and Mifare Classic cards) | Working | Verified on the bench |
| Four readers sharing one SPI bus, scanned in turn | Working | Verified on the bench |
| Reading more than one tag per reader (anticollision, halting, retries) | Working, with limits (see section 2) | Verified on the bench |
| Receiver-gain sweep, to measure how close each tag is | Working | Verified on the bench |
| Remembering tag UIDs in flash and using them when a read is garbled | Built | Built, not yet bench-tested |
| Book record stored on the tag (book id plus checksum) | Built, reads verified | Reading verified on the bench |
| Writing the record to a tag from the web page | Built | Built, not yet bench-tested |
| Placement: which book is in which slot | Built (rewritten for the 4-slot design) | Built, not yet bench-tested |
| Dashboard: live shelf, library, stats, tag registration | Built | Checked with sample data in a browser |
| Diagnostics page: per-reader settings, statistics, tags in range, event log | Built | Checked with sample data in a browser |
| The ESP32 creates its own Wi-Fi network and hosts the site | Built | Built, not yet bench-tested |

### What changed along the way

1. **First design:** 5 readers, 8 usable slots, two tags per book (front and back). The tag a reader heard told us which side of it the book was on.
2. **Two tags on one book interfered with each other.** Details are in section 2.
3. **Current design:** one tag per book, on its back. One slot per reader, 4 slots in total. A book belongs to the reader that hears its tag best.
4. **Interface:** a plain dashboard for visitors. All debugging controls moved to a separate Diagnostics page.
5. **Connectivity:** the ESP32 first joined a home Wi-Fi network. It now makes its own, because the home network was unreliable for a demo (a `shelf.local` name lookup was being intercepted and answered with a "502 Bad Gateway" page).

### Still to do

- Bench-test everything marked "not yet bench-tested" above, starting with the access point and the placement logic.
- Settle the open decisions listed in section 3.
- Measure read range properly (section 4).

---

## 2. Problem Analysis (2 marks)

**The problem:** with tags and antennas this close together, a plain "read whatever is in front of the reader" approach is not reliable enough to name a book and a slot.

**Core assumption of the project:** a cheap RC522 reader can tell us which tagged book sits next to it. Most of our troubleshooting tested that assumption.

### Issues we met, what we found, and what we decided

| # | Issue | What we found | Decision or fix | Status |
|---|---|---|---|---|
| 1 | Layout misunderstood at the start | Software assumed `xx\|xx\|...` with 5 readers; the real shelf was `xb\|bb\|bb\|bb\|bx` | Corrected the slot mapping, then simplified to 4 slots | Closed |
| 2 | Two tags next to one reader: both unreadable, or only one appeared | Tags are not "turned off" by the other tag's presence. They couple to the field and to each other and detune the reader's antenna, and a halted tag still loads the field | Sweeping the reader gain and raising antenna drive helped only a little. **Offsetting the tag positions** (front high, back low) fixed it, but it was very finicky | Worked around |
| 3 | After many books were loaded, tags "glitched out" | Suspected detuning from the combined load of many tags | Added gain sweeping when a reader sees more than 3 tags | Partly addressed |
| 4 | Retries never happened after a garbled read | Bug in our scan loop: the silent poll that followed a failed select counted as a miss. In the protocol, tags that failed selection ignore the next wake-up request | Separate counters for silent polls and failures; use the wake-up-all command (WUPA) when the field stays on | Fixed |
| 5 | A garbled read gives no usable data | The tag answered but the reply failed the parity or CRC check | Remember UIDs in flash. If a read is garbled, select the known UID directly, which skips anticollision | Built, not yet bench-tested |
| 6 | A damaged sticker read from much less distance than the others | A torn antenna loop shortens range | Use undamaged tags; test each tag alone before using it | Closed |
| 7 | Two-tag book next to a reader: only the far tag read. Removing the near tag made the far one unreadable too | Antenna drive made no difference, so the tags were powered. It was a position and geometry problem. At 33 dB the far tag read and the near one did not | Gave up on two tags per book. **Decision: one tag per book** | Closed |
| 8 | A single Mifare card read **nothing at 48 dB**, one tag at 43 dB and at 38 dB | More receiver gain is not always better. A close tag overloads the receiver at maximum gain. We first suspected a collision, but a single card cannot collide | The scanner now tries the lower gains whenever maximum gain finds nothing | Fixed, not yet bench-tested |
| 9 | One reader stopped reading anything, even with a tag laid on it | Unknown. It recovered after the user reworked it and we do not know why. Probable causes: a loose connection, or the tag lying flat on the antenna (a very close tag can detune the reader) | Not resolved. See "Reader health" in section 3 | **Open** |
| 10 | `shelf.local` showed "502 Bad Gateway" | The ESP32 never sends that error. A proxy, VPN or browser feature was intercepting the `.local` name | The ESP32 now makes its own Wi-Fi network. The address is always `http://192.168.4.1` | Fixed, not yet bench-tested |

### Things we learned about the hardware

- **Receiver gain** (18 to 48 dB, five steps in use: 48, 43, 38, 33, 23) changes how well a reader *hears*. It is more useful as a measuring tool than as a "make it stronger" knob.
- **Antenna drive** changes the field itself but has only a modest effect.
- **Tag "strength"** in our software is the share of gain steps at which a reader read the tag. A tag right at the reader still reads at low gain, so it scores high.
- **Switching the field on and off** between scans can disturb tags. The diagnostics page can keep the field on continuously, so we can test whether the switching is a problem.

### Limits we accept for now

- Only 4 slots, one book per reader.
- Tags need a few millimetres of separation from the antenna. A tag lying flat on it may not read.
- Placement trusts signal strength between neighbouring readers, so a book between two readers is marked "check".

---

## 3. Concept Generation (2 marks)

### Options we considered

| Question | Options | Chosen | Why |
|---|---|---|---|
| How many tags per book? | Two (front and back) / one / mixed (thick books two, thin books one) | **One, on the back** | Two tags detune each other and the near tag was unreadable (issues 2 and 7). Mixed mode was built and later removed to keep the system simple |
| How do we find the slot? | Two-tag side logic / signal strength between neighbouring readers / one reader per slot | **One reader per slot** | Simplest and most robust. We lose slot density |
| How is a book identified? | Look up the tag's UID in a database / write the book id onto the tag | **Write the id onto the tag**, and also remember UIDs as a fallback | The shelf works with no server. A central database stays possible later |
| Where does the book catalogue live? | On the page / in code (`books.h`) | **In `books.h`** for now | Quickest for a prototype |
| Tag type | NTAG sticker / Mifare Classic card | **Both supported** | Both were used in tests. We have not compared them side by side |
| How do we handle interference? | Spacers / offset tag positions / lower antenna drive / gain sweeping / one tag per book | **One tag per book**, with gain sweeping as a measuring tool | Offsetting worked but was too finicky |
| How do people reach the page? | Home Wi-Fi with `shelf.local` / the ESP32's own network | **Own network** | No router, no name lookup, works anywhere |
| Interface | One page with everything / a friendly page plus a separate diagnostics page | **Separate Diagnostics page** | Visitors see a clean shelf; we keep every control |
| Alternative interface | Another design from a team member | **Tried, then removed** | We kept one dashboard so there is a single design to maintain |

### Not yet decided

| Open decision | Options | What would settle it |
|---|---|---|
| Final number of slots | Stay at 4 / return to 8 with two slots per reader | Measuring whether a reader can tell near from far reliably (section 4) |
| Tag type | NTAG or Mifare | Side-by-side range and interference test |
| Gain steps | Keep 48 dB / drop it | Bench results on overload (issue 8) |
| Book names | In `books.h` / editable on the page | How often the catalogue changes |
| Wi-Fi password and page security | Fixed in `config.h` / settable | Who will have access to the shelf |

### Future research and development

1. **Multiplexed antennas.** One reader chip drives one of several coils, chosen by an RF switch.
   - Unused coils must be left open or loaded so they do not steal power.
   - The coils need matched inductance, plus a matching network or coax between switch and coil.
   - It should remove the tag-to-tag problems at the source, because only one coil is on at a time.
2. **One reader board per slot,** with a chip-select decoder so a few pins can address many boards.
3. **Movable antennas** between books. We would lose the position of each antenna, so we would need a way to measure it.
4. **Range characterisation.** Measure read distance against gain, drive, tag type and tag position.
5. **Reader health monitor.** Detect a silent or disconnected reader (issue 9) and show it on the page.
6. **Central server.** Each reader reports how likely each tag is, and a server compares that against a database (the longer-term architecture we discussed).

---

## 4. Basic System Design (2 marks)

### Block diagram

```
   Phone or laptop
        |  Wi-Fi: network created by the ESP32, address http://192.168.4.1
        v
+---------------------------------------------+
| ESP32                                       |
|  net      Wi-Fi access point                |
|  web      pages + JSON API                  |
|  locate   book -> slot assignment           |
|  shelf    scan scheduler, gain sweep, stats |
|  tags     tag protocol, book record         |
|  flash    remembered tag UIDs               |
+----+---------+---------+---------+----------+
     | SPI + one chip-select per reader        (shared reset line)
   Reader 0  Reader 1  Reader 2  Reader 3
     |         |         |         |
   Slot 1    Slot 2    Slot 3    Slot 4       (one book per slot, tag on its back)
```

### Hardware

| Part | Detail |
|---|---|
| Controller | ESP32 dev board |
| Readers | 4 x MFRC522 (RC522) on one SPI bus, powered at 3.3 V. Chip-select pins 5, 17, 16, 4. Reset on pin 21 is shared by all |
| Tags | NTAG stickers or Mifare Classic cards, one per book, on the back |
| Spare | A fifth chip-select (pin 13) is reserved but not in use |

### Layout

```
|x|x|x|x     | = a reader, x = a book. Each book's tag is on its back (left face),
             so it sits against its slot's reader.
```

### Software modules (`src/`)

| File | Job |
|---|---|
| `tags.cpp` | Detect the tag type, read and write the book record |
| `shelf.cpp` | Scan every reader, sweep gain, track tag strength, remember UIDs, keep stats and an event log, run tag writes |
| `locate.cpp` | Assign each seen book to a reader slot |
| `web.cpp` | The dashboard, the diagnostics page and the JSON API |
| `net.cpp` | Starts the Wi-Fi network |
| `books.h`, `config.h` | The book list, and pins, Wi-Fi name and password, timings |

### Key mechanisms

- **Book record on the tag:** 16 bytes. Byte 0 is the version (1), bytes 1 to 4 are the book id, byte 5 is the side, byte 15 is an XOR checksum of the first 15 bytes. It lives in block 4 on Classic cards and in pages 4 to 7 on NTAG stickers.
- **Scan cycle** (one reader at a time): switch the field on, wait 10 ms, poll for tags, select each one, read its record, halt it, then repeat at several gain steps (48, 43, 38, 33 and 23 dB). The reader sweeps when it sees more than 3 tags, when the same book shows up on another reader, or when maximum gain finds nothing. The field is switched off between scans, which gives a 6 ms pause.
- **Tag strength:** the share of gain passes that read the tag, smoothed (weight 0.8 old, 0.2 new). A tag is "present" for at least 4 s after its last read.
- **Placement:** every seen book is given to a reader slot so that the total of (1 + strength) over all placed books is as high as possible, with a small bonus (0.1) for staying put. A book is flagged "check" if a second reader hears it nearly as well (within 0.15). Seen books with no free slot are listed as "Detected, not placed".
- **Limits:** 32 remembered tags, 16 books tracked at once.

### Web interface

| Page | Content |
|---|---|
| `/` Shelf | Live shelf with each book's colour, name and signal, a library of all books with their slot, three headline stats, and a panel to write a book id onto a tag |
| `/diagnostics` | Global settings, per-reader controls (gain, drive, continuous field, on/off), per-reader statistics, tags in range with their strength at each reader, and an event log |

JSON API used by the pages: `/api/shelf`, `/api/set`, `/api/write`, `/api/forget`, `/api/reset`, `/api/defaults`.

### Design limits and risks

- The write endpoint is not password protected. Anyone on the shelf's Wi-Fi can use it, so the network password matters.
- The shelf has not yet been run with all four slots filled and the new placement code.
- Read range depends on the tag, the position and the gain. We have not yet measured it.

### How to run it

1. Flash the firmware with PlatformIO.
2. Join the Wi-Fi network named in `config.h` (`AP_SSID`, `AP_PASS`).
3. Open `http://192.168.4.1`.
4. Edit `books.h` to name your books, then use "Register a tag" to write a book id onto each tag.
