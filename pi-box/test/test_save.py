"""The program that keeps settings while the card is protected, on two folders
instead of the memory and the card."""
import importlib.machinery
import importlib.util
import os
import shutil
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True  # or it lands in the bundle
here = os.path.dirname(os.path.abspath(__file__))
work = tempfile.mkdtemp()
os.environ.update(TRACKERHEAD_CARD=work + "/card", TRACKERHEAD_TOP=work + "/top", TRACKERHEAD_RUN=work + "/run",
                  TRACKERHEAD_FORGET=work + "/run/forget")
loader = importlib.machinery.SourceFileLoader("save", here + "/../install/trackerhead-save")
save = importlib.util.module_from_spec(importlib.util.spec_from_loader("save", loader))
loader.exec_module(save)


def write(path, text, mode=0o644):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as file:
        file.write(text)
    os.chmod(path, mode)


def tree(root):
    out = {}
    for folder, _, names in os.walk(root):
        for name in names:
            path = os.path.join(folder, name)
            link = os.path.islink(path)
            with open(path, encoding="utf-8") if not link else open(os.devnull, encoding="utf-8") as file:
                out[path[len(root):]] = (os.readlink(path) if link else file.read(), os.lstat(path).st_mode)
    return out


class Save(unittest.TestCase):
    def setUp(self):
        shutil.rmtree(work)
        for name in ("top", "card", "run"):
            os.makedirs(f"{work}/{name}")
        os.makedirs(save.CARD + "/var/lib")
        self.mounts = []
        save.remount = self.mounts.append

    def test_keeps_what_matters(self):
        known = "/var/lib/bluetooth/AA/C0/info"
        write(save.TOP + known, "key", 0o600)
        write(save.TOP + "/var/lib/bluetooth/AA/cache/C0", "paired")
        write(save.TOP + "/var/lib/bluetooth/AA/cache/D1", "somebody's phone")
        write(save.TOP + "/etc/trackerhead.conf", "new")
        write(save.CARD + "/etc/trackerhead.conf", "old")
        write(save.TOP + "/etc/passwd", "not ours")
        wants = "/etc/systemd/system/multi-user.target.wants/trackerhead.service"
        os.makedirs(os.path.dirname(save.TOP + wants))
        os.symlink("/etc/systemd/system/trackerhead.service", save.TOP + wants)
        os.chmod(save.TOP + "/var/lib/bluetooth", 0o700)
        self.assertTrue(save.try_save())
        card = tree(save.CARD)
        self.assertEqual(set(card), {known, "/var/lib/bluetooth/AA/cache/C0", "/etc/trackerhead.conf", wants})
        self.assertEqual(card[known], ("key", 0o100600))
        self.assertEqual(card["/etc/trackerhead.conf"][0], "new")
        self.assertEqual(card[wants][0], "/etc/systemd/system/trackerhead.service")
        self.assertEqual(os.stat(save.CARD + "/var/lib/bluetooth").st_mode & 0o777, 0o700)
        self.assertEqual(self.mounts, ["rw", "ro"])
        # nothing new: the card isn't touched
        self.assertTrue(save.try_save())
        self.assertEqual(self.mounts, ["rw", "ro"])
        # forgotten
        shutil.rmtree(save.TOP + "/var/lib/bluetooth/AA/C0")
        self.assertTrue(save.try_save())
        self.assertEqual(set(tree(save.CARD)), {"/etc/trackerhead.conf", wants})

    def test_busy(self):
        """The card can't be read-only again at once: saved all the same."""
        def remount(how):
            self.mounts.append(how)
            if how == "ro":
                raise save.subprocess.CalledProcessError(32, "mount")
        save.remount = remount
        write(save.TOP + "/etc/trackerhead.conf", "new")
        self.assertTrue(save.try_save())
        self.assertEqual(self.mounts, ["rw", "ro", "ro"])
        self.assertEqual(tree(save.CARD)["/etc/trackerhead.conf"][0], "new")

    def test_not_during_an_update(self):
        write(save.TOP + "/etc/trackerhead.conf", "new")
        write(save.UPDATING, "")
        self.assertFalse(save.try_save())
        self.assertEqual(self.mounts, [])
        os.utime(save.UPDATING, (1, 1))  # one that died
        self.assertTrue(save.try_save())

    def test_cut_while_saving(self):
        """Every file is the old or the new one, and the next save puts it right."""
        names = [f"/usr/local/lib/trackerhead/{i}" for i in range(4)]
        for name in names:
            write(save.CARD + name, "old")
            write(save.TOP + name, "new")
        real, count = os.rename, [0]

        def rename(a, b):
            count[0] += 1
            if count[0] == 3:
                raise OSError("power cut")
            real(a, b)
        os.rename = rename
        try:
            self.assertFalse(save.try_save())
        finally:
            os.rename = real
        self.assertEqual(self.mounts, ["rw", "ro"])
        self.assertEqual(sorted(tree(save.CARD)[name][0] for name in names), ["new", "new", "old", "old"])
        with open(save.RESULT, encoding="utf-8") as file:
            self.assertIn("aren't kept", file.read())
        self.assertTrue(save.try_save())
        self.assertEqual({text for text, _ in tree(save.CARD).values()}, {"new"})
        self.assertFalse(os.path.exists(save.CARD + save.STAGE))


if __name__ == "__main__":
    try:
        unittest.main()
    finally:
        shutil.rmtree(work)
