"""download_check.py - checks a start script's download against a fake
Hugging Face on 127.0.0.1, without fetching anything from the internet.

    python tools/download_check.py --models DIR --large FILE
                                   [--script start.sh|start.ps1] [--mode MODE]

DIR holds tokenizer.gguf, FILE is vibevoice-1.5b-q8_0.gguf (the real files:
the scripts check their sizes; both names are read from scripts/models.txt,
copied beside the script). In a temp folder beside FILE with model=1.5B,
the model is hard-linked into models/ (so it counts as present) and the
tokenizer is fetched through HF_ENDPOINT from the fake, which serves Range
requests at about 1 MB/s. Cases, each a fresh folder:
  resume  the first answer breaks off at 40 %; the second run must send
          "Range: bytes=<.part size>-" and end with the tokenizer complete,
          the bar (percent, a time left, "done") drawn, HF_TOKEN sent as Bearer;
  429     the fake answers 429: the user is told to wait or set HF_TOKEN;
  401     the fake answers 401: the user is told to check HF_TOKEN;
  symlink both models are symbolic links into models/: they count as present
          (measured by their target), nothing is fetched;
  lowercase settings.txt says "model=1.5b": taken as 1.5B (as start.ps1 and
          the server take it), both models present, nothing fetched;
  list    the script takes repository, revision and size from models.txt:
          with the tokenizer's revision changed it asks the fake for that
          revision; with the 1.5B's size changed it calls the present model
          the wrong size;
  crlf    models.txt saved with Windows line ends and an empty row: read as
          without them, both models present, nothing fetched, no complaint.
--mode runs only that case.
The table goes to download_check.txt in the system temp folder; at most a
few summary lines are printed. Exit code 0 when every case passed.
"""
import argparse
import filecmp
import http.server
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIST = os.path.join(ROOT, "scripts", "models.txt")
RATE = 1024 * 1024  # bytes per second
MODES = ("resume", "429", "401", "symlink", "lowercase", "list", "crlf")


def read_list(text):
    """models.txt's rows: lists of need, role, repo, rev, path, bytes."""
    return [ln.split() for ln in text.splitlines() if ln.strip() and not ln.lstrip().startswith("#")]


def row_of(rows, need, role):
    return next(r for r in rows if r[0] == need and r[1] == role)


with open(LIST) as _f:
    LIST_TEXT = _f.read()
TOKENIZER_ROW = row_of(read_list(LIST_TEXT), "all", "tokenizer")
MODEL_ROW = row_of(read_list(LIST_TEXT), "1.5B", "model")
# the same list saved with Windows line ends, an empty row after its first line
CRLF_TEXT = LIST_TEXT.replace("\n", "\r\n").replace("\r\n", "\r\n\r\n", 1)
TOKENIZER = TOKENIZER_ROW[4].split("/")[-1]
MODEL = MODEL_ROW[4].split("/")[-1]


class Fake(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, src):
        super().__init__(("127.0.0.1", 0), Handler)
        self.src = src
        self.mode = "resume"
        self.requests = []  # (path, range, authorization)


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        s = self.server
        rng = self.headers.get("Range", "")
        s.requests.append((self.path, rng, self.headers.get("Authorization", "")))
        if s.mode in ("429", "401"):
            self.send_response(int(s.mode))
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        path = os.path.join(s.src, os.path.basename(self.path))
        if not os.path.isfile(path):
            self.send_response(404)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        size = os.path.getsize(path)
        start = int(rng[len("bytes="):].split("-")[0]) if rng.startswith("bytes=") else 0
        first = len([r for r in s.requests if r[0] == self.path]) == 1
        stop = int(size * 0.4) if first else size  # the first answer breaks off
        self.send_response(206 if start else 200)
        if start:
            self.send_header("Content-Range", f"bytes {start}-{size - 1}/{size}")
        self.send_header("Content-Length", str(size - start))
        self.send_header("Accept-Ranges", "bytes")
        self.end_headers()
        with open(path, "rb") as f:
            f.seek(start)
            pos = start
            while pos < stop:
                chunk = f.read(min(RATE // 10, stop - pos))
                if not chunk:
                    break
                try:
                    self.wfile.write(chunk)
                except OSError:
                    return
                pos += len(chunk)
                time.sleep(0.1)
        if pos < size:
            self.close_connection = True
            self.connection.shutdown(2)


def run_script(script, folder, endpoint):
    env = dict(os.environ, HF_ENDPOINT=endpoint, HF_TOKEN="test-token")
    if script == "start.sh":
        cmd = [shutil.which("bash") or "bash", "start.sh"]
    else:
        cmd = ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "start.ps1",
               "-DownloadOnly"]
    p = subprocess.run(cmd, cwd=folder, env=env, capture_output=True, text=True, timeout=120,
                       stdin=subprocess.DEVNULL)
    return p.returncode, p.stdout + p.stderr


def folder_for(large, script, link=os.link, setting="model=1.5B", listed=LIST_TEXT):
    # beside FILE: a hard link needs the same drive
    d = tempfile.mkdtemp(prefix="stvv-dl-", dir=os.path.dirname(os.path.abspath(large)))
    shutil.copy(os.path.join(ROOT, "scripts", script), d)
    with open(os.path.join(d, "models.txt"), "w", newline="\n") as f:
        f.write(listed)
    with open(os.path.join(d, "settings.txt"), "w") as f:
        f.write(setting + "\n")
    os.makedirs(os.path.join(d, "models"))
    link(os.path.abspath(large), os.path.join(d, "models", MODEL))
    return d


def changed(row, field, value):
    """LIST_TEXT with field (4 rev, 6 bytes; 1-based) of row's line set to value."""
    old = next(ln for ln in LIST_TEXT.splitlines() if ln.split() == row)
    new = " ".join(value if i == field - 1 else v for i, v in enumerate(row))
    return LIST_TEXT.replace(old, new)


def check_list(models, large, script, fake, port):
    """The tokenizer's revision and the 1.5B's size, each changed in models.txt."""
    endpoint = f"http://127.0.0.1:{port}"
    rev = "0" * 40
    fake.mode = "429"  # records the path asked for, sends nothing
    d = folder_for(large, script, listed=changed(TOKENIZER_ROW, 4, rev))
    try:
        rc1, _ = run_script(script, d, endpoint)
    finally:
        shutil.rmtree(d, ignore_errors=True)
    want = f"/{TOKENIZER_ROW[2]}/resolve/{rev}/{TOKENIZER_ROW[4]}"
    asked = [r[0] for r in fake.requests]
    fake.requests.clear()
    size = os.path.getsize(large) + 1
    d = folder_for(large, script, listed=changed(MODEL_ROW, 6, str(size)))
    try:
        os.link(os.path.abspath(os.path.join(models, TOKENIZER)), os.path.join(d, "models", TOKENIZER))
        rc2, out2 = run_script(script, d, endpoint)
    finally:
        shutil.rmtree(d, ignore_errors=True)
    ok = (rc1 != 0 and asked == [want] and rc2 != 0 and not fake.requests
          and re.search(rf"models[/\\]{re.escape(MODEL)} has the wrong size", out2) is not None)
    return ok, (f"revision {rev[:7]}: asked {asked}; size {size}: rc={rc2} "
                f"told: {out2.strip().splitlines()[-1:]}")


def check(models, large, script, fake, port, mode):
    fake.mode = mode
    fake.requests.clear()
    if mode == "list":
        return check_list(models, large, script, fake, port)
    if mode in ("symlink", "lowercase", "crlf"):
        link = os.symlink if mode == "symlink" else os.link
        listed = CRLF_TEXT if mode == "crlf" else LIST_TEXT
        d = folder_for(large, script, link, "model=1.5b" if mode == "lowercase" else "model=1.5B", listed)
        try:
            link(os.path.abspath(os.path.join(models, TOKENIZER)),
                 os.path.join(d, "models", TOKENIZER))
            rc, out = run_script(script, d, f"http://127.0.0.1:{port}")
            ok = ("wrong size" not in out and "is not 1.5B" not in out and "no size in bytes" not in out
                  and not fake.requests)
            return ok, f"rc={rc} requests={len(fake.requests)} told: {out.strip().splitlines()[-1:]}"
        finally:
            shutil.rmtree(d, ignore_errors=True)
    d = folder_for(large, script)
    part = os.path.join(d, "models", TOKENIZER + ".part")
    dest = os.path.join(d, "models", TOKENIZER)
    endpoint = f"http://127.0.0.1:{port}"
    try:
        rc1, out1 = run_script(script, d, endpoint)
        if mode == "429":
            ok = rc1 != 0 and "429 Too Many Requests" in out1 and "HF_TOKEN" in out1
            return ok, f"rc={rc1} told: {out1.strip().splitlines()[-2:]}"
        if mode == "401":
            ok = rc1 != 0 and "check HF_TOKEN" in out1
            return ok, f"rc={rc1} told: {out1.strip().splitlines()[-1:]}"
        part1 = os.path.getsize(part) if os.path.exists(part) else -1
        rc2, out2 = run_script(script, d, endpoint)
        ranges = [r[1] for r in fake.requests]
        auth = {r[2] for r in fake.requests}
        complete = os.path.exists(dest) and filecmp.cmp(dest, os.path.join(models, TOKENIZER),
                                                        shallow=False)
        ok = (rc1 != 0 and 0 < part1 < os.path.getsize(os.path.join(models, TOKENIZER))
              and ranges == ["", f"bytes={part1}-"] and complete and not os.path.exists(part)
              and auth == {"Bearer test-token"} and "%" in out2 and re.search(r"\d+:\d\d left", out2)
              and "done" in out2)
        bars = [ln for ln in out2.replace("\r", "\n").splitlines() if "%" in ln]
        return ok, (f"run1 rc={rc1} .part={part1}; run2 rc={rc2} ranges={ranges} auth={auth} "
                    f"complete={complete}; last bar: {bars[-1].strip() if bars else None}")
    finally:
        shutil.rmtree(d, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--models", required=True)
    ap.add_argument("--large", required=True)
    ap.add_argument("--script", choices=["start.sh", "start.ps1"], default="start.sh")
    ap.add_argument("--mode", choices=MODES)
    a = ap.parse_args()
    fake = Fake(a.models)
    port = fake.server_address[1]
    threading.Thread(target=fake.serve_forever, daemon=True).start()
    lines, failed = [], 0
    modes = (a.mode,) if a.mode else MODES
    for mode in modes:
        ok, detail = check(a.models, a.large, a.script, fake, port, mode)
        failed += not ok
        lines.append(f"{a.script} {mode}: {'PASS' if ok else 'FAIL'} {detail}")
    fake.shutdown()
    report = os.path.join(tempfile.gettempdir(), "download_check.txt")
    with open(report, "a") as f:
        f.write("\n".join(lines) + "\n")
    for ln in lines:
        print(ln[:300])
    print(f"{len(modes) - failed}/{len(modes)} passed; table appended to {report}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
