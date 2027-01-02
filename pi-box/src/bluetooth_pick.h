// The Bluetooth service's list of devices, and which of them is the keyboard.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <systemd/sd-bus.h>

#define BT_PATH_MAX 96
#define BT_MAX_DEVICES 128
#define BT_MAX_MIDI 8
#define BT_NO_SIGNAL (-1000)

typedef struct {
    char path[BT_PATH_MAX];
    char name[64];
    char icon[32];
    uint16_t appearance; // set by Bluetooth LE devices
    bool hid;            // offers the keyboard / mouse service
    bool midi;           // offers Bluetooth LE MIDI
    bool paired, trusted, connected;
    int rssi; // BT_NO_SIGNAL = not seen in this search
} bt_device_t;

typedef struct {
    char adapter[BT_PATH_MAX]; // empty: none
    bool powered, discovering;
    bt_device_t devices[BT_MAX_DEVICES];
    int count;
    char midi[BT_MAX_MIDI][BT_PATH_MAX]; // where MIDI comes in, below its device's path
    int midi_count;
} bt_objects_t;

// Reads an answer of GetManagedObjects. Negative on an error.
int bt_read_objects(sd_bus_message *m, bt_objects_t *o);

bool bt_is_keyboard(const bt_device_t *d);
const bt_device_t *bt_paired_keyboard(const bt_objects_t *o); // a connected one first
const bt_device_t *bt_pick_keyboard(const bt_objects_t *o);   // to pair with, or NULL

bool bt_known_controller(const bt_device_t *d); // one that the person has added
const bt_device_t *bt_pick_controller(const bt_objects_t *o); // to add, or NULL
const char *bt_midi_path(const bt_objects_t *o, const bt_device_t *d); // or NULL
