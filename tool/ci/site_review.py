"""Capture live-site screenshots from Chrome and Starfish."""
import argparse
import html
import json
import os
import queue
import secrets
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from tempfile import TemporaryDirectory
from urllib.parse import urlencode
from urllib.request import ProxyHandler, build_opener

from PIL import ImageGrab
from playwright.sync_api import Error as PlaywrightError, sync_playwright

OUTPUT = Path("site-review")
SITES = Path(__file__).with_name("site_review_sites.json")
WIDTH, HEIGHT = 1280, 720
PARALLEL_SITES = 3


# The gateway serves its notice at a path on the requested site's origin.
# Identify its one-use control by the gateway artwork and same-origin link.
NOTICE = """(allowClick) => {
    if (location.pathname !== '/notify-Notify_1' || document.title !== 'Notice')
        return document.body && location.protocol === 'https:' ? 'ready' : 'loading';
    const img = document.querySelector('a img[src="https://srnd.sec.samsung.net/exception/block/https_link_1.jpg"]');
    const link = img && img.parentNode;
    if (!link || link.tagName !== 'A' || link.href.split('?')[0] !== location.origin + '/accepted-Notify_1')
        return 'loading';
    if (allowClick) { link.click(); return 'clicked'; }
    return 'loading';
}"""


class ShellConsole:
    def __init__(self, process):
        self.process = process
        self.marker = "site_" + secrets.token_hex(12)
        self.responses = queue.Queue()
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        for line in self.process.stdout:
            if line.startswith(self.marker):
                self.responses.put(line.strip()[len(self.marker):])

    def evaluate(self, function, arg):
        js = " ".join(function.splitlines())
        line = f"'{self.marker}' + ({js})({json.dumps(arg, ensure_ascii=True)})"
        if len(line.encode()) >= 1023:
            raise ValueError("Action exceeds Starfish console line length")
        self.process.stdin.write(line + "\n")
        self.process.stdin.flush()
        return self.responses.get(timeout=8)

    def notice(self, allow):
        return self.evaluate(NOTICE, allow)


def wait_for_sites(page, console):
    pending = {"Chrome", "Starfish"}
    clicked = set()
    deadline = time.monotonic() + 120
    while pending and time.monotonic() < deadline:
        for engine in sorted(pending):
            allow = engine not in clicked
            if engine == "Starfish":
                try:
                    state = console.notice(allow)
                except queue.Empty:
                    state = "loading"
            else:
                try:
                    state = page.evaluate(NOTICE, allow)
                except PlaywrightError:
                    if page.is_closed():
                        raise
                    continue
            if state == "clicked":
                clicked.add(engine)
                print(f"{engine} selected one-time use", flush=True)
            elif state == "ready":
                pending.remove(engine)
        if pending:
            time.sleep(0.5)
    if pending:
        raise RuntimeError("Navigation did not finish in " + ", ".join(sorted(pending)))


def starfish_user_agent(storage_dir):
    with starfish("data:text/html,", storage_dir) as (_, console):
        ua = console.evaluate("() => navigator.userAgent", None)
        if not ua:
            raise RuntimeError("Empty User-Agent from Starfish")
        return ua


@contextmanager
def starfish(url, storage_dir):
    command = ["stdbuf", "-oL", "out/webgl-ci/bin/lightweight-web-engine",
               url, f"--width={WIDTH}", f"--height={HEIGHT}",
               "--posX=0", "--posY=0", f"--storage-dir={storage_dir}"]
    process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                               text=True, errors="replace")
    console = ShellConsole(process)
    try:
        yield process, console
    finally:
        process.kill()
        process.wait()


# Find each browser's own hit point, including when layouts differ.
HIT_POINT = """(a) => {
    let e;
    if (a.selector) e=document.querySelector(a.selector);
    else e=Array.from(document.querySelectorAll('button,[role=button],input[type=button],input[type=submit]')).find(
        n=>(n.innerText||n.value||'').trim()===a.button);
    if (!e || e.disabled) return '';
    e.scrollIntoView({block:'nearest',inline:'nearest'});
    const r=e.getBoundingClientRect();
    const x=Math.floor((Math.max(r.left,0)+Math.min(r.right,innerWidth))/2);
    const y=Math.floor((Math.max(r.top,0)+Math.min(r.bottom,innerHeight))/2);
    return r.width && r.height && e.contains(document.elementFromPoint(x,y)) ? x+','+y : '';
}"""
KEYS = {"Enter": "Return", "Escape": "Escape", "Space": "space", "Tab": "Tab",
        "ArrowLeft": "Left", "ArrowRight": "Right", "ArrowUp": "Up", "ArrowDown": "Down",
        "Backspace": "BackSpace"}


def action_kind(action, last_capture):
    kinds = set(action) - {"at"}
    if len(kinds) != 1 or not kinds <= {"key", "selector", "button", "point"}:
        raise ValueError("Each action needs one key, selector, button or point")
    at = action.get("at")
    if type(at) not in (int, float) or not 0 <= at <= last_capture:
        raise ValueError("Action time must fall within the capture timeline")
    kind = kinds.pop()
    value = action[kind]
    if kind == "point":
        if not (isinstance(value, list) and len(value) == 2 and
                all(type(n) in (int, float) and 0 <= n <= 1 for n in value)):
            raise ValueError("A point needs two viewport fractions between 0 and 1")
    elif not isinstance(value, str) or not value.strip():
        raise ValueError(f"Empty {kind} action")
    elif kind == "key" and value not in KEYS and not (
            len(value) == 1 and value.isascii() and value.isalnum()):
        raise ValueError(f"Unsupported key: {value}")
    return kind


def perform_action(page, console, kind, value):
    if kind == "key":
        # The shell owns the only visible browser window on this Xvfb display.
        window = subprocess.check_output(
            ["xdotool", "search", "--onlyvisible", "--name", "^Starfish$"],
            text=True, timeout=5).splitlines()[-1]
        subprocess.run(["xdotool", "windowfocus", window, "key", "--clearmodifiers",
                        KEYS.get(value, value)], check=True, timeout=5)
        page.keyboard.press(value)
        return
    if kind == "point":
        x, y = value
        chrome = native = (min(WIDTH - 1, int(x * WIDTH)), min(HEIGHT - 1, int(y * HEIGHT)))
    else:
        target = {kind: value}
        deadline = time.monotonic() + 10
        while True:
            c = page.evaluate(HIT_POINT, target)
            n = console.evaluate(HIT_POINT, target)
            if c and n:
                chrome = tuple(map(int, c.split(",")))
                native = tuple(map(int, n.split(",")))
                break
            if time.monotonic() >= deadline:
                missing = ", ".join(e for e, hit in (("Chrome", c), ("Starfish", n)) if not hit)
                raise RuntimeError(f"{kind} {value!r} unavailable in {missing}")
            time.sleep(0.25)
    click_starfish(native)
    page.mouse.click(*chrome)


def click_starfish(point):
    subprocess.run(["xdotool", "mousemove", *map(str, point), "click", "1"],
                   check=True, timeout=5)


@contextmanager
def recaptcha_server(page_html):
    page = page_html.encode("utf-8")
    opener = build_opener(ProxyHandler({}))

    class Endpoint(BaseHTTPRequestHandler):
        def log_message(self, format, *args):
            pass

        def reply(self, mime, body):
            self.send_response(200)
            self.send_header("Content-Type", mime)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path != "/":
                self.send_error(404)
                return
            self.reply("text/html; charset=utf-8", page)

        def do_POST(self):
            if self.path not in ("/observed", "/verify"):
                self.send_error(404)
                return
            try:
                size = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                size = 0
            if not 0 < size < 32768:
                self.send_error(400)
                return
            body = self.rfile.read(size)
            if self.path == "/observed":
                print("reCAPTCHA", body[:130].decode("utf-8", errors="replace"), flush=True)
                self.reply("text/plain", b"ok")
                return

            # Google's public v2 test secret is paired with the HTML fixture's site key.
            payload = urlencode({
                "secret": "6LeIxAcTAAAAAGG-vFI1TnRWxMZNFuojJ4WifJWe",
                "response": body,
            }).encode("ascii")
            try:
                with opener.open("https://www.google.com/recaptcha/api/siteverify",
                                 data=payload, timeout=12) as response:
                    verdict = json.load(response)
            except (OSError, ValueError) as error:
                print(f"reCAPTCHA siteverify request failed ({type(error).__name__})", flush=True)
                self.send_error(502)
                return
            verified = verdict.get("success") is True
            print(f"reCAPTCHA siteverify success={verified}", flush=True)
            self.reply("text/plain", b"Verified" if verified else b"Rejected")

    with ThreadingHTTPServer(("127.0.0.1", 0), Endpoint) as server:
        worker = threading.Thread(target=server.serve_forever)
        worker.start()
        try:
            yield f"http://localhost:{server.server_port}/"
        finally:
            server.shutdown()
            worker.join()


# The normal v2 test widget places the checkbox 28px from the left edge.
RECAPTCHA_STATE = """() => {
    const status = document.getElementById('status');
    const frame = document.querySelector('#widget iframe[title="reCAPTCHA"]');
    let point = null;
    if (frame) {
        const box = frame.getBoundingClientRect();
        const x = Math.floor(box.left + 28);
        const y = Math.floor(box.top + box.height / 2);
        if (document.elementFromPoint(x, y) === frame) point = [x, y];
    }
    return JSON.stringify([status ? status.textContent : '', point]);
}"""


def verify_recaptcha(console):
    clicked = False
    deadline = time.monotonic() + 45
    while time.monotonic() < deadline:
        try:
            status, point = json.loads(console.evaluate(RECAPTCHA_STATE, None))
        except queue.Empty as error:
            raise RuntimeError("Starfish console timed out during verification") from error
        if status and status != "Waiting for verification":
            if status == "Verified" and clicked:
                return
            if status == "Verified":
                raise RuntimeError("Starfish reported verification before the checkbox click")
            raise RuntimeError(f"Starfish reported {status}")
        if not clicked and point:
            click_starfish(point)
            clicked = True
        time.sleep(0.25)
    raise RuntimeError("Starfish verification timed out" if clicked else "Starfish widget unavailable")


def capture_recaptcha(site):
    delays = sorted(site["capture_seconds"])
    with TemporaryDirectory(prefix="starfish-site-") as storage_dir, recaptcha_server(site["html"]) as url:
        with starfish(url, storage_dir) as (process, console):
            start = time.monotonic()
            for delay in delays:
                time.sleep(max(0, start + delay - time.monotonic()))
                if process.poll() is not None:
                    raise RuntimeError(f"Starfish exited with {process.returncode}")
                try:
                    if delay == delays[-1]:
                        verify_recaptcha(console)
                finally:
                    frame = ImageGrab.grab(bbox=(0, 0, WIDTH, HEIGHT),
                                           xdisplay=os.environ["DISPLAY"])
                    frame.convert("RGB").save(
                        OUTPUT / f"{site['name']}-{delay}-Starfish.jpg", quality=90)


def capture(browser, user_agent, storage_dir, name, url, delays, actions=()):
    events = [(delay, 1, "capture", None) for delay in delays]
    for action in actions:
        kind = action_kind(action, max(delays))
        events.append((action["at"], 0, kind, action[kind]))
    events.sort(key=lambda event: event[:2])
    with starfish(url, storage_dir) as (process, console), browser.new_context(
        user_agent=user_agent, viewport={"width": WIDTH, "height": HEIGHT},
        device_scale_factor=1,
    ) as context:
        page = context.new_page()
        navigation_error = None
        try:
            page.goto(url, wait_until="domcontentloaded", timeout=60000)
            wait_for_sites(page, console)
        except (PlaywrightError, RuntimeError, OSError, queue.Empty) as error:
            # Preserve the warning, error or partially loaded page for review.
            navigation_error = error
        start = time.monotonic()
        action_error = None
        for delay, _, kind, value in events:
            time.sleep(max(0, start + delay - time.monotonic()))
            if process.poll() is not None:
                raise RuntimeError(f"Starfish exited with {process.returncode}")
            if kind != "capture":
                if navigation_error is None and action_error is None:
                    try:
                        perform_action(page, console, kind, value)
                    except Exception as error:
                        action_error = RuntimeError(f"Action at {delay}s ({kind}): {error}")
                continue
            frame = ImageGrab.grab(bbox=(0, 0, WIDTH, HEIGHT),
                                   xdisplay=os.environ["DISPLAY"])
            chrome = OUTPUT / f"{name}-{delay}-Chrome.jpg"
            page.screenshot(path=str(chrome), type="jpeg", quality=90, timeout=10000)
            frame.convert("RGB").save(OUTPUT / f"{name}-{delay}-Starfish.jpg", quality=90)
        if action_error is not None:
            raise action_error
        if navigation_error is not None:
            if isinstance(navigation_error, queue.Empty):
                reason = "Starfish console timed out"
            else:
                reason = str(navigation_error) or type(navigation_error).__name__
            raise RuntimeError(
                f"Navigation incomplete: {reason.splitlines()[0]}") from navigation_error


def capture_site(site):
    fixture = site.get("fixture")
    if fixture == "recaptcha":
        capture_recaptcha(site)
        return
    if fixture is not None:
        raise ValueError(f"Unknown site fixture {fixture!r}")
    with TemporaryDirectory(prefix="starfish-site-") as storage_dir, sync_playwright() as playwright:
        ua = starfish_user_agent(storage_dir)
        with playwright.chromium.launch(channel="chrome", args=[
            "--autoplay-policy=no-user-gesture-required", "--enable-unsafe-swiftshader",
        ]) as browser:
            capture(browser, ua, storage_dir, site["name"], site["url"], site["capture_seconds"],
                    site.get("actions", []))


def capture_in_display(index):
    # xdotool and the framebuffer grab must see only this site's Starfish window.
    command = ["xvfb-run", "-s", "-screen 0 1920x1080x24", "-a", sys.executable,
               str(Path(__file__).resolve()), "--site-index", str(index)]
    try:
        result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, errors="replace")
    except OSError as error:
        return str(error)
    if result.stdout:
        print(result.stdout, end="", flush=True)
    if result.returncode:
        errors = result.stdout.strip().splitlines()
        return errors[-1] if errors else f"Capture process exited with status {result.returncode}"
    return None


def write_report(sites, errors):
    results = []
    failed = False
    for site, error in zip(sites, errors):
        name = site["name"]
        results.append(f"### {name}")
        recaptcha = site.get("fixture") == "recaptcha"
        if error is not None:
            failed = True
            detail = html.escape(error[:400])
            if recaptcha:
                results.append(f"**FAIL** <code>{detail}</code>")
            else:
                print(f"{name}: {error}", flush=True)
                results.append(f"Capture incomplete: <code>{detail}</code>")
        elif recaptcha:
            results.append("**PASS** Starfish verified the response.")
        engines = ("Starfish",) if recaptcha else ("Chrome", "Starfish")
        rows = ["| Capture | " + " | ".join(engines) + " |",
                "|---|" + "---|" * len(engines)]
        for delay in site["capture_seconds"]:
            cells = []
            for engine in engines:
                file = f"{name}-{delay}-{engine}.jpg"
                cells.append(f"![{engine} at {delay}s](@IMAGES@/{file})"
                             if (OUTPUT / file).is_file() else "Unavailable")
            rows.append(f"| {delay}s | {' | '.join(cells)} |")
        results.append("\n".join(rows))
    (OUTPUT / "report.md").write_text("\n\n".join(results) + "\n")
    return int(failed)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site-index", type=int, help=argparse.SUPPRESS)
    args = parser.parse_args()
    sites = json.loads(SITES.read_text())
    if args.site_index is not None:
        site = sites[args.site_index]
        recaptcha = site.get("fixture") == "recaptcha"
        try:
            capture_site(site)
        except Exception as error:
            reason = str(error).strip() or type(error).__name__
            reason = reason.splitlines()[0]
            print(f"{site['name']} FAIL ({reason})" if recaptcha else reason, file=sys.stderr)
            return 1
        if recaptcha:
            print(f"{site['name']} PASS (Starfish verified the response)", flush=True)
        return 0

    if len({site["name"] for site in sites}) != len(sites):
        raise ValueError("Site names must be unique")
    OUTPUT.mkdir(exist_ok=True)
    order = sorted(range(len(sites)), key=lambda index: max(sites[index]["capture_seconds"]),
                   reverse=True)
    with ThreadPoolExecutor(max_workers=PARALLEL_SITES) as executor:
        captures = {index: executor.submit(capture_in_display, index) for index in order}
        return write_report(sites, (captures[index].result() for index in range(len(sites))))


if __name__ == "__main__":
    raise SystemExit(main())
