#!/usr/bin/env python3
"""frieNDS release helper. Runs on Windows, macOS and Linux with Python 3 and nothing else. Run it from the
repository folder (the one with README.md).

  python source/tools/release.py fill GITHUB_USER PATREON_NAME "Full Name" CONTACT_EMAIL City DISCORD_CODE
      Puts your names into README, LICENSE, PRIVACY, FUNDING and update.conf (once, before the first commit).

  python source/tools/release.py keygen
      Makes the release signing key. The secret half goes to frieNDS-release.key: keep it safe and private, never
      commit or share it (it is in .gitignore). The public half is written into themes/frieNDS/device/update.conf.
      Devices only install updates signed with this key. Lose it and devices on this version cannot update anymore.

  python source/tools/release.py build 3.4 [--notes-en "..."] [--notes-tr "..."] [--key frieNDS-release.key]
      Writes themes/frieNDS/version.txt and makes dist/frieNDS-3.4.zip, dist/latest.json and dist/latest.json.sig.
      Upload all three to a GitHub release tagged v3.4 and mark it as the latest release.
"""
import hashlib, json, os, re, sys, zipfile

ROOT = os.getcwd()
sys.path.insert(0, os.path.join(ROOT, "themes", "frieNDS", "device"))
CONF = os.path.join(ROOT, "themes", "frieNDS", "device", "update.conf")
FILL = ["README.md", "README.tr.md", "LICENSE", "CONTRIBUTING.md", "PRIVACY.md", "docs/SERVER.md", "docs/SERVER.tr.md",
        "themes/frieNDS/README.md", "themes/frieNDS/LICENSE", ".github/FUNDING.yml", ".github/ISSUE_TEMPLATE/config.yml",
        "themes/frieNDS/device/update.conf"]
PLACEHOLDERS = ["GH_USER", "PATREON_NAME", "FULL_NAME", "CONTACT_EMAIL", "CITY_NAME", "DISCORD_INVITE"]
SHIP = ["themes", "ports", "docs", "LICENSE", "README.md", "README.tr.md", "PRIVACY.md", "CHANGELOG.md"]


def die(msg):
    print(msg)
    sys.exit(1)


def check_root():
    if not os.path.isfile(os.path.join(ROOT, "themes", "frieNDS", "theme.xml")):
        die("Run this from the repository folder (the one that holds README.md and themes/).")


def conf_set(key, value):
    lines = open(CONF, encoding="utf-8").read().splitlines()
    lines = [l for l in lines if not l.startswith(key + "=")] + [f"{key}={value}"]
    open(CONF, "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")


def fill(args):
    if len(args) != 6:
        die('usage: release.py fill GITHUB_USER PATREON_NAME "Full Name" CONTACT_EMAIL City DISCORD_CODE')
    for f in FILL:
        p = os.path.join(ROOT, f)
        if not os.path.exists(p):
            continue
        s = open(p, encoding="utf-8").read()
        for k, v in zip(PLACEHOLDERS, args):
            s = s.replace(k, v)
        open(p, "w", encoding="utf-8", newline="\n").write(s)
    left = [f for f in FILL if os.path.exists(os.path.join(ROOT, f)) and any(k in open(os.path.join(ROOT, f), encoding="utf-8").read() for k in PLACEHOLDERS)]
    print("Done." + (" Placeholders still in: " + ", ".join(left) if left else ""))


def keygen(args):
    import ed25519
    path = args[0] if args else "frieNDS-release.key"
    if os.path.exists(path):
        die(f"{path} already exists. Keep using it; a new key would stop updates for everyone who installed the old one.")
    secret = ed25519.new_secret()
    open(path, "w").write(secret.hex() + "\n")
    conf_set("pubkey", ed25519.public_key(secret).hex())
    print(f"Secret key: {path}  (back it up somewhere safe and private; never commit or share it)")
    print("Public key written to themes/frieNDS/device/update.conf")


def build(args):
    import ed25519
    if not args or not re.fullmatch(r"\d+(\.\d+){1,3}", args[0]):
        die("usage: release.py build VERSION [--notes-en TEXT] [--notes-tr TEXT] [--key FILE]")
    version, opts = args[0], dict(zip(args[1::2], args[2::2]))
    secret = bytes.fromhex(open(opts.get("--key", "frieNDS-release.key")).read().strip())
    conf = dict(l.strip().split("=", 1) for l in open(CONF, encoding="utf-8") if "=" in l and not l.startswith("#"))
    if conf.get("pubkey") != ed25519.public_key(secret).hex():
        die("update.conf holds a different public key than this secret key. Use the key you made with keygen.")
    if "GH_USER" in conf.get("repo", "") or "GH_USER" in open("README.md", encoding="utf-8").read():
        die("Run 'release.py fill ...' first.")
    open(os.path.join(ROOT, "themes", "frieNDS", "version.txt"), "w", newline="\n").write(version + "\n")
    os.makedirs("dist", exist_ok=True)
    name = f"frieNDS-{version}.zip"
    zpath = os.path.join("dist", name)
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for item in SHIP:
            if os.path.isfile(item):
                z.write(item, item)
                continue
            for d, _, files in os.walk(item):
                for f in sorted(files):
                    if f.endswith(".pyc") or f == "social-preview.png":
                        continue
                    p = os.path.join(d, f)
                    arc = p.replace(os.sep, "/")
                    info = zipfile.ZipInfo.from_file(p, arc)
                    if f.endswith((".sh", ".py")) or f == "frieNDS-companion":
                        info.external_attr = (0o100755 << 16)   # executable on the device even when built on Windows
                    with open(p, "rb") as src:
                        z.writestr(info, src.read(), zipfile.ZIP_DEFLATED)
    data = open(zpath, "rb").read()
    notes = {k[8:]: v for k, v in opts.items() if k.startswith("--notes-")}
    manifest = json.dumps({"version": version, "zip": name, "sha256": hashlib.sha256(data).hexdigest(), "size": len(data),
                           "notes": notes}, ensure_ascii=False, indent=1).encode()
    open(os.path.join("dist", "latest.json"), "wb").write(manifest)
    open(os.path.join("dist", "latest.json.sig"), "w").write(ed25519.sign(secret, manifest).hex() + "\n")
    print(f"dist/{name}  ({len(data) // 1024} KB)\ndist/latest.json\ndist/latest.json.sig")
    print(f"Upload all three to a new GitHub release with the tag v{version} and set it as the latest release.")


if __name__ == "__main__":
    check_root()
    cmd, rest = (sys.argv[1], sys.argv[2:]) if len(sys.argv) > 1 else ("", [])
    {"fill": fill, "keygen": keygen, "build": build}.get(cmd, lambda a: die(__doc__))(rest)
