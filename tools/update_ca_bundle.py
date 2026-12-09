"""Refreshes data/certs/cacert.pem: the trusted root certificates Engstrom's
HTTPS uses on every target (src/net, docs/port/modding.md "Getting mods").
Mozilla's list as curl's project publishes it (MPL-2.0), checked against
its published SHA-256 before it is written. Run before a release.

    python tools/update_ca_bundle.py
"""

import hashlib
import os
import urllib.request

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
OUT = os.path.join(ROOT, "data", "certs", "cacert.pem")
URL = "https://curl.se/ca/cacert.pem"


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "Engstrom tools"})) as r:
        return r.read()


def main():
    pem = get(URL)
    want = get(URL + ".sha256").split()[0].decode()
    have = hashlib.sha256(pem).hexdigest()
    if have != want:
        raise SystemExit("cacert.pem: its SHA-256 does not match the published one")
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "wb") as f:
        f.write(pem)
    print("data/certs/cacert.pem:", len(pem), "bytes,", pem.count(b"BEGIN CERTIFICATE"), "certificates")


if __name__ == "__main__":
    main()
