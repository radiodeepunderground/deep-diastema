# DEEP ΔΙΑΣΤΗΜΑ

**DEEP DIASTEMA V1** is Radio Deep Underground’s first broadcast processing plug-in. It’s designed for independent stations that use AzuraCast to stream **deep house and other electronic music**.

> **In development.** No public download yet. We’ve tested installation, removal, purge and reinstallation on an isolated AzuraCast station using silence.

![DEEP web controls in Smart mode with the RDU Signature Deep Punch preset, spectrum, stereo scope and output meters](assets/deep-diastema-web.png)

*DEEP Web Control in Smart mode. This offline demo uses the RDU Signature Deep Punch preset, simulated station responses and locally processed test noise. Some controls are still in French.*

## From one record to the next

A quiet deep house cut follows a loud house record. The bassline comes in, and you reach for the volume knob.

That’s the moment we’re designing DEEP for. We want quieter tracks to hold their own, the kick on a dense master to keep its attack, and the bass to stay solid when the mix folds down to mono.

The **RDU Signature Deep Punch** preset combines transient shaping, multiband compression and peak limiting. Bass Mono is set to 105 Hz to bring the low end toward the center. Automatic gain is optional and off in this preset.

## Where DEEP fits

**Station mix → DEEP → per-stream gain → MP3 encoders**

DEEP runs on the Linux server as a separate LADSPA plug-in with its own web controls. A custom Liquidsoap block inserts it after jingle handling and before the shared encoders.

The current kit targets one AzuraCast station running Docker Compose and Liquidsoap 2.4.x, with shared MP3 encoders at 256 and 128 kbps and no other broadcast processor active.

## Open DEEP in your browser

Once installed, DEEP runs on your Linux server. You can control the plug-in from a browser on the same private network at **`https://<server-ip>:8443/`**.

The installer prints the exact address for your server. To display it again, run `bash deep.sh check` on that server. See the [sign-in instructions](docs/Linux.md#open-the-web-dashboard).

## Installation

For a fresh installation from this private repository, use [GitHub over SSH](#private-installation-over-ssh) directly on the Linux server. You can also [download the two files manually](#manual-download). Choose one method. Both use the same standalone installer, which bundles the source and license. See the [Linux command reference](#linux-commands) for maintenance and removal.

> **Before you start**, back up the station, its Compose files and your current processor settings. Test off air first. DEEP replaces any processor selected in AutoDJ and enables encoder sharing. Expect a brief AutoDJ interruption during installation and whenever DEEP is enabled or disabled.

**Requirements**

- Linux on `x86_64` or `aarch64` with Bash, Python 3.8 or later, curl, OpenSSL, `flock` and `sha256sum`.
- Local Docker access with Compose v2, a writable `docker-compose.yml` with no existing override, and access to the build images and packages.
- One running AzuraCast station with persistent configuration, Liquidsoap 2.4.x and two MP3 outputs using `libmp3lame` at 128 and 256 kbps. DEEP uses shared encoders for both.
- No pending station changes, an empty Liquidsoap custom field before the encoders, and TCP port 8443 available on the server’s private IPv4 address for HTTPS controls.

## Private installation over SSH

Use the Linux account that will maintain DEEP. You need Git, the OpenSSH client and read access to this repository. If the server already has an authorized SSH key, skip the key setup.

### Set up read access if needed

1. On the server, run `mkdir -p -m 700 "$HOME/.ssh"`, then generate a dedicated key with `ssh-keygen -t ed25519 -f "$HOME/.ssh/deep_diastema"`. Use an unused filename and keep the private key on the server.
2. In this repository, open **Settings → Deploy keys → Add deploy key**. Paste only the contents of `~/.ssh/deep_diastema.pub`, leave **Allow write access** unchecked and click **Add key**. See [GitHub’s deploy key guide](https://docs.github.com/en/authentication/connecting-to-github-with-ssh/managing-deploy-keys).
3. To use that key in this terminal, run `export GIT_SSH_COMMAND='ssh -i ~/.ssh/deep_diastema -o IdentitiesOnly=yes'`. On first connection, compare the host fingerprint with [GitHub’s published fingerprints](https://docs.github.com/en/authentication/keeping-your-account-and-data-secure/githubs-ssh-key-fingerprints) before accepting it.

### Clone, verify and install

Run this block in Bash for a fresh installation. It stops if the destination exists, cloning fails or the checksum does not match. The installer asks you to verify the station and private network before you retype the server IP to confirm.

```bash
(
  set -eu
  umask 077
  dest="$HOME/deep-diastema"
  if [ -e "$dest" ] || [ -L "$dest" ]; then
    printf 'Already exists: %s\n' "$dest" >&2
    exit 1
  fi
  git clone --depth 1 --branch main --single-branch \
    git@github.com:radiodeepunderground/deep-diastema.git "$dest"
  cd "$dest"
  git rev-parse HEAD
  sha256sum -c deep.sh.sha256
  bash deep.sh install
)
```

After installation, run `cd "$HOME/deep-diastema" && bash deep.sh check`. Save the new web password and certificate fingerprint. Verify **RDU Signature Deep Punch** and the −2.7 dBTP ceiling in the dashboard. Check both decoded MP3 streams separately.

If you used a temporary deploy key, remove it from GitHub after the download is verified. Run `unset GIT_SSH_COMMAND` if you set it above. Keep the generated `maintenance-*` directory private and out of Git.

## Manual download

Download [deep.sh](deep.sh) and [deep.sh.sha256](deep.sh.sha256) from the same commit using GitHub’s **Download raw file** button.

1. Use the same Linux account for installation and maintenance. Create a private directory with `mkdir -m 700 "$HOME/deep-diastema"` and copy both files there. If the directory already exists, inspect it before proceeding. Run `cd "$HOME/deep-diastema"` and `sha256sum -c deep.sh.sha256`. Continue only if it reports `deep.sh: OK`.
2. From that directory, run `bash deep.sh install`. Check the station and private network shown, then retype the server’s IP address to confirm.
3. The installer activates DEEP and saves **RDU Signature Deep Punch** as the startup preset. No manual Liquidsoap edits are needed. Keep the web password, HTTPS fingerprint, maintenance directory and script safe.
4. Run `bash deep.sh check`. Verify the preset and the −2.7 dBTP ceiling in the web controls, then check both decoded streams. Measure decoded peaks separately.

The first check may report two pending mounts. They take effect when the container is recreated with the Compose override loaded. A restart alone won’t apply them. Run the check again after recreation.

## Install from the Linux terminal

**Public releases only.** The command below needs a public GitHub release with the matching `deep.sh` asset. For the private repository, use the [SSH instructions](#private-installation-over-ssh) above. You can also [build locally](docs/Linux.md#build-locally).

Run this block in Bash on the Linux server under the account you will use for maintenance. It verifies the download before creating `~/deep-diastema` and stops if that directory already exists.

```bash
(
  set -eu
  umask 077
  cd "$HOME"
  tmp=$(mktemp .deep-XXXXXXXX)
  trap 'rm -f -- "$tmp"' EXIT
  curl -fsSL --proto '=https' --proto-redir '=https' \
    https://github.com/radiodeepunderground/deep-diastema/releases/latest/download/deep.sh -o "$tmp"
  printf '%s  %s\n' '46b37e73e840261c4b24ba0acd70612b48e5056beb6a5c89158933be0f33acc2' "$tmp" | sha256sum -c -
  mkdir -m 700 deep-diastema
  mv "$tmp" deep-diastema/deep.sh
  bash deep-diastema/deep.sh install
)
```

Confirm the server IP when prompted. Keep the credentials and run `cd "$HOME/deep-diastema" && bash deep.sh check` after installation.

## Linux commands

Run these commands from `~/deep-diastema` as the original installation user. Save temporary settings before switching DEEP off or on. If the server has multiple interfaces, specify its private IPv4 address with `--ip ADDRESS/PREFIX`. Replace both placeholders. The default prefix is /24.

| Command | What it does |
| --- | --- |
| `bash deep.sh --help` | List the available commands and options. |
| `bash deep.sh install` | Install DEEP on a fresh station or reinstall after a purge. This restarts AutoDJ. |
| `bash deep.sh check` | Check files, mounts, web controls, the engine, startup preset and configured stream gains. Exit code 2 flags discrepancies. |
| `bash deep.sh repair` | Review proposed repairs and confirm before restoring missing files or restarting stopped web controls. |
| `bash deep.sh off` | Restore the saved AutoDJ settings and remove the DEEP block. Keep DEEP and its presets installed. |
| `bash deep.sh on` | Reactivate DEEP when the pre-encoder field is empty. |
| `bash deep.sh config` | Print the standard Liquidsoap block for inspection. Installation already inserts it automatically. |
| `bash deep.sh uninstall --dry-run` | Preview removal without making changes. |
| `bash deep.sh uninstall` | Restore saved AutoDJ options, remove the plug-in and dashboard, and keep the presets, credentials and recovery files. |
| `bash deep.sh purge --dry-run` | Check the target and the files and volumes eligible for permanent removal. No changes are made. |
| `bash deep.sh purge` | Permanently erase DEEP data and remove DEEP if still installed. Keep the standalone installer for a fresh installation. |

### Remove DEEP or start fresh

Back up the station and any settings you want to keep outside the DEEP directories. Start with the matching `--dry-run` command and check the station name and address. **If DEEP is installed, both removal commands recreate the AzuraCast service and interrupt its streams.** Schedule downtime and verify both streams afterwards.

- **Keep your presets.** Run `bash deep.sh uninstall` and retype the station short name. The retained files will block a fresh installation.
- **Erase DEEP permanently.** Run `bash deep.sh purge` and type `PURGE` followed by a space and the exact station short name. This deletes the startup settings, presets, credentials, dashboard volumes, local dashboard image tag, DEEP binaries, saved Compose override, maintenance kit and recovery files. You can also run it after `uninstall` to erase the remaining data without another restart.
- **Reinstall.** Use the retained script to run `bash deep.sh install` and then `bash deep.sh check`. Save the new password and verify the new HTTPS certificate fingerprint.

Purge expects a single recognized maintenance kit and a standard Compose installation. Unexpected files, shared DEEP volumes or ambiguous backups can block it. If it stops, review what remains before retrying. Deleted data cannot be recovered by the installer.

## What we’ve measured

On one existing station, we measured both MP3 streams after decoding, first for six minutes and then for three. We set the limiter ceiling to −2.7 dBTP and applied the gains below after DEEP.

| MP3 stream | Gain before encoding | Highest decoded true peak |
| --- | ---: | ---: |
| 256 kbps | −0.5 dB | −3.11 dBTP |
| 128 kbps | −1.6 dB | −4.08 dBTP |

Other tracks may peak higher. To judge kick attack and bass definition, we still need to compare the same tracks with and without processing at matched loudness.

## Compatibility & Testing

We ran four tests with silent sources on isolated AzuraCast stations.

- **Private installation over SSH.** We cloned [commit 9889888](https://github.com/radiodeepunderground/deep-diastema/commit/98898883c5f4993ef3e298f059c0da7b95c008fb) directly from Linux using a temporary read-only deploy key. We verified the checksum, revoked the key and confirmed that GitHub denied further access. After installation and container recreation, all 35 settings matched the preset and both MP3 outputs were available.
- **First installation.** On Ubuntu 24.04 with Liquidsoap 2.4.7, we installed DEEP on a fresh station and recreated the container using the same image. All 35 preset settings were intact and both MP3 outputs ran at 128 and 256 kbps.
- **AzuraCast upgrade.** We upgraded from 0.24.0 to 0.24.1 with Liquidsoap 2.4.6 on both versions. All 35 saved settings and both presets survived the upgrade. We verified both MP3 outputs and switched DEEP off and back on without manually editing Liquidsoap.
- **Purge and reinstall.** With Liquidsoap 2.4.7, we verified that purge restored the original AutoDJ settings and preserved the main Compose file and AzuraCast volumes. Reinstallation created a new certificate and new DEEP volumes. After container recreation, all 35 settings matched the startup preset and both stereo MP3 outputs ran at 44.1 kHz. A separate purge after uninstall left the station processes running.

These results apply to the development builds tested. They don’t guarantee compatibility with the latest revision, other AzuraCast versions or a Liquidsoap upgrade. The silent tests verified operation and stream formats. Assessing musical dynamics and decoded peaks requires real program audio.

## Development

### Run the tests

From the repository root, build and run the synthetic audio tests. The WAV test also requires FFmpeg and ffprobe.

```bash
bash tools/build.sh
bash tests/wav.sh
```

For the complete local suite, run `bash tests/offline.sh`. It also uses Python 3.9+, Node.js, the PHP CLI and OpenSSL with `-addext` support. It opens a temporary HTTPS listener on loopback. Docker operations are simulated. No music, station access or audio device is required.

### Signal path

Liquidsoap loads the LADSPA plug-in before the shared encoders. The station preset **RDU Signature Deep Punch** uses Bass Mono at 105 Hz, transient shaping, multiband compression and a limiter set to −2.7 dBTP. Automatic gain is off by default in this preset.

```text
Stereo input → Restore → Input gain → Spatial and tone controls
             → Presence → Lazer FM → Multiband → Output gain → Limiter
             → Per-stream gain → MP3 encoders (AzuraCast only)
```

The output gain follows compression. Presets from earlier builds can therefore sound different with identical settings. Bypass crossfades over 5 ms to the original signal at the same latency. The original signal can exceed the limiter ceiling.

The [LADSPA adapter](plugins/ladspa/processor.hpp) exposes 35 controls. The station dashboard reads meters after the limiter and before the encoder gains. The [WAV utility](tools/render.sh) runs the spatial stage alone. Use the full plug-in to evaluate dynamics.

## License

The DEEP DIASTEMA source code is licensed under the [GNU General Public License, version 3 only](LICENSE). SPDX identifier `GPL-3.0-only`.

The Linux installer bundles the source and license. No station data, recordings or prebuilt plug-ins are included in this repository.

## Built with independent stations in mind

We plan to release DEEP as free, open-source software, supported by voluntary donations. The Linux kit includes the GPL-3.0-only license. We haven’t chosen a donation platform yet.

When testing opens, we’d love to hear from other stations. Which transition still makes you reach for the volume knob?
