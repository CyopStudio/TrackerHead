// M5Stack 8-Encoder Unit (U153, STM32F030) on I2C.
//
// From M5Stack's protocol document and their firmware source (not tried on a
// real unit yet):
// - A register is written, then read, as two separate messages. Without the
//   STOP in between (I2C_RDWR, the SMBus calls) the firmware would answer with
//   the data of the request before.
// - Each counter is read on its own, 4 bytes. Longer reads aren't served.
// - 0x61 tells which counters have changed (version 2 and up) and is cleared
//   by reading it. 0x62, all buttons in one byte, is not used: the firmware
//   builds it up bit by bit and an unlucky read shows pushes that aren't there.
#include "encoder_m5stack.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "log.h"

#define REG_COUNTER 0x00 // + 4 * encoder, int32, low byte first
#define REG_BUTTONS 0x50 // + encoder, 0 = pushed
#define REG_CHANGED 0x61
#define REG_LIGHTS 0x70  // + 3 * light, R G B; the ninth sits at the switch
#define REG_VERSION 0xFE
#define STATUS_LIGHT 8
#define MAX_FAILURES 10  // in a row, then it counts as gone

static m5_bus_t s_bus;
static uint8_t s_version;
static int s_turn;     // the counter that is read whether it changed or not
static int s_failures;
static uint8_t s_changed;

static bool get(uint8_t reg, uint8_t *data, int size)
{
    return s_bus.write(&reg, 1) && s_bus.read(data, size);
}

static bool get_counter(int i, int32_t *value)
{
    uint8_t b[4];
    if (!get((uint8_t)(REG_COUNTER + 4 * i), b, 4)) {
        return false;
    }
    *value = (int32_t)(b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24);
    return true;
}

bool m5_start(const m5_bus_t *bus)
{
    s_bus = *bus;
    s_turn = 0;
    s_failures = 0;
    s_changed = 0xFF;
    return get(REG_VERSION, &s_version, 1) && s_version != 0 && s_version != 0xFF;
}

static bool read_counters(encoder_state_t *state)
{
    if (s_version >= 2) {
        uint8_t changed;
        if (!get(REG_CHANGED, &changed, 1)) {
            return false;
        }
        s_changed |= changed; // kept until the counter has been read well
    } else {
        s_changed = 0xFF;
    }
    s_changed |= (uint8_t)(1u << s_turn);
    s_turn = (s_turn + 1) % ENCODERS;
    for (int i = 0; i < ENCODERS; i++) {
        if (!(s_changed & (1u << i))) {
            continue;
        }
        int32_t value, again;
        if (!get_counter(i, &value)) {
            return false;
        }
        if (value != state->count[i]) {
            // The Pi's I2C can misread a slow chip: believe it only twice.
            if (!get_counter(i, &again)) {
                return false;
            }
            const int64_t apart = (int64_t)again - value;
            if (apart > 2 || apart < -2) {
                continue; // tried again at the next reading
            }
            state->count[i] = again;
        }
        s_changed &= (uint8_t)~(1u << i);
    }
    return true;
}

static bool read_buttons(encoder_state_t *state)
{
    uint8_t up[ENCODERS];
    if (s_version >= 2) {
        if (!get(REG_BUTTONS, up, ENCODERS)) {
            return false;
        }
    } else {
        for (int i = 0; i < ENCODERS; i++) {
            if (!get((uint8_t)(REG_BUTTONS + i), &up[i], 1)) {
                return false;
            }
        }
    }
    uint8_t pushed = 0;
    for (int i = 0; i < ENCODERS; i++) {
        if (up[i] > 1) {
            return false; // misread
        }
        pushed |= (uint8_t)(!up[i] << i);
    }
    state->pushed = pushed;
    return true;
}

bool m5_read(encoder_state_t *state)
{
    const bool ok = read_buttons(state) && read_counters(state);
    s_failures = ok ? 0 : s_failures + 1;
    return s_failures < MAX_FAILURES;
}

bool m5_light(uint32_t rgb)
{
    const uint8_t msg[4] = { REG_LIGHTS + 3 * STATUS_LIGHT, (uint8_t)(rgb >> 16),
                             (uint8_t)(rgb >> 8), (uint8_t)rgb };
    return s_bus.write(msg, sizeof(msg));
}

// ---------------------------------------------------------------- the I2C bus

static int s_fd = -1;

static bool bus_write(const uint8_t *data, int size)
{
    return write(s_fd, data, (size_t)size) == size;
}

static bool bus_read(uint8_t *data, int size)
{
    return read(s_fd, data, (size_t)size) == size;
}

static void m5_close(void)
{
    if (s_fd >= 0) {
        close(s_fd);
        s_fd = -1;
    }
}

static bool m5_open(const char *i2c_device, int address)
{
    static int last_error;
    s_fd = open(i2c_device, O_RDWR | O_CLOEXEC);
    if (s_fd < 0) {
        if (errno != last_error) {
            last_error = errno;
            LOG("encoders: can't open %s: %s (is I2C switched on?)", i2c_device, strerror(errno));
        }
        return false;
    }
    last_error = 0;
    // A stuck bus must not hold up typing: 20 ms instead of a second, no retries.
    ioctl(s_fd, I2C_TIMEOUT, 2UL);
    ioctl(s_fd, I2C_RETRIES, 0UL);
    static const m5_bus_t bus = { bus_write, bus_read };
    if (ioctl(s_fd, I2C_SLAVE, (unsigned long)address) < 0 || !m5_start(&bus)) {
        m5_close();
        return false;
    }
    LOG("encoders: M5Stack unit found, firmware version %u", s_version);
    return true;
}

const encoder_driver_t encoder_m5stack = {
    .name = "M5Stack 8-Encoder Unit",
    .open = m5_open,
    .close = m5_close,
    .read = m5_read,
    .light = m5_light,
};
