#!/usr/bin/env python3
"""Maximises the app on Wayland without X11, closes it, and looks whether it opens maximised again and can go back to its size.
It also looks whether the size stays the same each time the app opens, also with a zoom.

Wayland tells no other program about a window, so this looks at what the app keeps in .layout.
Usage: dbus-run-session -- wayland-maximised.py APP...
Needs mutter and python3-gi.
"""
import os, subprocess, sys, tempfile, time

if "INSIDE" not in os.environ:
    home = tempfile.mkdtemp()
    os.makedirs(home + "/Transfuse")
    open(home + "/Transfuse/.updates", "w").write("off\n")
    env = dict(os.environ, INSIDE="1", HOME=home, XDG_RUNTIME_DIR=tempfile.mkdtemp())
    env.pop("DISPLAY", None)
    for name, keys in ("maximize", "<Super>Up"), ("unmaximize", "<Super>Down"), ("close", "<Alt>F4"):
        subprocess.run(["gsettings", "set", "org.gnome.desktop.wm.keybindings", name, f"['{keys}']"], env=env, check=True)
    mutter = ["mutter", "--headless", "--wayland", "--no-x11", "--virtual-monitor", "1920x1200", "--", sys.executable, os.path.abspath(__file__), *sys.argv[1:]]
    sys.exit(1 if subprocess.run(mutter, env=env, timeout=150).returncode else 0)

from gi.repository import Gio, GLib

folder = os.environ["HOME"] + "/Transfuse/"
bus = Gio.bus_get_sync(Gio.BusType.SESSION)
SUPER, ALT, UP, DOWN, F4 = 0xFFEB, 0xFFE9, 0xFF52, 0xFF54, 0xFFC1


def call(path, face, name, args=None):
    return bus.call_sync("org.gnome.Mutter.RemoteDesktop", path, face, name, args, None, Gio.DBusCallFlags.NONE, -1, None)


session = call("/org/gnome/Mutter/RemoteDesktop", "org.gnome.Mutter.RemoteDesktop", "CreateSession")[0]
def act(name, *args): call(session, "org.gnome.Mutter.RemoteDesktop.Session", name, *args)
act("Start")


def press(*keys):
    for down, order in (True, keys), (False, keys[::-1]):
        for key in order:
            act("NotifyKeyboardKeysym", GLib.Variant("(ub)", (key, down)))
            time.sleep(0.05)


def kept():
    try:
        return open(folder + ".layout").read().split()
    except FileNotFoundError:
        return []


def wait_for(what, why):
    for _ in range(100):
        if what():
            return
        time.sleep(0.1)
    print("FAILED:", why, "- kept:", kept(), flush=True)
    program.kill()
    sys.exit(1)


def start():
    global program
    program = subprocess.Popen(app)
    time.sleep(3)


def close():
    press(ALT, F4)
    wait_for(lambda: program.poll() is not None, "closing the window")


app = sys.argv[1:]
for zoom in "100", "125":
    first = ["232", "420", "1000", "600"]
    open(folder + ".view", "w").write(f"zoom {zoom}\n")
    open(folder + ".layout", "w").write(" ".join(first) + "\n")
    start()
    press(SUPER, UP)
    wait_for(lambda: kept()[4:] == ["maximised"], f"keeping that the window is maximised, zoom {zoom}")
    close()
    start()
    # Nothing is written unless the window changes, so this shows that it was maximised.
    press(SUPER, DOWN)
    wait_for(lambda: len(kept()) == 4, f"opening maximised again, zoom {zoom}")
    time.sleep(1)
    print(f"zoom {zoom}: went back to", kept(), flush=True)
    wait_for(lambda: kept() == first, f"going back to the size from before, zoom {zoom}")
    close()
    # It keeps that size each time it opens.
    for _ in range(2):
        start()
        time.sleep(1)
        wait_for(lambda: kept() == first, f"opening with the same size, zoom {zoom}")
        close()
print("RESULT a maximised window opens maximised again on Wayland")
