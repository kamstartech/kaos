# SailfishOS App/Package Repo (zypper-installable, not direct injection)

For installing a locally-built SailfishOS RPM (e.g. an mb2-built app like `kspotify`) onto the device via `zypper` — as opposed to `mb2 deploy`, which pushes+installs directly and bypasses any repo — there are two options:

## Real online repo (preferred — reachable from anywhere, survives USB/LAN reconnects)
A real, already-configured SailfishOS package repo exists at **kamstar.tech**, served by nginx on a remote server:
- Remote server: `<repo-server>`. The real SSH login is in the local root `CLAUDE.md`, because this repo is public
- Web root for this repo: `/var/www/sailfishos/updates/<device>/` (e.g. `/var/www/sailfishos/updates/perseus/`) — served at `https://kamstar.tech/sailfishos/updates/<device>/`
- Live nginx config: `/etc/nginx/sites-enabled/kamstar.tech` on that server (the `ota-server/nginx.conf` file in this repo is a stale draft with a different, unused path — `/var/www/kamstar.tech/sailfishos/` — do not follow it)

**Publish a new/updated RPM:**
```bash
scp path/to/package-version.aarch64.rpm <repo-server>:/var/www/sailfishos/updates/perseus/
ssh <repo-server> 'cd /var/www/sailfishos/updates/perseus/ && createrepo_c --general-compress-type=gz --update .'
```
**`--general-compress-type=gz` is required** — this server's `createrepo_c` defaults to zstd (`.xml.zst`) metadata, which this device's `libzypp` cannot fetch/parse (fails silently: `zypper refresh` reports "No such file or directory" for the `.zst` metadata file even though it's genuinely reachable over HTTPS — not a network problem, a compression-format-support problem). If repodata ever gets regenerated without this flag (e.g. by `--update` picking up someone else's default), delete `repodata/` and regenerate from scratch with the flag.

**On-device, one-time repo registration:**
```bash
devel-su zypper ar https://kamstar.tech/sailfishos/updates/perseus/ <reponame>
devel-su zypper --no-gpg-checks refresh <reponame>   # packages here are unsigned
```
**Then to install/update:**
```bash
devel-su zypper --no-gpg-checks install <package>            # first install
devel-su zypper --no-gpg-checks install --force <package>     # reinstall same version-release after a rebuild (zypper won't touch it otherwise, since the RPM's Version/Release didn't change)
```

## Local LAN fallback (only if the online repo is unreachable)
Serve the local `mb2 build` output directory directly and point the device at this host's LAN IP:
```bash
cd ~/hadk/droid-local-repo/<device>/
createrepo_c -x '.corrupt-backup/*' -x 'repo/*' .   # repo/ is a stale/differently-purposed subdir, always exclude it
python3 -m http.server 8000 --bind 0.0.0.0 --directory ~/hadk/droid-local-repo/<device>/
```
Bind to `0.0.0.0`, not a specific IP — the USB-tether interface's IP address is **not stable across reconnects** (seen jumping between `192.168.2.3` and `192.168.2.7` in the same session), and a stale bind silently breaks the repo until noticed. Then on-device: `devel-su zypper ar -f http://<host-lan-ip>:8000/ <reponame>`.
