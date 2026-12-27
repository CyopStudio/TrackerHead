#include "hid_report.h"

#include <string.h>

#define PAGE_KEYBOARD 0x07
#define MAX_USAGES 16
#define MAX_REPORT_IDS 16
#define MAX_PUSH 4

typedef struct {
    uint32_t page;
    int32_t logical_min;
    uint32_t report_size;
    uint32_t report_count;
    uint8_t report_id;
} globals_t;

typedef struct {
    uint8_t id;
    uint32_t bits;
} offset_t;

static uint32_t *offset_for(offset_t *offsets, size_t *count, uint8_t id)
{
    for (size_t i = 0; i < *count; i++) {
        if (offsets[i].id == id) {
            return &offsets[i].bits;
        }
    }
    if (*count == MAX_REPORT_IDS) {
        return NULL;
    }
    offsets[*count] = (offset_t) { .id = id, .bits = 0 };
    return &offsets[(*count)++].bits;
}

static void add_field(hid_layout_t *layout, const hid_key_field_t *field)
{
    if (layout->count < HID_MAX_FIELDS) {
        layout->fields[layout->count++] = *field;
    }
}

void hid_layout_add(hid_layout_t *layout, uint8_t map_index, const uint8_t *desc, size_t len)
{
    globals_t g = { 0 };
    globals_t stack[MAX_PUSH];
    size_t depth = 0;
    offset_t offsets[MAX_REPORT_IDS];
    size_t offset_count = 0;
    // Local items: full usages (page << 16 | usage), cleared by each main item.
    uint32_t usages[MAX_USAGES];
    size_t usage_count = 0;
    uint32_t usage_min = 0;
    bool have_min = false;

    for (size_t pos = 0; pos < len;) {
        const uint8_t prefix = desc[pos++];
        if (prefix == 0xFE) { // long item: size, tag, data
            if (pos >= len) {
                return;
            }
            pos += 2 + (size_t)desc[pos];
            continue;
        }
        const size_t size = (prefix & 3) == 3 ? 4 : (prefix & 3);
        if (size > len - pos) {
            return;
        }
        uint32_t value = 0;
        for (size_t i = 0; i < size; i++) {
            value |= (uint32_t)desc[pos + i] << (8 * i);
        }
        int32_t svalue = (int32_t)value;
        if (size == 1) {
            svalue = (int8_t)value;
        } else if (size == 2) {
            svalue = (int16_t)value;
        }
        pos += size;
        // Usages of up to 2 bytes belong to the current usage page.
        const uint32_t usage = size == 4 ? value : (g.page << 16 | value);

        switch (prefix & 0xFC) {
        case 0x04: g.page = value; break;
        case 0x14: g.logical_min = svalue; break;
        case 0x74: g.report_size = value; break;
        case 0x94: g.report_count = value; break;
        case 0x84: g.report_id = (uint8_t)value; break;
        case 0xA4:
            if (depth < MAX_PUSH) {
                stack[depth++] = g;
            }
            break;
        case 0xB4:
            if (depth > 0) {
                g = stack[--depth];
            }
            break;
        case 0x08:
            if (usage_count < MAX_USAGES) {
                usages[usage_count++] = usage;
            }
            break;
        case 0x18:
            usage_min = usage;
            have_min = true;
            break;
        case 0x80: { // Input
            uint32_t *offset = offset_for(offsets, &offset_count, g.report_id);
            if (offset == NULL || g.report_size > 32 || g.report_count > 1024 ||
                *offset + g.report_size * g.report_count > UINT16_MAX) {
                return;
            }
            const bool constant = value & 1;
            const bool variable = value & 2;
            hid_key_field_t f = {
                .map_index = map_index,
                .report_id = g.report_id,
                .is_array = !variable,
                .bit_size = (uint8_t)g.report_size,
                .bit_offset = (uint16_t)*offset,
                .count = (uint16_t)g.report_count,
                .logical_min = g.logical_min,
            };
            if (!constant && g.report_size > 0) {
                if (have_min) {
                    if (usage_min >> 16 == PAGE_KEYBOARD) {
                        f.usage_min = (uint16_t)usage_min;
                        add_field(layout, &f);
                    }
                } else if (variable) { // usages listed one by one
                    f.count = 1;
                    for (size_t i = 0; i < usage_count && i < g.report_count; i++) {
                        if (usages[i] >> 16 == PAGE_KEYBOARD) {
                            f.usage_min = (uint16_t)usages[i];
                            f.bit_offset = (uint16_t)(*offset + i * g.report_size);
                            add_field(layout, &f);
                        }
                    }
                }
            }
            *offset += g.report_size * g.report_count;
            usage_count = 0;
            have_min = false;
            break;
        }
        case 0x90: // Output
        case 0xB0: // Feature
        case 0xA0: // Collection
        case 0xC0: // End collection
            usage_count = 0;
            have_min = false;
            break;
        default:
            break;
        }
    }
}

static uint32_t read_bits(const uint8_t *data, size_t bit, size_t size)
{
    uint32_t v = 0;
    for (size_t i = 0; i < size; i++, bit++) {
        v |= (uint32_t)(data[bit >> 3] >> (bit & 7) & 1) << i;
    }
    return v;
}

hid_report_result_t hid_report_keys(const hid_layout_t *layout, uint8_t map_index,
                                    uint8_t report_id, const uint8_t *data, size_t len,
                                    hid_keys_t *keys)
{
    bool found = false;
    memset(keys, 0, sizeof(*keys));
    for (size_t i = 0; i < layout->count; i++) {
        const hid_key_field_t *f = &layout->fields[i];
        if (f->map_index != map_index || f->report_id != report_id) {
            continue;
        }
        found = true;
        for (size_t n = 0; n < f->count; n++) {
            const size_t bit = f->bit_offset + n * f->bit_size;
            if (bit + f->bit_size > len * 8) {
                break; // a short report: the rest is not pressed
            }
            const uint32_t v = read_bits(data, bit, f->bit_size);
            int64_t usage;
            if (f->is_array) {
                usage = (int64_t)v - f->logical_min + f->usage_min;
                if (usage >= 1 && usage <= 3) { // rollover / POST fail / undefined error
                    return HID_REPORT_ROLLOVER;
                }
            } else {
                usage = v ? (int64_t)f->usage_min + (int64_t)n : 0;
            }
            if (usage > 3 && usage <= 0xFF) {
                hid_keys_set(keys, (uint8_t)usage);
            }
        }
    }
    return found ? HID_REPORT_KEYS : HID_REPORT_NOT_KEYS;
}

bool hid_state_update(hid_state_t *state, const hid_layout_t *layout, uint8_t map_index,
                      uint8_t report_id, const uint8_t *data, size_t len, hid_keys_t *all)
{
    hid_keys_t keys;
    if (hid_report_keys(layout, map_index, report_id, data, len, &keys) != HID_REPORT_KEYS) {
        return false;
    }
    size_t i = 0;
    while (i < state->count && (state->reports[i].map_index != map_index ||
                                state->reports[i].report_id != report_id)) {
        i++;
    }
    if (i == HID_MAX_KEY_REPORTS) {
        return false;
    }
    if (i == state->count) {
        state->count++;
    }
    state->reports[i].map_index = map_index;
    state->reports[i].report_id = report_id;
    state->reports[i].keys = keys;

    memset(all, 0, sizeof(*all));
    for (i = 0; i < state->count; i++) {
        for (size_t b = 0; b < sizeof(all->bits); b++) {
            all->bits[b] |= state->reports[i].keys.bits[b];
        }
    }
    return true;
}
