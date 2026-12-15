"""Exercise shutdown during inline Kitty graphics on a private terminal."""
import fcntl
import os
from pathlib import Path
import pty
import re
import select
import signal
import struct
import subprocess
import sys
import tempfile
import termios
import time

END = b"\x1b\\"
RESTORE = {
    "keyboard": rb"\x1b\[<\d*u",
    "mouse": rb"\x1b\[\?1003l",
    "pixel coordinates": rb"\x1b\[\?1016l",
    "mouse encoding": rb"\x1b\[\?1006l",
    "focus": rb"\x1b\[\?1004l",
    "alternate screen": rb"\x1b\[\?1049l",
}


QUIT_KEYS = {
    "Ctrl+Q": b"\x11",
    "base-layout Ctrl+Q": b"\x1b[1081::113;5:1u\x1b[1081::113;5:3u",
}

IGNORED_KEYS = {
    "Ctrl+C": b"\x03",
    "hold Ctrl+C": b"\x1b[99;5:1u\x1b[99;5:2u\x1b[99;5:3u",
    "base-layout Ctrl+C": b"\x1b[1089::99;5:1u\x1b[1089::99;5:3u",
}


def exercise(binary, action, home):
    master, slave = pty.openpty()
    try:
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 32, 104, 832, 512))
        original = termios.tcgetattr(slave)
        env = dict(os.environ, HOME=str(home), XDG_DATA_HOME=str(home / "share"),
                   TERM="xterm-kitty", KITTYFB_TRANSPORT="inline", KITTYFB_SKIP_PROBE="1",
                   KILIX_HANGMAN_MUTE="1")
        with subprocess.Popen([binary, "--renderer=scalar"], env=env, stdin=slave,
                              stdout=slave, stderr=slave, start_new_session=True) as game:
            output = bytearray()
            sent = False
            confirm_at = None
            deadline = time.monotonic() + 20
            try:
                while True:
                    if time.monotonic() > deadline:
                        raise RuntimeError(f"{action} timed out, requested quit={sent}")
                    if confirm_at is not None and time.monotonic() >= confirm_at:
                        if game.poll() is not None:
                            raise RuntimeError(f"{action} closed the game before confirmation")
                        if action in IGNORED_KEYS:
                            os.write(master, QUIT_KEYS["Ctrl+Q"] * 2)
                        else:
                            os.write(master, QUIT_KEYS["base-layout Ctrl+Q"])
                        confirm_at = None
                    if select.select([master], [], [], 0.05)[0]:
                        output.extend(os.read(master, 65536))
                        # The first chunk with m=1 announces more image data.
                        if not sent and re.search(rb"\x1b_G[^;\x1b]*m=1[^;\x1b]*;", output):
                            if action in IGNORED_KEYS:
                                os.write(master, IGNORED_KEYS[action] * 2)
                                confirm_at = time.monotonic() + 0.5
                            elif action == "hold Ctrl+Q":
                                os.write(master, b"\x1b[113;5:1u\x1b[113;5:2u\x1b[113;5:3u")
                                confirm_at = time.monotonic() + 0.5
                            elif action in QUIT_KEYS:
                                os.write(master, QUIT_KEYS[action] * 2)  # request and confirm
                            else:
                                game.send_signal(getattr(signal, action))
                            sent = True
                    elif game.poll() is not None:
                        # Drain the bytes written between select and exit.
                        if not select.select([master], [], [], 0)[0]:
                            break
            finally:
                if game.poll() is None:
                    game.kill()
            if confirm_at is not None:
                raise RuntimeError(f"{action} closed the game before confirmation")
            if not sent or game.returncode:
                raise RuntimeError(f"{action} exit={game.returncode}, sent={sent}, tail={output[-180:]!r}")
        if original != termios.tcgetattr(slave):
            raise RuntimeError(f"{action} left the terminal in raw mode")
        # An interrupted packet may end early. Only resets after its string
        # terminator reach the terminal. Ignore subsequent image deletes.
        last_packet = 0
        for start in re.finditer(rb"\x1b_G(?!a=d)", output):
            last_packet = start.end()
        end = output.find(END, last_packet)
        if not last_packet or end < 0:
            raise RuntimeError(f"{action} left the last graphics command open")
        tail = output[end + len(END):]
        for mode, pattern in RESTORE.items():
            if not re.search(pattern, tail):
                raise RuntimeError(f"{action} did not restore {mode} after graphics: {tail[-200:]!r}")
        if not (home / "data/kilix-hangman/settings.kxhs").is_file():
            raise RuntimeError(f"{action} did not save settings through the linked data home")
        print(f"PASS inline terminal restore and settings save after {action}")
    finally:
        os.close(master)
        os.close(slave)


if __name__ == "__main__":
    for action in (*QUIT_KEYS, *IGNORED_KEYS, "hold Ctrl+Q", "SIGINT", "SIGTERM"):
        with tempfile.TemporaryDirectory() as directory:
            home = Path(directory)
            (home / "data").mkdir(mode=0o700)
            (home / "share").symlink_to(home / "data")
            exercise(Path(sys.argv[1]).resolve(), action, home)
