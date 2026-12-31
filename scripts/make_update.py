#!/usr/bin/env python3
"""Offer a firmware image to an original Cardputer on the local network
(Settings > Update > Look on my network), or write the files that do.

  python make_update.py firmware.bin                  # serve it from this computer, until Ctrl+C
  python make_update.py firmware.bin --port 8001
  python make_update.py firmware.bin --write FOLDER    # cardputer.txt and the image, for a web server of your own
  python make_update.py firmware.bin --github TAG --write update   # what update/cardputer.txt says of a release

Only the image and its description are served, to anyone on the network, over
plain HTTP. No other packages needed."""
import argparse, hashlib, http.server, os, re, shutil, socket, sys

OFFSET = 288   # app::BuildInfo in src/app/update_info.h


def describe(path, tag=None):
    data = open(path, "rb").read()
    info = data[OFFSET:OFFSET + 64]
    if data[:1] != b"\xe9" or info[:8] != b"MCBUILD1":
        sys.exit("That isn't an update image of build 9 or later. Use the update file, not the whole (-full) one.")
    name = os.path.basename(path)
    if not re.fullmatch(r"[A-Za-z0-9._-]{1,63}", name) or ".." in name:
        sys.exit("Rename the file first: letters, digits, dots, dashes and underscores only.")
    lines = ["board=" + info[8:28].split(b"\0")[0].decode(), "build=%d" % int.from_bytes(info[28:30], "little"),
             "voice=" + ("no", "espeak", "flite")[info[30]],   # test build 9 checks it
             "size=%d" % len(data),
             "sha256=" + hashlib.sha256(data).hexdigest(), "file=" + name]
    if tag:
        lines.append("tag=" + tag)
    return name, data, "\n".join(lines) + "\n"


def own_address():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("192.0.2.1", 9))   # sends nothing: it only picks the network card
        return s.getsockname()[0]
    except OSError:
        return "THIS-COMPUTER"
    finally:
        s.close()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("image")
    p.add_argument("--port", type=int, default=8000)
    p.add_argument("--write", metavar="FOLDER")
    p.add_argument("--github", metavar="TAG")
    a = p.parse_args()
    name, data, text = describe(a.image, a.github)
    if a.write:
        os.makedirs(a.write, exist_ok=True)
        with open(os.path.join(a.write, "cardputer.txt"), "w", newline="\n") as f:
            f.write(text)
        if not a.github and os.path.abspath(a.image) != os.path.abspath(os.path.join(a.write, name)):
            shutil.copyfile(a.image, os.path.join(a.write, name))
        print(text, end="")
        return
    files = {"/cardputer.txt": ("text/plain", text.encode()), "/" + name: ("application/octet-stream", data)}

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path not in files:
                return self.send_error(404)
            kind, body = files[self.path]
            self.send_response(200)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    server = http.server.ThreadingHTTPServer(("", a.port), Handler)
    print(text, end="")
    print("\nOn the Cardputer: Settings > Update > Look on my network, then %s:%d" % (own_address(), a.port))
    print("If it gets no answer, this computer's firewall may be blocking Python. Ctrl+C stops.")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
