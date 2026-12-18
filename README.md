# DEEP ΔΙΑΣΤΗΜΑ

**DEEP DIASTEMA V1** is Radio Deep Underground’s first broadcast processing plug-in. It’s designed for independent stations that use AzuraCast to stream **deep house and other electronic music**.

> **In development.** No public download yet. We’ve tested a first installation on an isolated AzuraCast station using a silent source.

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

## Installation

The standalone Linux installer `deep.sh` is not yet available for download. Once released, it will run directly on the station server. You won’t need a Mac or a copy of this repository.

> **Before you start**, back up the station, its Compose files and your current processor settings. Test off air first. DEEP replaces any processor selected in AutoDJ and enables encoder sharing. Expect a brief AutoDJ interruption during installation and whenever DEEP is enabled or disabled.

**Requirements**

- Linux on `x86_64` or `aarch64` with Bash, Python 3.8 or later, curl, OpenSSL, `flock` and `sha256sum`.
- Local Docker access with Compose v2, a writable `docker-compose.yml` with no existing override, and access to the build images and packages.
- One running AzuraCast station with persistent configuration, Liquidsoap 2.4.x and two MP3 outputs using `libmp3lame` at 128 and 256 kbps. DEEP uses shared encoders for both.
- No pending station changes, an empty Liquidsoap custom field before the encoders, and TCP port 8443 available on the server’s private IPv4 address for HTTPS controls.

**Once the installer is available**

1. Copy `deep.sh` to your home directory on the server. Use the same Linux account for installation and maintenance.
2. From that directory, run `bash deep.sh install`. Check the station and private network shown, then retype the server’s IP address to confirm.
3. The installer activates DEEP and saves **RDU Signature Deep Punch** as the startup preset. No manual Liquidsoap edits are needed. Keep the web password, HTTPS fingerprint, maintenance directory and script safe.
4. Run `bash deep.sh check`. Verify the preset and the −2.7 dBTP ceiling in the web controls, then check both decoded streams. Measure decoded peaks separately.

Save any temporary settings you want to keep before switching DEEP off or on.

| Command | What it does |
| --- | --- |
| `bash deep.sh check` | Checks files, mounts, web controls, engine, startup preset and configured stream gains. |
| `bash deep.sh off` | Removes the DEEP block and restores the saved AutoDJ processing and encoder-sharing options. DEEP stays installed and keeps your presets. |
| `bash deep.sh on` | Reactivates DEEP when the pre-encoder field is empty. |
| `bash deep.sh repair` | Proposes restoring missing files from verified backups or restarting stopped web controls. It asks for confirmation before making changes. |

The first check may report two pending mounts. They take effect when the container is recreated with the Compose override loaded. A restart alone won’t apply them. Run the check again after recreation.

## What we’ve measured

On one existing station, we measured both MP3 streams after decoding, first for six minutes and then for three. We set the limiter ceiling to −2.7 dBTP and applied the gains below after DEEP.

| MP3 stream | Gain before encoding | Highest decoded true peak |
| --- | ---: | ---: |
| 256 kbps | −0.5 dB | −3.11 dBTP |
| 128 kbps | −1.6 dB | −4.08 dBTP |

Other tracks may peak higher. To judge kick attack and bass definition, we still need to compare the same tracks with and without processing at matched loudness.

## Compatibility & Testing

We ran two separate tests with silent sources on isolated AzuraCast stations.

- **First installation.** On Ubuntu 24.04 with Liquidsoap 2.4.7, we installed DEEP on a fresh station and recreated the container using the same image. All 35 preset settings were intact and both MP3 outputs ran at 128 and 256 kbps.
- **AzuraCast upgrade.** We upgraded from 0.24.0 to 0.24.1 with Liquidsoap 2.4.6 on both versions. All 35 saved settings and both presets survived the upgrade. We verified both MP3 outputs and switched DEEP off and back on without manually editing Liquidsoap.

These results apply to the development builds tested. They don’t guarantee compatibility with the latest revision, other AzuraCast versions or a Liquidsoap upgrade. The silent tests verified operation and stream formats. Assessing musical dynamics and decoded peaks requires real program audio.

## Built with independent stations in mind

We plan to release DEEP as free, open-source software, supported by voluntary donations. We haven’t chosen a license or a donation platform yet.

When testing opens, we’d love to hear from other stations. Which transition still makes you reach for the volume knob?
