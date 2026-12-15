#pragma once
// YOUR BOOK LIST. Edit names and colours here.
// 'id' is the number written on the book's tags; 'color' is any CSS colour ("#c0392b", "teal", ...).
// The last number ('tags') is no longer used: every book has one tag on its back.
#include <stdint.h>

struct BookInfo
{
  uint32_t id;
  const char *name;
  const char *color;
  uint8_t tags;
};

static const BookInfo BOOKS[] = {
    {1, "Book One", "#c0392b", 2},
    {2, "Book Two", "#d35400", 1},
    {3, "Book Three", "#f1c40f", 2},
    {4, "Book Four", "#27ae60", 2},
    {5, "Book Five", "#16a085", 1},
    {6, "Book Six", "#2980b9", 2},
    {7, "Book Seven", "#34495e", 2},
    {8, "Book Eight", "#8e44ad", 2},
    {9, "Book Nine", "#e84393", 2},
    {10, "Book Ten", "#7f8c8d", 2},
};
