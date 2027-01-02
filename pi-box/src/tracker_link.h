// What the Tracker's Config menu asks and tells the box, in SysEx messages that
// come in on the USB cable. The same messages are in tracker-cycles
// (tidal/editor/box_link.h): change both or neither. The box only answers.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    LINK_NOTHING,
    LINK_ASK, // wants link_answer()
    LINK_WIFI_OFF,
    LINK_WIFI_ON,
    LINK_PAIR,
    LINK_POWER_OFF,
    LINK_ADD_CONTROLLER,
    LINK_FORGET_CONTROLLERS,
} link_command_t;

typedef struct {
    uint8_t message[8];
    int size; // 0 = not in a message, or in one that isn't for the box
} link_t;

// The next byte of MIDI from the Tracker, whatever it is.
link_command_t link_feed(link_t *l, uint8_t byte);

#define LINK_ANSWER_MAX 104
// The answer to LINK_ASK. Returns its size. Texts are cut at 23 characters, and
// what isn't ASCII becomes "?".
size_t link_answer(uint8_t out[LINK_ANSWER_MAX], bool wifi, const char *version, const char *keyboard,
                   const char *network, const char *controllers);
