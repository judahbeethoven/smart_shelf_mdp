#pragma once
#include <Arduino.h>

// ---------- The shelf's own Wi-Fi network ----------
// Join this network from a phone or laptop, then open http://192.168.4.1
constexpr const char *AP_SSID = "SmartShelf";
constexpr const char *AP_PASS = "smartshelf"; // at least 8 characters; change it

// ---------- Shelf ----------
constexpr int RST_PIN = 21;     // shared reset line for all readers
constexpr int NUM_READERS = 4;  // must match the number of readers in shelf.cpp
constexpr int NUM_SLOTS = NUM_READERS; // one book slot per reader
// Layout, left to right:  |b |b |b |b   (| = reader, b = book slot)
// Each book has one tag on its back (its left face), so the tag sits against its slot's reader.
constexpr int MAX_TAGS = 32;    // tags remembered at once (each book has a front and a back tag)

// ---------- Scanning ----------
constexpr bool BOOST_TX = true;                    // drive the antennas at the chip's maximum; false = chip default
constexpr int SWEEP_ABOVE_TAGS = 3;                // a reader seeing more tags than this also sweeps its gain
constexpr unsigned long PRESENT_TIMEOUT_MS = 4000; // minimum time a tag stays "present" after its last read
