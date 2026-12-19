# DEEP ΔΙΑΣΤΗΜΑ

**DEEP DIASTEMA V1** is Radio Deep Underground’s first broadcast processing plug-in. It’s designed for independent stations that use AzuraCast to stream **deep house and other electronic music**.

**Linux Server Edition 0.19 · Installer v0.19.2** · DSP 0.11.0 · [GPL-3.0-only](LICENSE)

[Install v0.19.2 on Linux](#install-v0192-on-linux) · [Open the dashboard](#open-deep-in-your-browser) · [Check compatibility](#compatibility--testing)

![DEEP web controls in Smart mode with the RDU Signature Deep Punch preset, spectrum, stereo scope and output meters](assets/deep-diastema-web.png)

*DEEP Web Control 0.19 for Linux in Smart mode. This offline demo uses the RDU Signature Deep Punch preset, simulated station responses and locally processed test noise. Some controls are still in French.*

## From one record to the next

A quiet deep house cut follows a loud house record. The bassline comes in, and you reach for the volume knob.

That’s the moment we’re designing DEEP for. We want quieter tracks to hold their own, the kick on a dense master to keep its attack, and the bass to stay solid when the mix folds down to mono.

The **RDU Signature Deep Punch** preset combines transient shaping, multiband compression and peak limiting. Bass Mono is set to 105 Hz to bring the low end toward the center. Automatic gain is optional and off in this preset.

## Where DEEP fits

**Station mix → DEEP → per-stream gain → MP3 encoders**

DEEP runs on the Linux server as a separate LADSPA plug-in with its own web controls. A custom Liquidsoap block inserts it after jingle handling and before the shared encoders.

The current kit targets one AzuraCast station running Docker Compose and Liquidsoap 2.4.x, with shared MP3 encoders at 256 and 128 kbps and no other broadcast processor active.

## Install v0.19.2 on Linux

> **Schedule downtime before installing.** Back up the station, Compose files and current processor settings. After confirmation, `bash deep.sh install` automatically recreates the AzuraCast container. **All streams on that service will be interrupted.** In our [v0.19.1 test](#compatibility--testing), both MP3 streams were unavailable locally for **about 11–12 seconds** during container recreation. Allow extra time and test off air first.

For a fresh installation, DEEP keeps the current local AzuraCast image and station volumes. It waits for AutoDJ to return and verifies both read-only mounts before enabling DEEP. The installer replaces the selected AutoDJ processor and enables shared encoders. You do not need to run a separate Docker Compose command. Existing installations are not migrated automatically.

**Requirements**

- Linux on `x86_64` or `aarch64` with Bash, Python 3.8 or later, curl, OpenSSL, `flock` and `sha256sum`.
- Local Docker access with Compose v2, a writable `docker-compose.yml` with no existing override, and access to the build images and packages.
- One running AzuraCast station with persistent configuration, Liquidsoap 2.4.x and two MP3 outputs using `libmp3lame` at 128 and 256 kbps. DEEP uses shared encoders for both.
- No pending station changes, an empty Liquidsoap custom field before the encoders, and TCP port 8443 available on the server’s private IPv4 address for HTTPS controls.

### Download and verify v0.19.2

Download the installer from [v0.19.2](https://github.com/radiodeepunderground/deep-diastema/releases/tag/v0.19.2). This maintenance release cleans up the purge script and its tests. The DSP is unchanged and the dashboard still displays 0.19. Existing stations do not need to reinstall DEEP.

Run this block in Bash on the Linux server under the account you will use for maintenance. No GitHub account, Git installation or SSH key is required. The URL and checksum are fixed to v0.19.2. The command stops if the download fails, the checksum differs or `~/deep-diastema` already exists.

```bash
(
  set -eu
  umask 077
  cd "$HOME"
  tmp=$(mktemp .deep-XXXXXXXX)
  trap 'rm -f -- "$tmp"' EXIT
  sha=e4c7101dd78d9f8e2feb1fe6ca5f1539a5183fb0de0110131703408fb40114a7
  repo=https://github.com/radiodeepunderground/deep-diastema
  url="$repo/releases/download/v0.19.2/deep.sh"
  curl -fsSL --proto '=https' --proto-redir '=https' "$url?sha256=$sha" -o "$tmp"
  printf '%s  %s\n' "$sha" "$tmp" | sha256sum -c -
  mkdir -m 700 deep-diastema
  mv "$tmp" deep-diastema/deep.sh
  bash deep-diastema/deep.sh install
)
```

Check the station name and private network, then retype the server IP to confirm. The installer configures Liquidsoap and saves **RDU Signature Deep Punch** as the startup preset. Keep the web password, HTTPS fingerprint, original script and maintenance directory.

For a manual installation, download [deep.sh](https://github.com/radiodeepunderground/deep-diastema/releases/download/v0.19.2/deep.sh) and [deep.sh.sha256](https://github.com/radiodeepunderground/deep-diastema/releases/download/v0.19.2/deep.sh.sha256) together. In a new private `~/deep-diastema` directory, run `sha256sum -c deep.sh.sha256` before `bash deep.sh install`. Continue only if the result is `deep.sh: OK`.

<details>
<summary>Alternative for users following the latest release</summary>

## Install from the Linux terminal

> **Plan for a stream interruption.** During our [v0.19.1 test](#compatibility--testing), the full installation took 1 minute 43 seconds. Local MP3 requests failed for 11.50 s at 128 kbps and 10.50 s at 256 kbps. Allow extra time for listeners to reconnect.

This alternative resolves the [latest GitHub release](https://github.com/radiodeepunderground/deep-diastema/releases/latest) and checks the downloaded file against the SHA-256 below. If the latest release changes, the check can fail. For v0.19.2, use the [version-specific command](#install-v0192-on-linux) above. Run only one installation method.

```bash
(
  set -eu
  umask 077
  cd "$HOME"
  tmp=$(mktemp .deep-XXXXXXXX)
  trap 'rm -f -- "$tmp"' EXIT
  sha=e4c7101dd78d9f8e2feb1fe6ca5f1539a5183fb0de0110131703408fb40114a7
  repo=https://github.com/radiodeepunderground/deep-diastema
  url=$(curl -fsS --proto '=https' -o /dev/null -w '%{redirect_url}' \
    "$repo/releases/latest/download/deep.sh")
  [[ "$url" == "$repo"/releases/download/*/deep.sh ]] || exit 1
  curl -fsSL --proto '=https' --proto-redir '=https' "$url?sha256=$sha" -o "$tmp"
  printf '%s  %s\n' "$sha" "$tmp" | sha256sum -c -
  mkdir -m 700 deep-diastema
  mv "$tmp" deep-diastema/deep.sh
  bash deep-diastema/deep.sh install
)
```

</details>

## Open DEEP in your browser

After installation, open a browser on the same private network and go to **`https://<server-ip>:8443/`**.

The installer prints the exact address and certificate fingerprint. Compare the fingerprint before you [sign in](docs/Linux.md#open-the-web-dashboard). To display the address again and check the installation, run this command on the server.

```bash
cd "$HOME/deep-diastema" && bash deep.sh check
```

The first check should confirm read-only mounts and matching checksums for both `deepdiastemaserver.so` and `rdu-control-016`. If either check fails, review the [recovery notes](docs/Linux.md#confirm-and-check-the-installation) before retrying. Verify the preset and the −2.7 dBTP ceiling in the dashboard, then measure the decoded peaks on both MP3 streams separately.

## Linux commands

Run these commands from `~/deep-diastema` as the original installation user. Save temporary settings before switching DEEP off or on. If the server has multiple interfaces, specify its private IPv4 address with `--ip ADDRESS/PREFIX`. Replace both placeholders. The default prefix is /24.

| Command | What it does |
| --- | --- |
| `bash deep.sh --help` | List the available commands and options. |
| `bash deep.sh install` | Install DEEP on a fresh station or reinstall after a purge. Automatically recreate the AzuraCast container and verify both mounts. All streams on the service are interrupted. |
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

Keep the exact script that installed DEEP. Purge compares the installed files with its embedded copy and can reject a different build, even if both are labelled v0.19. Back up the station and any settings you want to keep outside the DEEP directories. Start with the matching `--dry-run` command and check the station name and address. **If DEEP is installed, both removal commands recreate the AzuraCast service and interrupt its streams.** Schedule downtime and verify both streams afterwards.

- **Keep your presets.** Run `bash deep.sh uninstall` and retype the station short name. The retained files will block a fresh installation.
- **Erase DEEP permanently.** Run `bash deep.sh purge` and type `PURGE` followed by a space and the exact station short name. This deletes the startup settings, presets, credentials, dashboard volumes, local dashboard image tag, DEEP binaries, saved Compose override, maintenance kit and recovery files. You can also run it after `uninstall` to erase the remaining data without another restart.
- **Reinstall.** Use the retained script to run `bash deep.sh install` and then `bash deep.sh check`. Save the new password and verify the new HTTPS certificate fingerprint.

Purge expects a single recognized maintenance kit and a standard Compose installation. Unexpected files, shared DEEP volumes or ambiguous backups can block it. If it stops, review what remains before retrying. Deleted data cannot be recovered by the installer.

## What we’ve measured

With an earlier build, we measured both MP3 streams on one station after decoding, first for six minutes and then for three. We set the limiter ceiling to −2.7 dBTP and applied the gains below after DEEP.

| MP3 stream | Gain before encoding | Highest decoded true peak |
| --- | ---: | ---: |
| 256 kbps | −0.5 dB | −3.11 dBTP |
| 128 kbps | −1.6 dB | −4.08 dBTP |

Other tracks may peak higher. To judge kick attack and bass definition, we still need to compare the same tracks with and without processing at matched loudness.

## Compatibility & Testing

We compared two full installations on separate isolated Ubuntu 24.04 x86_64 virtual machines with Docker Compose 2.40.3 and Liquidsoap 2.4.7. The v0.19 run took **105 seconds** including download. The v0.19.1 installer took **103 seconds** after download. The table shows only the time the local streams were unavailable during container recreation.

| MP3 output | v0.19 | v0.19.1 | Observed reduction |
| --- | ---: | ---: | ---: |
| 128 kbps | 15.41 s | 11.50 s | 3.91 s |
| 256 kbps | 15.29 s | 10.50 s | 4.79 s |

We paused one second between local requests for 1,024 bytes from each stream. We measured from the first failed request to the next successful one. These are estimates from one full installation per version. Server load, listener buffering and reconnect delays can change the audible gap.

During shutdown, v0.19.1 briefly polls Supervisor in the old container. This can shorten waits between service groups without changing Docker shutdown timeouts. If polling is unavailable, normal recreation still proceeds. In three additional pairs of container recreations, median local downtime fell from 16.11 to 12.10 seconds on both outputs.

The first `bash deep.sh check` reported zero discrepancies. Both read-only mounts were active, all 35 settings matched **RDU Signature Deep Punch**, and the HTTPS dashboard received live meter data. Both outputs returned in stereo at 44.1 kHz. On v0.19, a second installation attempt stopped without restarting either container.

The station used silence. See the [validation notes](docs/Validation.md#isolated-station-trials) for earlier trials.

The timings above apply to v0.19 and v0.19.1. We tested v0.19.2 offline only. The suite checks the terminal instructions, dashboard, installation recovery, removal and purge with simulated station responses. Test this exact build off air before using it on a live station. Listening comparisons at matched loudness and measurements of both decoded streams are still needed.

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

If you try DEEP on your station, tell us which transition still makes you reach for the volume knob. Include your AzuraCast and Liquidsoap versions and the preset you used.
