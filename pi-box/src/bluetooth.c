#include "bluetooth.h"

#include <stdio.h>
#include <string.h>
#include <systemd/sd-bus.h>

#include "bluetooth_pick.h"
#include "log.h"

#define BLUEZ "org.bluez"
#define ADAPTER "org.bluez.Adapter1"
#define DEVICE "org.bluez.Device1"
#define AGENT_PATH "/trackerhead/agent"
#define LOOK_MS 1000        // how often the service is asked for its devices
#define RECONNECT_MS 15000  // it reconnects by itself as a rule; this is the spare
#define PAIR_TIMEOUT_US (60 * 1000000ull)

static sd_bus *s_bus;
static uint32_t s_look_at;
static bool s_looking; // waiting for the answer
static bool s_agent;
static bool s_searching;
static uint32_t s_searching_since;
static bool s_busy; // pairing or connecting
static bool s_pairing;
static bool s_forget;
static uint32_t s_connect_at;
static uint32_t s_now;
static char s_adapter[BT_PATH_MAX];
static bluetooth_status_t s_status;

bluetooth_status_t bluetooth_status(void)
{
    return s_status;
}

void bluetooth_forget(void)
{
    s_forget = true;
}

static bool after(uint32_t now, uint32_t at)
{
    return (int32_t)(now - at) >= 0;
}

static const char *error_text(sd_bus_message *m)
{
    const sd_bus_error *e = sd_bus_message_get_error(m);
    return !e ? "?" : e->message && *e->message ? e->message : e->name;
}

// ---------------------------------------------------------------- requests
// None of them wait: typing goes on meanwhile.

static int log_failure(sd_bus_message *m, void *what, sd_bus_error *err)
{
    (void)err;
    if (sd_bus_message_is_method_error(m, NULL)) {
        LOG("bluetooth: %s: %s", (const char *)what, error_text(m));
    }
    return 0;
}

static void call(const char *path, const char *interface, const char *method, const char *what)
{
    sd_bus_call_method_async(s_bus, NULL, BLUEZ, path, interface, method, log_failure,
                             (void *)what, NULL);
}

static void set_true(const char *path, const char *interface, const char *property)
{
    sd_bus_call_method_async(s_bus, NULL, BLUEZ, path, "org.freedesktop.DBus.Properties", "Set",
                             log_failure, (void *)property, "ssv", interface, property, "b", 1);
}

static void remove_device(const char *path)
{
    sd_bus_call_method_async(s_bus, NULL, BLUEZ, s_adapter, ADAPTER, "RemoveDevice", log_failure,
                             (void *)"forget", "o", path);
}

static int connected(sd_bus_message *m, void *data, sd_bus_error *err)
{
    (void)data;
    (void)err;
    s_busy = false;
    s_connect_at = s_now + RECONNECT_MS;
    // A keyboard that sleeps or is off ends here too, so nothing is logged.
    if (!sd_bus_message_is_method_error(m, NULL)) {
        LOG("bluetooth: keyboard connected");
    }
    return 0;
}

static bool call_slow(const char *path, const char *method, sd_bus_message_handler_t done)
{
    sd_bus_message *m = NULL;
    int r = sd_bus_message_new_method_call(s_bus, &m, BLUEZ, path, DEVICE, method);
    if (r >= 0) {
        r = sd_bus_call_async(s_bus, NULL, m, done, NULL, PAIR_TIMEOUT_US);
    }
    sd_bus_message_unref(m);
    s_busy = r >= 0;
    return s_busy;
}

static char s_pair_path[BT_PATH_MAX];

static int paired(sd_bus_message *m, void *data, sd_bus_error *err)
{
    (void)data;
    (void)err;
    s_busy = s_pairing = false;
    if (sd_bus_message_is_method_error(m, NULL)) {
        LOG("bluetooth: pairing failed: %s. Searching again", error_text(m));
        remove_device(s_pair_path); // starts clean the next time
        return 0;
    }
    LOG("bluetooth: paired");
    set_true(s_pair_path, DEVICE, "Trusted"); // may connect by itself from now on
    call_slow(s_pair_path, "Connect", connected);
    return 0;
}

// ---------------------------------------------------------------- the agent
// Answers the service's questions while pairing. The box has no screen or
// keys, so there is nothing to compare. Nobody else can pair with it.

static int agent_ok(sd_bus_message *m, void *data, sd_bus_error *err)
{
    (void)data;
    if (!s_pairing) {
        return sd_bus_error_set(err, "org.bluez.Error.Rejected", "not pairing");
    }
    return sd_bus_reply_method_return(m, NULL);
}

static int agent_done(sd_bus_message *m, void *data, sd_bus_error *err)
{
    (void)data;
    (void)err;
    return sd_bus_reply_method_return(m, NULL);
}

static int agent_pin(sd_bus_message *m, void *data, sd_bus_error *err)
{
    (void)data;
    if (!s_pairing) {
        return sd_bus_error_set(err, "org.bluez.Error.Rejected", "not pairing");
    }
    LOG("bluetooth: the keyboard wants a PIN: type 0000 and Enter on it");
    return sd_bus_reply_method_return(m, "s", "0000");
}

static const sd_bus_vtable kAgent[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("Release", "", "", agent_done, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Cancel", "", "", agent_done, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("RequestPinCode", "o", "s", agent_pin, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("RequestConfirmation", "ou", "", agent_ok, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("RequestAuthorization", "o", "", agent_ok, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("AuthorizeService", "os", "", agent_ok, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END,
};

static void register_agent(void)
{
    sd_bus_call_method_async(s_bus, NULL, BLUEZ, "/org/bluez", "org.bluez.AgentManager1",
                             "RegisterAgent", log_failure, (void *)"agent", "os", AGENT_PATH,
                             "NoInputNoOutput");
    sd_bus_call_method_async(s_bus, NULL, BLUEZ, "/org/bluez", "org.bluez.AgentManager1",
                             "RequestDefaultAgent", log_failure, (void *)"agent", "o", AGENT_PATH);
    s_agent = true;
}

// ---------------------------------------------------------------- what to do

static void search(void)
{
    if (!s_searching) {
        LOG("bluetooth: searching, put the keyboard in Bluetooth pairing mode");
        call(s_adapter, ADAPTER, "StartDiscovery", "search");
        s_searching = true;
        s_searching_since = s_now;
    }
}

static void stop_search(void)
{
    if (s_searching) {
        call(s_adapter, ADAPTER, "StopDiscovery", "stop searching");
        s_searching = false;
    }
}

static void act(const bt_objects_t *o)
{
    if (!o->adapter[0]) {
        s_status = BLUETOOTH_OFF;
        return;
    }
    snprintf(s_adapter, sizeof(s_adapter), "%s", o->adapter);
    if (!o->powered) {
        s_status = BLUETOOTH_OFF;
        s_searching = false;
        set_true(s_adapter, ADAPTER, "Powered");
        return;
    }
    if (!s_agent) {
        register_agent();
    }
    if (s_busy) {
        return;
    }
    if (s_forget) {
        s_forget = false;
        for (int i = 0; i < o->count; i++) {
            if (o->devices[i].paired && bt_is_keyboard(&o->devices[i])) {
                LOG("bluetooth: forgetting %s", o->devices[i].name);
                remove_device(o->devices[i].path);
            }
        }
        return;
    }
    const bt_device_t *mine = bt_paired_keyboard(o);
    if (mine) {
        stop_search();
        if (!mine->trusted) {
            set_true(mine->path, DEVICE, "Trusted");
        }
        s_status = mine->connected ? BLUETOOTH_CONNECTED : BLUETOOTH_WAITING;
        if (mine->connected) {
            s_connect_at = s_now + RECONNECT_MS;
        } else if (after(s_now, s_connect_at)) {
            call_slow(mine->path, "Connect", connected);
        }
        return;
    }
    s_status = BLUETOOTH_SEARCHING;
    s_connect_at = s_now;
    if (s_searching && !o->discovering && after(s_now, s_searching_since + 5000)) {
        s_searching = false; // the service has stopped it
    }
    search();
    const bt_device_t *found = bt_pick_keyboard(o);
    // A little patience, so that the best of several is taken.
    if (found && after(s_now, s_searching_since + 2000)) {
        LOG("bluetooth: pairing with %s (%s, signal %d)", found->name, found->path, found->rssi);
        stop_search();
        snprintf(s_pair_path, sizeof(s_pair_path), "%s", found->path);
        s_pairing = call_slow(found->path, "Pair", paired);
    }
}

// ---------------------------------------------------------------- the service

static int got_objects(sd_bus_message *m, void *data, sd_bus_error *err)
{
    (void)data;
    (void)err;
    static bool complained;
    s_looking = false;
    if (sd_bus_message_is_method_error(m, NULL)) {
        if (!complained) {
            complained = true;
            LOG("bluetooth: no Bluetooth service yet: %s", error_text(m));
        }
        s_status = BLUETOOTH_OFF;
        return 0;
    }
    complained = false;
    static bt_objects_t objects;
    const int r = bt_read_objects(m, &objects);
    if (r < 0) {
        LOG("bluetooth: can't read the device list: %s", strerror(-r));
        return 0;
    }
    act(&objects);
    return 0;
}

// The service has (re)started: it knows nothing of us.
static int owner_changed(sd_bus_message *m, void *data, sd_bus_error *err)
{
    (void)m;
    (void)data;
    (void)err;
    s_agent = s_searching = false;
    return 0;
}

static void close_bus(void)
{
    // Requests that were on their way never get an answer now.
    s_bus = sd_bus_close_unref(s_bus);
    s_looking = s_agent = s_searching = s_busy = s_pairing = false;
    s_status = BLUETOOTH_OFF;
}

static bool open_bus(void)
{
    static int last_error;
    int r = sd_bus_open_system(&s_bus);
    if (r >= 0) {
        r = sd_bus_add_object_vtable(s_bus, NULL, AGENT_PATH, "org.bluez.Agent1", kAgent, NULL);
    }
    if (r >= 0) {
        r = sd_bus_add_match_async(s_bus, NULL,
                                   "type='signal',sender='org.freedesktop.DBus',"
                                   "interface='org.freedesktop.DBus',member='NameOwnerChanged',"
                                   "arg0='" BLUEZ "'",
                                   owner_changed, NULL, NULL);
    }
    if (r < 0) {
        if (r != last_error) {
            LOG("bluetooth: no D-Bus: %s", strerror(-r));
        }
        last_error = r;
        close_bus();
        return false;
    }
    last_error = 0;
    return true;
}

uint32_t bluetooth_run(uint32_t now_ms)
{
    static bool started;
    s_now = now_ms;
    if (!started) {
        started = true;
        s_look_at = now_ms;
        s_connect_at = now_ms + 5000; // the service gets the first try
    }
    if (!s_bus && (!after(now_ms, s_look_at) || !open_bus())) {
        if (after(now_ms, s_look_at)) {
            s_look_at = now_ms + LOOK_MS;
        }
        return s_look_at - now_ms;
    }
    for (int r = 1; r > 0;) {
        r = sd_bus_process(s_bus, NULL);
        if (r < 0) {
            LOG("bluetooth: D-Bus has gone: %s", strerror(-r));
            close_bus();
            s_look_at = now_ms + LOOK_MS;
            return LOOK_MS;
        }
    }
    if (!s_looking && after(now_ms, s_look_at)) {
        s_look_at = now_ms + LOOK_MS;
        s_looking = sd_bus_call_method_async(s_bus, NULL, BLUEZ, "/",
                                             "org.freedesktop.DBus.ObjectManager",
                                             "GetManagedObjects", got_objects, NULL, NULL) >= 0;
        sd_bus_flush(s_bus);
    }
    return after(now_ms, s_look_at) ? LOOK_MS : s_look_at - now_ms;
}

struct pollfd bluetooth_poll_fd(void)
{
    struct pollfd p = { .fd = -1 };
    if (s_bus) {
        p.fd = sd_bus_get_fd(s_bus);
        const int events = sd_bus_get_events(s_bus);
        p.events = (short)(events < 0 ? POLLIN : events);
    }
    return p;
}
