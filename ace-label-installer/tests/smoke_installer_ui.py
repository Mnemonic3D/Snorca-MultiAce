"""Run one packaged installer inside an exclusive Xvfb display against loopback Moonraker."""
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, HTTPServer

from PIL import ImageGrab
from Xlib import X, XK, display
from Xlib.ext import xtest

if os.environ.get('SNORCA_PRIVATE_XVFB') != 'yes':
    raise SystemExit('Requires a private Xvfb display.')
platform, executable, report = sys.argv[1:]
report = Path(report)
requests = []


class Printer(BaseHTTPRequestHandler):
    def do_GET(self):
        answers = {'/printer/info': {'state': 'ready', 'hostname': 'simulated-u1'},
                   '/printer/objects/list': {'objects': ['print_task_config']},
                   '/printer/objects/query?print_stats': {'status': {'print_stats': {'state': 'standby'}}}}
        if self.path not in answers:
            self.send_error(404)
            return
        requests.append(self.path)
        body = json.dumps({'result': answers[self.path]}).encode()
        self.send_response(200)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


def find_window(root):
    for w in root.query_tree().children:
        try:
            if w.get_wm_name() == 'Snapmaker U1 add-on installer':
                return w
            hit = find_window(w)
            if hit is not None:
                return hit
        except Exception:
            continue
    return None


def capture(window):
    pos = root.translate_coords(window, 0, 0)
    width, height = window.get_geometry().width, window.get_geometry().height
    return ImageGrab.grab(bbox=(pos.x,pos.y,pos.x+width,pos.y+height), xdisplay=os.environ['DISPLAY'])


def read_image(img):
    content = io.BytesIO()
    img.save(content, 'PNG')
    return subprocess.run(['tesseract', 'stdin', 'stdout', '--psm', '6'], input=content.getvalue(),
                          stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, check=True).stdout.decode()


def click(window, x, y):
    pos = root.translate_coords(window, x, y)
    xtest.fake_input(disp, X.MotionNotify, x=pos.x, y=pos.y)
    xtest.fake_input(disp, X.ButtonPress, detail=1)
    xtest.fake_input(disp, X.ButtonRelease, detail=1)
    disp.sync()
    time.sleep(.15)


def key(name):
    code = disp.keysym_to_keycode(XK.string_to_keysym(name))
    xtest.fake_input(disp, X.KeyPress, detail=code)
    xtest.fake_input(disp, X.KeyRelease, detail=code)
    disp.sync()


disp = display.Display()
root = disp.screen().root
with HTTPServer(('127.0.0.1',7125), Printer) as server:
    threading.Thread(target=server.serve_forever,daemon=True).start()
    cmd = [executable] if platform == 'linux' else ['wine', executable]
    proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        until = time.monotonic() + 45
        while time.monotonic() < until:
            window = find_window(root)
            if window is not None:
                break
            time.sleep(.3)
        else:
            raise SystemExit("Window did not open.")
        time.sleep(.7)
        first = capture(window)
        first.save(report / (platform+'-start.png'))
        text = read_image(first).lower()
        assert 'screen label' in text and 'pressure advance' in text, text
        window.set_input_focus(X.RevertToParent, X.CurrentTime)
        disp.sync()
        click(window, 130, 183)
        for c in '127.0.0.1':
            key('period' if c == '.' else c)
        click(window, 50, 517)
        click(window, 85, 233)
        until = time.monotonic() + 10
        while len(requests) < 3 and time.monotonic() < until:
            time.sleep(.1)
        if len(requests) != 3:
            error = capture(window)
            error.save(report / (platform+'-probe.png'))
            raise AssertionError(f"{requests}: {read_image(error)}")
        time.sleep(.3)
        click(window,360,739)
        time.sleep(.45)
        step = capture(window)
        step.save(report / (platform+'-pressure-signin.png'))
        text = read_image(step).lower()
        assert 'compatible multiace backend' in ' '.join(text.split()), text
        print(platform, 'packaged GUI opened, showed both features, probed only loopback, and reached Pressure Advance sign-in.')
    finally:
        proc.terminate()
        try:
            proc.wait(4)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
        server.shutdown()
