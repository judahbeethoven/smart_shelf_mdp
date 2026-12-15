#pragma once
// Turns "how strongly each reader hears each book" into "which book is in which slot".
// There is one slot per reader (see config.h): a book goes to the reader that hears it best.
#include <Arduino.h>
#include "config.h"

void locateUpdate(); // call after every shelfScanAll()

int32_t locateBookInSlot(int slot); // book id, or -1
bool locateUnsure(int slot);        // another reader hears this book nearly as well
float locateSignal(int slot);       // signal strength (0..1) of the book placed there
int locateUnplacedCount();
uint32_t locateUnplaced(int i);     // books that are seen but have no free slot that fits
