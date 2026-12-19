# DEEP ΔΙΑΣΤΗΜΑ

**DEEP DIASTEMA** is a Linux broadcast processing plug-in for independent stations running AzuraCast and Liquidsoap. Radio Deep Underground designed it for deep house and other electronic music.

A quieter record follows a dense master. We want the bass to stay centred and the kick to keep its attack without reaching for the volume knob at every transition.

**Development build · DSP 0.11.0 · Server Edition 0.19 · [GPL-3.0-only](LICENSE)**

Use an isolated station for evaluation. This revision changes the gain stages and bypass. It still needs matched listening tests, measurements after encoding and an end-to-end AzuraCast trial.

## Open DEEP in your browser

Once installed, DEEP runs on your Linux server. You can control the plug-in from a browser on the same private network at **`https://<server-ip>:8443/`**.

The installer prints the exact address for your server. To display it again, run `bash deep.sh check` on that server. See the [sign-in instructions](docs/Linux.md#open-the-web-dashboard).

![DEEP Web Control showing the RDU Signature Deep Punch preset, spectrum, phase scope and output levels](assets/deep-diastema-web.png)

*Web Control 0.19 preview with simulated station responses and synthetic test noise. Some controls are in French.*

## Install from the Linux terminal

**Before you start**, back up the station and its Compose files. Test off air. DEEP replaces the processor selected in AutoDJ, enables shared encoders and briefly restarts AutoDJ. Check the [requirements and recovery steps](docs/Linux.md) first.

The command below needs a public GitHub release with the matching `deep.sh` asset. Until that release is available, use the [local build instructions](docs/Linux.md#build-locally).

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
  printf '%s  %s\n' 'f01044dd7c6cffa14ed6df439385a9298593a392c84000a6ecb2cf5b8bbe24e4' "$tmp" | sha256sum -c -
  mkdir -m 700 deep-diastema
  mv "$tmp" deep-diastema/deep.sh
  bash deep-diastema/deep.sh install
)
```

Check the station name and private network shown, then retype the server IP to confirm. The installer configures Liquidsoap and saves **RDU Signature Deep Punch** for startup. Keep the web password, HTTPS fingerprint, script and maintenance directory.

```bash
cd "$HOME/deep-diastema" && bash deep.sh check
```

Verify the preset and −2.7 dBTP limiter ceiling in the web dashboard. Measure both decoded MP3 streams separately. The [validation notes](docs/Validation.md) describe what the tests cover.

### Disable or uninstall

Save any temporary settings first. From `~/deep-diastema`, use `bash deep.sh off` to disable processing or `bash deep.sh on` to restore it. Either change restarts AutoDJ.

To remove DEEP, start with `bash deep.sh uninstall --dry-run`. Review the [removal procedure](docs/Linux.md#remove-deep-from-azuracast) and schedule downtime before running `bash deep.sh uninstall`. You will be asked for the station short name. The operation recreates the AzuraCast service, interrupts its streams and retains preset data and recovery files.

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
