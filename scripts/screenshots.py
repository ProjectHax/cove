#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 ProjectHax LLC
"""Renders the screenshots in docs/screenshots from simulated data.

Starts a local in-memory FTP server with a realistic fake project tree, creates
a temporary local workspace and demo bookmarks/config inside a temporary
directory, then invokes Cove offscreen with `--config-dir` and `--grab`.
Your own settings, bookmarks, files, and OS keyring are never touched.

    scripts/screenshots.py                   # every shot, at 1.5x
    scripts/screenshots.py --only main-dark  # just one
    scripts/screenshots.py --cove build/cove --scale 2
"""

import argparse
import os
import posixpath
import socket
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# Folder UUIDs for deterministic demo bookmarks
FOLDER_PROD = "{4d2f8a10-1b3c-4e5d-8f70-100000000001}"
FOLDER_CLOUD = "{4d2f8a10-1b3c-4e5d-8f70-100000000002}"
FOLDER_STAGE = "{4d2f8a10-1b3c-4e5d-8f70-100000000003}"

# Virtual remote filesystem served by the simulated FTP server.
# Each entry: (is_dir, perms, owner, group, size, date_str, name, throttle_bps)
REMOTE_TREE = {
    "/": [
        (True, "drwxr-xr-x", "root", "root", 4096, "Dec 18 09:10", "srv", 0),
        (True, "drwxr-xr-x", "root", "root", 4096, "Dec 12 14:22", "var", 0),
        (True, "drwxr-xr-x", "root", "root", 4096, "Nov 28 08:00", "etc", 0),
    ],
    "/srv": [
        (True, "drwxr-xr-x", "deploy", "www-data", 4096, "Dec 29 16:40", "www", 0),
    ],
    "/srv/www": [
        (True, "drwxr-xr-x", "deploy", "www-data", 4096, "Dec 30 10:15", "northstar-web", 0),
        (True, "drwxr-xr-x", "deploy", "www-data", 4096, "Dec 28 19:02", "static-cdn", 0),
    ],
    "/srv/www/northstar-web": [
        (True, "drwxr-xr-x", "deploy", "www-data", 4096, "Dec 30 10:14", "backups", 0),
        (True, "drwxr-xr-x", "deploy", "www-data", 4096, "Dec 29 18:30", "configs", 0),
        (True, "drwxr-xr-x", "deploy", "www-data", 4096, "Dec 30 09:50", "logs", 0),
        (True, "drwxr-xr-x", "deploy", "www-data", 4096, "Dec 30 10:12", "public", 0),
        (True, "drwxr-xr-x", "deploy", "www-data", 4096, "Dec 29 22:05", "releases", 0),
        (False, "-rw-r--r--", "deploy", "www-data", 482304, "Dec 30 10:12", "app-bundle.min.js", 0),
        (False, "-rw-r--r--", "deploy", "www-data", 3412, "Dec 29 17:44", "docker-compose.yml", 0),
        (False, "-rw-r--r--", "deploy", "www-data", 18940, "Dec 30 10:12", "index.html", 0),
        (False, "-rw-r--r--", "deploy", "www-data", 1248, "Dec 29 22:05", "manifest.json", 0),
        (False, "-rw-r--r--", "deploy", "www-data", 4280, "Dec 29 18:30", "nginx.conf", 0),
        (False, "-rw-r--r--", "deploy", "www-data", 18_450_000, "Dec 30 09:42", "site-assets-bundle.zip", 4_500_000),
        (False, "-rw-r-----", "deploy", "www-data", 44_040_192, "Dec 30 04:00", "postgres-nightly.sql.zst", 16_000_000),
        (False, "-rw-r--r--", "deploy", "www-data", 1_480_210, "Dec 29 22:05", "release-2.4.1.tar.gz", 0),
    ],
    "/srv/www/northstar-web/releases": [
        (False, "-rw-r--r--", "deploy", "www-data", 1_480_210, "Dec 29 22:05", "release-2.4.1.tar.gz", 0),
        (False, "-rw-r--r--", "deploy", "www-data", 1_441_900, "Dec 21 15:18", "release-2.4.0.tar.gz", 0),
    ],
    "/srv/www/northstar-web/backups": [
        (False, "-rw-r-----", "deploy", "www-data", 44_040_192, "Dec 30 04:00", "postgres-nightly.sql.zst", 16_000_000),
    ],
    "/srv/www/northstar-web/configs": [
        (False, "-rw-r--r--", "deploy", "www-data", 4280, "Dec 29 18:30", "nginx-edge.conf", 0),
        (False, "-rw-r--r--", "deploy", "www-data", 1920, "Dec 28 11:04", "systemd-worker.service", 0),
    ],
}


def find_remote_entry(full_path):
    norm = posixpath.normpath(full_path)
    parent, name = posixpath.split(norm)
    for entry in REMOTE_TREE.get(parent, []):
        if entry[6] == name:
            return entry
    return None


def format_list(path):
    entries = REMOTE_TREE.get(posixpath.normpath(path), [])
    lines = []
    for is_dir, perms, owner, group, size, dt, name, _ in entries:
        nlink = 4 if is_dir else 1
        lines.append(f"{perms} {nlink:2d} {owner:<8s} {group:<8s} {size:10d} {dt} {name}")
    return ("\r\n".join(lines) + "\r\n").encode("utf-8")


# --- Minimal pure-Python passive FTP server for simulated remote sessions -----

class DemoFtpServer:
    def __init__(self):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen(16)
        self.port = self.sock.getsockname()[1]
        self._stop = threading.Event()

    def start(self):
        threading.Thread(target=self._accept_loop, daemon=True).start()

    def stop(self):
        self._stop.set()
        try:
            self.sock.close()
        except OSError:
            pass

    def _accept_loop(self):
        while not self._stop.is_set():
            try:
                conn, _ = self.sock.accept()
            except OSError:
                break
            threading.Thread(target=self._handle_client, args=(conn,), daemon=True).start()

    def _handle_client(self, conn):
        cwd = "/"
        data_listen = None

        def send(line):
            try:
                conn.sendall((line + "\r\n").encode("utf-8"))
            except OSError:
                pass

        def close_data_listener():
            nonlocal data_listen
            if data_listen:
                try:
                    data_listen.close()
                except OSError:
                    pass
                data_listen = None

        def open_data_listener():
            nonlocal data_listen
            close_data_listener()
            ds = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            ds.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            ds.bind(("127.0.0.1", 0))
            ds.listen(1)
            ds.settimeout(10.0)
            data_listen = ds
            return ds.getsockname()[1]

        def resolve(arg):
            if not arg or arg in ("-a", "-la", "-l"):
                return cwd
            if arg.startswith("/"):
                return posixpath.normpath(arg)
            return posixpath.normpath(posixpath.join(cwd, arg))

        try:
            send("220 northstar-ftp.example (Cove Demo FTP) ready")
            buf = b""
            while not self._stop.is_set():
                chunk = conn.recv(4096)
                if not chunk:
                    break
                buf += chunk
                while b"\n" in buf:
                    raw, buf = buf.split(b"\n", 1)
                    line = raw.rstrip(b"\r").decode("utf-8", errors="replace").strip()
                    if not line:
                        continue
                    parts = line.split(" ", 1)
                    cmd = parts[0].upper()
                    arg = parts[1].strip() if len(parts) > 1 else ""

                    if cmd == "USER":
                        send("331 Password required")
                    elif cmd == "PASS":
                        send("230 Logged in")
                    elif cmd == "SYST":
                        send("215 UNIX Type: L8")
                    elif cmd == "FEAT":
                        send("211-Features:\r\n SIZE\r\n EPSV\r\n PASV\r\n UTF8\r\n211 End")
                    elif cmd == "OPTS":
                        send("200 OK")
                    elif cmd == "TYPE":
                        send(f"200 Type set to {arg or 'I'}")
                    elif cmd == "PWD":
                        send(f'257 "{cwd}" is the current directory')
                    elif cmd == "CWD":
                        target = resolve(arg)
                        if target in REMOTE_TREE:
                            cwd = target
                            send(f'250 Directory changed to "{cwd}"')
                        else:
                            send("550 Directory not found")
                    elif cmd == "EPSV":
                        dport = open_data_listener()
                        send(f"229 Entering Extended Passive Mode (|||{dport}|)")
                    elif cmd == "PASV":
                        dport = open_data_listener()
                        p1, p2 = divmod(dport, 256)
                        send(f"227 Entering Passive Mode (127,0,0,1,{p1},{p2})")
                    elif cmd == "SIZE":
                        entry = find_remote_entry(resolve(arg))
                        if entry and not entry[0]:
                            send(f"213 {entry[4]}")
                        else:
                            send("550 File not found")
                    elif cmd in ("LIST", "NLST"):
                        if not data_listen:
                            send("425 Use PASV or EPSV first")
                            continue
                        target = resolve(arg)
                        send("150 Opening ASCII mode data connection for file list")
                        try:
                            dconn, _ = data_listen.accept()
                            with dconn:
                                dconn.sendall(format_list(target))
                            send("226 Transfer complete")
                        except OSError:
                            send("426 Connection closed")
                        finally:
                            close_data_listener()
                    elif cmd == "RETR":
                        if not data_listen:
                            send("425 Use PASV or EPSV first")
                            continue
                        target = resolve(arg)
                        entry = find_remote_entry(target)
                        if not entry or entry[0]:
                            close_data_listener()
                            send("550 File not found")
                            continue
                        total_size = entry[4]
                        rate = entry[7]
                        send(f"150 Opening BINARY mode data connection ({total_size} bytes)")
                        try:
                            dconn, _ = data_listen.accept()
                            with dconn:
                                block = b"CoveDemoPayload0" * 4096  # 64 KiB
                                sent = 0
                                start_t = time.monotonic()
                                while sent < total_size and not self._stop.is_set():
                                    n = min(len(block), total_size - sent)
                                    dconn.sendall(block[:n])
                                    sent += n
                                    if rate > 0:
                                        expected = sent / rate
                                        elapsed = time.monotonic() - start_t
                                        if expected > elapsed:
                                            time.sleep(min(0.05, expected - elapsed))
                            send("226 Transfer complete")
                        except OSError:
                            send("426 Transfer aborted")
                        finally:
                            close_data_listener()
                    elif cmd == "STOR":
                        if not data_listen:
                            send("425 Use PASV or EPSV first")
                            continue
                        send("150 Ok to send data")
                        try:
                            dconn, _ = data_listen.accept()
                            with dconn:
                                while dconn.recv(65536):
                                    pass
                            send("226 Transfer complete")
                        except OSError:
                            send("426 Transfer aborted")
                        finally:
                            close_data_listener()
                    elif cmd == "QUIT":
                        send("221 Goodbye")
                        break
                    else:
                        send(f"502 Command {cmd} not implemented")
        except OSError:
            pass
        finally:
            close_data_listener()
            try:
                conn.close()
            except OSError:
                pass


# --- Fake local workspace & Cove config/bookmarks -----------------------------

def populate_local_workspace(workspace: Path):
    workspace.mkdir(parents=True, exist_ok=True)
    for sub in ("assets", "deploy", "dist", "docs"):
        (workspace / sub).mkdir(exist_ok=True)

    files = {
        "CHANGELOG.md": 5_420,
        "Dockerfile": 1_840,
        "README.md": 7_190,
        "nginx-edge.conf": 4_280,
        "package.json": 2_610,
        "release-notes.md": 3_890,
        "schema.sql": 24_500,
        "style.css": 16_320,
        "assets/logo-mark.svg": 2_140,
        "deploy/rollout.sh": 3_120,
        "dist/app-2.4.1.js": 482_304,
        "docs/architecture.md": 9_450,
    }
    base_ts = time.time() - 3600
    for idx, (rel, size) in enumerate(files.items()):
        p = workspace / rel
        p.write_bytes(b"#" * size)
        ts = base_ts - idx * 7200
        os.utime(p, (ts, ts))


def write_demo_config(cfg_dir: Path, local_workspace: Path, expand_drawer: bool,
                      theme_mode: int = 0, save_state: bool = False):
    cfg_dir.mkdir(parents=True, exist_ok=True)

    # Cove reads cove.conf via QSettings::IniFormat
    conf = f"""[appearance]
themeMode={theme_mode}
titleBarMode=1

[view]
showHiddenFiles=false
sidebarVisible=true
localPaneVisible=true
transferDrawerExpanded={"true" if expand_drawer else "false"}

[paths]
defaultLocal={local_workspace}

[transfer]
maxConcurrent=2
bufferSize=262144
autoOpenDrawer=true
preserveTimestamps=true
preservePermissions=true

[connection]
timeout=30
ftpPassiveMode=true
verifyHostKeys=true

[window]
saveState={"true" if save_state else "false"}
"""
    (cfg_dir / "cove.conf").write_text(conf, encoding="utf-8")

    # Realistic fake bookmarks (all RFC 2606 .example domains, no credentials)
    bookmarks = {
        "version": 1,
        "folders": [
            {"id": FOLDER_PROD, "name": "Production", "parentId": "", "sortOrder": 0, "expanded": True},
            {"id": FOLDER_CLOUD, "name": "Cloud Storage", "parentId": "", "sortOrder": 1, "expanded": True},
            {"id": FOLDER_STAGE, "name": "Staging & Docs", "parentId": "", "sortOrder": 2, "expanded": True},
        ],
        "bookmarks": [
            {
                "id": "{5a1b2c3d-0001-4000-8000-000000000001}",
                "name": "Web Cluster 01",
                "protocol": "sftp",
                "host": "web-01.northstar.example",
                "port": 22,
                "username": "deploy",
                "remotePath": "/srv/www/northstar-web",
                "localPath": str(local_workspace),
                "authMethod": 1,
                "keyPath": "",
                "folderId": FOLDER_PROD,
                "sortOrder": 0,
                "savePassword": False,
                "s3Bucket": "",
                "s3Region": "",
                "s3AccessKey": "",
                "lastUsed": "2026-12-30T10:12:00",
            },
            {
                "id": "{5a1b2c3d-0002-4000-8000-000000000002}",
                "name": "Release Archive",
                "protocol": "ftps",
                "host": "releases.northstar.example",
                "port": 21,
                "username": "release-bot",
                "remotePath": "/pub/releases",
                "localPath": "",
                "authMethod": 0,
                "keyPath": "",
                "folderId": FOLDER_PROD,
                "sortOrder": 1,
                "savePassword": False,
                "s3Bucket": "",
                "s3Region": "",
                "s3AccessKey": "",
                "lastUsed": "2026-12-29T22:05:00",
            },
            {
                "id": "{5a1b2c3d-0003-4000-8000-000000000003}",
                "name": "Backup Node EU",
                "protocol": "scp",
                "host": "eu-west-02.northstar.example",
                "port": 22,
                "username": "backup",
                "remotePath": "/var/backups",
                "localPath": "",
                "authMethod": 2,
                "keyPath": "",
                "folderId": FOLDER_PROD,
                "sortOrder": 2,
                "savePassword": False,
                "s3Bucket": "",
                "s3Region": "",
                "s3AccessKey": "",
                "lastUsed": "2026-12-29T04:00:00",
            },
            {
                "id": "{5a1b2c3d-0004-4000-8000-000000000004}",
                "name": "Media CDN Bucket",
                "protocol": "s3",
                "host": "s3.amazonaws.com",
                "port": 443,
                "username": "",
                "remotePath": "/",
                "localPath": "",
                "authMethod": 0,
                "keyPath": "",
                "folderId": FOLDER_CLOUD,
                "sortOrder": 0,
                "savePassword": False,
                "s3Bucket": "northstar-media-prod",
                "s3Region": "us-east-1",
                "s3AccessKey": "",
                "lastUsed": "2026-12-28T16:40:00",
            },
            {
                "id": "{5a1b2c3d-0005-4000-8000-000000000005}",
                "name": "Edge Static R2",
                "protocol": "s3",
                "host": "demo.r2.cloudflarestorage.com",
                "port": 443,
                "username": "",
                "remotePath": "/",
                "localPath": "",
                "authMethod": 0,
                "keyPath": "",
                "folderId": FOLDER_CLOUD,
                "sortOrder": 1,
                "savePassword": False,
                "s3Bucket": "edge-static",
                "s3Region": "auto",
                "s3AccessKey": "",
                "lastUsed": "2026-12-27T11:15:00",
            },
            {
                "id": "{5a1b2c3d-0006-4000-8000-000000000006}",
                "name": "Staging App",
                "protocol": "sftp",
                "host": "staging.northstar.example",
                "port": 2222,
                "username": "ops",
                "remotePath": "/var/www/app",
                "localPath": "",
                "authMethod": 2,
                "keyPath": "",
                "folderId": FOLDER_STAGE,
                "sortOrder": 0,
                "savePassword": False,
                "s3Bucket": "",
                "s3Region": "",
                "s3AccessKey": "",
                "lastUsed": "2026-12-28T09:30:00",
            },
            {
                "id": "{5a1b2c3d-0007-4000-8000-000000000007}",
                "name": "Team Docs",
                "protocol": "webdavs",
                "host": "files.northstar.example",
                "port": 443,
                "username": "docs",
                "remotePath": "/shared/engineering",
                "localPath": "",
                "authMethod": 0,
                "keyPath": "",
                "folderId": FOLDER_STAGE,
                "sortOrder": 1,
                "savePassword": False,
                "s3Bucket": "",
                "s3Region": "",
                "s3AccessKey": "",
                "lastUsed": "2026-12-26T14:20:00",
            },
        ],
    }

    import json
    (cfg_dir / "bookmarks.json").write_text(json.dumps(bookmarks, indent=2), encoding="utf-8")


# (shot name, theme, size, connect_ftp, grab_target, delay_ms, run_transfers)
SHOTS = [
    ("main-dark", "dark", "1340x820", True, "", 1200, False),
    ("main-light", "light", "1340x820", True, "", 1200, False),
    ("transfers-dark", "dark", "1340x840", True, "transfers", 2400, True),
    ("quick-connect-dark", "dark", "1340x820", False, "", 500, False),
    ("settings-dark", "dark", "1340x820", False, "settings:0", 500, False),
    ("settings-light", "light", "1340x820", False, "settings:1", 500, False),
    ("connect-dark", "dark", "1340x820", False, "connect", 500, False),
]


def render_shots(cove_bin: Path, out_dir: Path, scale: float, only, ftp_port: int):
    out_dir.mkdir(parents=True, exist_ok=True)
    failed = []

    # Use a clean, personal-path-free demo root in /tmp
    demo_root = Path("/tmp/cove-demo")
    demo_home = demo_root / "home"
    local_ws = demo_root / "northstar-web"
    dl_dir = demo_root / "downloads"
    if demo_root.exists():
        import shutil
        shutil.rmtree(demo_root)
    demo_home.mkdir(parents=True, exist_ok=True)
    populate_local_workspace(local_ws)
    dl_dir.mkdir(parents=True, exist_ok=True)

    try:
        for name, theme, size, connect_ftp, target, delay_ms, run_transfers in SHOTS:
            if only and name not in only:
                continue

            with tempfile.TemporaryDirectory(prefix="cove-shot-cfg-") as cfg_tmp:
                cfg_dir = Path(cfg_tmp)
                theme_mode = 2 if theme == "dark" else 1
                is_settings = target.startswith("settings")
                write_demo_config(cfg_dir, local_ws, expand_drawer=run_transfers,
                                  theme_mode=theme_mode, save_state=is_settings)

                env = {
                    k: v for k, v in os.environ.items()
                    if k not in ("DISPLAY", "WAYLAND_DISPLAY", "QT_SCALE_FACTOR")
                }
                xdg_runtime = cfg_dir / "xdg-runtime"
                xdg_runtime.mkdir(mode=0o700)
                env.update({
                    "HOME": str(demo_root / "home"),
                    "QT_QPA_PLATFORM": "offscreen",
                    "QT_SCALE_FACTOR": str(scale),
                    "DBUS_SESSION_BUS_ADDRESS": "unix:path=/nonexistent",
                    "XDG_CONFIG_HOME": str(cfg_dir / "xdg-config"),
                    "XDG_DATA_HOME": str(cfg_dir / "xdg-data"),
                    "XDG_CACHE_HOME": str(cfg_dir / "xdg-cache"),
                    "XDG_RUNTIME_DIR": str(xdg_runtime),
                    "LANG": "en_US.UTF-8",
                    "LC_ALL": "en_US.UTF-8",
                    "LANGUAGE": "en",
                })
                if target:
                    env["COVE_GRAB_TARGET"] = target
                if run_transfers:
                    # Clean download targets so each run starts fresh
                    for f in dl_dir.iterdir():
                        f.unlink()
                    specs = [
                        f"download|/srv/www/northstar-web/release-2.4.1.tar.gz|{dl_dir / 'release-2.4.1.tar.gz'}",
                        f"upload|{local_ws / 'nginx-edge.conf'}|/srv/www/northstar-web/configs/nginx-edge.conf",
                        f"download|/srv/www/northstar-web/postgres-nightly.sql.zst|{dl_dir / 'postgres-nightly.sql.zst'}",
                        f"download|/srv/www/northstar-web/site-assets-bundle.zip|{dl_dir / 'site-assets-bundle.zip'}",
                    ]
                    env["COVE_GRAB_TRANSFERS"] = ";".join(specs)

                out_file = out_dir / f"{name}.png"
                cmd = [
                    str(cove_bin),
                    "--config-dir", str(cfg_dir),
                    "--theme", theme,
                    "--titlebar", "integrated",
                    "--size", size,
                    "--delay", str(delay_ms),
                    "--grab", str(out_file),
                ]
                if connect_ftp:
                    cmd += ["--connect", f"ftp://deploy:demo@localhost:{ftp_port}/srv/www/northstar-web"]

                result = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=60)
                ok = result.returncode == 0 and out_file.exists() and out_file.stat().st_size > 0
                if not ok:
                    failed.append(name)
                print(f"{name}: {'ok' if ok else 'FAILED'}")
                for line in result.stderr.splitlines():
                    if line.strip() and "does not support" not in line and "QStandardPaths" not in line:
                        print(f"    {line}")
    finally:
        import shutil
        if demo_root.exists():
            shutil.rmtree(demo_root, ignore_errors=True)

    return failed


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--cove", type=Path, default=ROOT / "build" / "cove")
    parser.add_argument("--out", type=Path, default=ROOT / "docs" / "screenshots")
    parser.add_argument("--scale", type=float, default=1.5, help="device pixel ratio (default 1.5)")
    parser.add_argument("--only", help="comma-separated shot names: " + ", ".join(s[0] for s in SHOTS))
    args = parser.parse_args()

    if not args.cove.exists():
        sys.exit(f"{args.cove} not found; build Cove first or pass --cove")
    only = set(args.only.split(",")) if args.only else None

    ftp = DemoFtpServer()
    ftp.start()
    try:
        failed = render_shots(args.cove, args.out, args.scale, only, ftp.port)
    finally:
        ftp.stop()

    if failed:
        sys.exit("failed: " + ", ".join(failed))


if __name__ == "__main__":
    main()
