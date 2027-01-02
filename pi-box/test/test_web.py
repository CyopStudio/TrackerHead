"""Tests of the settings page's server. The commands it runs are pretend ones
that only write down what they were asked. Run by make -C pi-box/test."""
import base64
import http.client
import importlib.machinery
import importlib.util
import io
import json
import os
import shutil
import sys
import tempfile
import threading
import time
import unittest
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
INSTALL = os.path.join(HERE, "..", "install")
ROOT = tempfile.mkdtemp()
os.environ["TRACKERHEAD_ROOT"] = ROOT
os.environ["TRACKERHEAD_BOX"] = os.path.abspath(sys.argv.pop(1))
for folder in ("etc", "run/trackerhead", "var/lib/trackerhead", "usr/local/lib/trackerhead"):
    os.makedirs(os.path.join(ROOT, folder))

loader = importlib.machinery.SourceFileLoader("web", os.path.join(INSTALL, "trackerhead-web"))
sys.dont_write_bytecode = True
web = importlib.util.module_from_spec(importlib.util.spec_from_loader("web", loader))
loader.exec_module(web)
web.VERSION = "1"
CALLS = []
ANSWERS = {}
real_run = web.run


def fake_run(*command, timeout=20):
    CALLS.append(command)
    for start, answer in ANSWERS.items():
        if " ".join(command).startswith(start):
            if isinstance(answer, Exception):
                raise answer
            return answer
    return ""


web.run = fake_run
web.log = lambda text: None


def make_zip(files):
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as archive:
        for name, data in files.items():
            archive.writestr(name, data)
    return out.getvalue()


PROGRAM = b"\x7fELF\x02" + bytes(13) + b"\xb7\x00" + bytes(50)
GOOD = {"trackerhead/install.sh": "x", "trackerhead/trackerhead-box": PROGRAM,
        "trackerhead/trackerhead-web": "x", "trackerhead/page.html": "x"}


class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.server = web.Server(("127.0.0.1", 0), web.Page)
        threading.Thread(target=cls.server.serve_forever, daemon=True).start()

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()
        shutil.rmtree(ROOT)

    def setUp(self):
        shutil.copy(os.path.join(INSTALL, "trackerhead.conf"), web.CONF)
        shutil.copy(os.path.join(INSTALL, "page.html"), web.LIB)
        web.write(web.PASSWORD, "secret-123\n", 0o600)
        CALLS.clear()
        ANSWERS.clear()

    def ask(self, method, path, body=None, password="secret-123", mark=True):
        connection = http.client.HTTPConnection("127.0.0.1", self.server.server_port, timeout=10)
        headers = {}
        if password is not None:
            headers["Authorization"] = "Basic " + base64.b64encode(f"x:{password}".encode()).decode()
        if mark:
            headers["X-TrackerHead"] = "1"
        if body is not None and not isinstance(body, bytes):
            body = json.dumps(body).encode()
        connection.request(method, path, body, headers)
        answer = connection.getresponse()
        data = answer.read()
        connection.close()
        return answer.status, data

    def test_password(self):
        self.assertEqual(self.ask("GET", "/", password=None)[0], 401)
        self.assertEqual(self.ask("GET", "/state", password="wrong")[0], 401)
        self.assertEqual(self.ask("POST", "/action", {"do": "shutdown"}, password=None)[0], 401)
        self.assertEqual(self.ask("GET", "/")[0], 200)
        os.remove(web.PASSWORD)  # no password must not mean that an empty one is right
        self.assertEqual(self.ask("GET", "/", password="")[0], 401)
        self.assertEqual(CALLS, [])

    def test_other_websites(self):
        self.assertEqual(self.ask("POST", "/settings", {"mode": "ce"}, mark=False)[0], 403)
        self.assertEqual(self.ask("GET", "/../etc/trackerhead-password")[0], 404)
        self.assertEqual(CALLS, [])

    def test_settings(self):
        web.write(web.CONF, "# mine\nrepeat_delay_ms = 250  \nmode = cycles\nmode = cycles\n")
        bank = "Mine: 7 - 1 - - - - -"
        self.assertEqual(self.ask("POST", "/settings", {"mode": "ce", "ce_bank5": bank})[0], 200)
        self.assertEqual(web.read(web.CONF), f"# mine\nrepeat_delay_ms = 250  \nmode = ce\nce_bank5 = {bank}\n")
        self.assertEqual(CALLS, [("systemctl", "restart", "trackerhead")])
        state = json.loads(self.ask("GET", "/state")[1])
        self.assertEqual(state["settings"]["ce_bank5"], bank)
        self.assertEqual(state["settings"]["repeat_delay_ms"], "250")
        self.assertEqual(self.ask("POST", "/settings", {"ce_bank5": ""})[0], 200)

        before = web.read(web.CONF)
        for wrong in ({"mode": "bad"}, {"mode": "ce\nlog_midi = 1"}, {"nonsense": "1"}, {"ce_channel": 3},
                      {"ce_channel": "17"}, {"ce_bank1": "A: 200 - - - - - - -"}, {"encoders": "m5stack # x"}, [1]):
            self.assertEqual(self.ask("POST", "/settings", wrong)[0], 400, wrong)
        self.assertEqual(self.ask("POST", "/settings", b"junk")[0], 400)
        self.assertEqual(web.read(web.CONF), before)

    def test_actions(self):
        self.assertEqual(self.ask("POST", "/action", {"do": "forget"})[0], 200)
        self.assertEqual(CALLS, [("systemctl", "kill", "-s", "USR2", "trackerhead")])
        self.assertEqual(self.ask("POST", "/action", {"do": "reboot; rm"})[0], 400)

    def test_update(self):
        self.assertEqual(self.ask("POST", "/update", make_zip(GOOD))[0], 200)
        self.assertEqual(CALLS[0][:1], ("systemd-run",))
        self.assertEqual(len(os.listdir(web.WORK + "/update")), 4)
        CALLS.clear()
        whole = make_zip(GOOD)
        bad = [b"junk", whole[:len(whole) // 2], make_zip({"trackerhead/install.sh": "x"}),
               make_zip({**GOOD, "trackerhead/../../x": "x"}), make_zip({**GOOD, "/etc/x": "x"}),
               make_zip({**GOOD, "trackerhead/trackerhead-box": b"\x7fELF\x02" + bytes(13) + b"\x3e\x00"}),
               whole.replace(PROGRAM, PROGRAM[:-1] + b"!", 1)]
        for data in bad:
            self.assertEqual(self.ask("POST", "/update", data)[0], 400)
        self.assertEqual(CALLS, [])

    def test_switch(self):
        wifi = web.Wifi()
        self.assertFalse(wifi.follow_switch())  # no status yet: nothing is touched
        web.write(web.STATUS, "mode = ce\n")     # from a box program before 0.4.0
        self.assertFalse(wifi.follow_switch())
        self.assertEqual(CALLS, [])
        web.write(web.STATUS, "wifi = on\n")
        self.assertTrue(wifi.follow_switch())   # may have been left off
        self.assertFalse(wifi.follow_switch())
        web.write(web.STATUS, "wifi = off\n")
        ANSWERS["nmcli radio"] = web.Wrong("not now")
        self.assertRaises(web.Wrong, wifi.follow_switch)
        ANSWERS.clear()
        self.assertFalse(wifi.follow_switch())  # tried again
        os.remove(web.STATUS)
        self.assertFalse(wifi.follow_switch())  # the box program restarts
        self.assertEqual([call[-1] for call in CALLS], ["on", "off", "off"])
        wifi.missing -= web.BOX_GONE            # or is gone for good
        self.assertTrue(wifi.follow_switch())
        self.assertFalse(wifi.follow_switch())

    def test_wifi(self):
        wifi = web.Wifi()
        ANSWERS["nmcli -t -e no -f DEVICE"] = "lo:loopback:connected (externally):lo\nwlan0:wifi:connected:Home: 2\n"
        self.assertEqual(wifi.look(), ("wlan0", "Home: 2"))
        self.assertEqual(web.read(web.NETWORK), "Home: 2")
        for name, key in (("", "12345678"), ("-x", "12345678"), ("Home", "short"), ("x" * 33, "12345678"), (None, "")):
            self.assertRaises(web.Wrong, wifi.join, name, key)
        self.assertEqual(wifi.seen, [])
        ANSWERS["nmcli -t -e no -f SSID"] = "Home\n\nOther\nHome\nTrackerHead\n"
        wifi.scan()
        self.assertEqual(wifi.seen, ["Home", "Other"])

        # A network that doesn't work: back to the box's own
        sleep, time.sleep = time.sleep, lambda seconds: None
        try:
            ANSWERS["nmcli -t -e no -f DEVICE"] = f"wlan0:wifi:connected:{web.OWN}\n"
            ANSWERS["nmcli -w 45 device wifi connect"] = web.Wrong("Error: no")
            wifi.busy.acquire()
            wifi._join("Cafe", "12345678")
        finally:
            time.sleep = sleep
        self.assertIn("Cafe didn't work", wifi.message)
        self.assertEqual(CALLS[-2], ("nmcli", "-w", "40", "connection", "up", web.OWN))
        self.assertTrue(wifi.busy.acquire(blocking=False))


if __name__ == "__main__":
    unittest.main()
