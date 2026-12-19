# Validation and limits

## DSP 0.11.0 and Server Edition 0.19

The local tests use generated signals. Run `bash tests/offline.sh` for the portable checks, then `bash tests/sanitize.sh` with a compiler supporting AddressSanitizer and UndefinedBehaviorSanitizer. The Linux installer and dashboard are tested locally with simulated station responses.

| Test | What it checks |
| --- | --- |
| [Bypass transitions](../tests/transitions.cpp) | A 1 kHz signal at 0.99 amplitude with +6 dB input, plus an opposite-phase burst using the Signature profile. Switch repeatedly at 44.1, 48, 96 and 192 kHz. Compare blocks of 97 and 256 samples. |
| [Gain placement](../tests/transitions.cpp) | Opposing input and output trims change the response of Drive and compression. The final limiter still sees a raised output trim. |
| [Station state](../tests/rdu_signature.py) | All 35 controls, startup recall and both MP3 factors. |
| [Web export](../tests/clip16.cjs) | Equality of the Signature export and installer block, both MP3 gains in every factory export and independent sample and true-peak indicators. |
| [Installer recovery](../tests/install_recovery.sh) | Simulated HTTPS failure, cleanup, successful retry and refusal to overwrite an existing installation. |

**Release checks.** The [terminal test](../tests/terminal.sh) substitutes a local copy for the download. It checks the success path, an incomplete download, a checksum mismatch and an existing directory. The [removal tests](../tests/uninstall.py) simulate the target checks, user cancellation, rollback, persistence and successful removal. The [purge tests](../tests/purge.py) use temporary files and simulated Docker responses to check unexpected files, symlinks, cancellation, changed plans and volume ownership. These checks do not deploy anything.

The local bypass test reached −0.087 dBFS in both cases. This is a sample peak on these inputs. It does not establish a universal true-peak ceiling. The neutral WAV test compared 48,000 stereo frames bit for bit.

## Isolated station trials

These five trials used silent sources on isolated AzuraCast stations. They verified installation, saved settings and stream formats on the builds identified below.

| Trial | Environment and observations |
| --- | --- |
| First installation | Ubuntu 24.04 and Liquidsoap 2.4.7. Recreating the container with the same image preserved all 35 settings. Both MP3 outputs ran at 128 and 256 kbps. |
| AzuraCast upgrade | AzuraCast 0.24.0 to 0.24.1 with Liquidsoap 2.4.6 throughout. Both presets and all 35 settings survived. Both MP3 outputs worked, and DEEP could be switched off and on without editing Liquidsoap. |
| Purge and reinstall | Liquidsoap 2.4.7. Purge restored the original AutoDJ settings and preserved the main Compose file and AzuraCast volumes. Reinstallation created a new certificate and new DEEP volumes. After container recreation, all 35 settings matched the startup preset and both stereo MP3 outputs ran at 44.1 kHz. A separate purge after uninstall left the station processes running. |
| Installation from GitHub | The Linux test host cloned [commit 9889888](https://github.com/radiodeepunderground/deep-diastema/commit/98898883c5f4993ef3e298f059c0da7b95c008fb) using a temporary read-only key. We verified the checksum, revoked the key and confirmed that access stopped. After installation and container recreation, all 35 settings matched the preset and both MP3 outputs were available. |
| Automatic container recreation | The current v0.19 installer on Ubuntu 24.04 x86_64, Docker Compose 2.40.3 and Liquidsoap 2.4.7 took 108 seconds in total. Stream downtime was not measured. The first check verified both read-only mounts and all 35 preset values. Both stereo MP3 outputs ran at 44.1 kHz and 256 or 128 kbps. |

The first four trials used earlier builds. The automatic recreation trial used `deep.sh` with SHA-256 `034d8365f3be6502d595abe041229f97d244bd8eea18d6e03fae4ff38b2f6494`. The image ID, main Compose file and AzuraCast volumes stayed unchanged. A duplicate installation attempt stopped without restarting either container. [Offline tests](../tests/auto_mounts.py) simulated changes to the Compose configuration, a different image, missing or writable mounts and rollback. Use the original installer for maintenance because purge verifies the source files in the installed kit.

## Earlier measurements with program audio

An earlier engine was measured on two existing MP3 streams over consecutive six-minute and three-minute windows. The configured limiter ceiling was −2.7 dBTP. The following maxima are historical observations after decoding.

| MP3 bitrate | Pre-encoder gain | Highest decoded true peak |
| --- | ---: | ---: |
| 256 kbps | −0.5 dB | −3.11 dBTP |
| 128 kbps | −1.6 dB | −4.08 dBTP |

Repeat these measurements with the new gain placement. Use the same authorized audio at matched loudness to compare kick attack, bass definition, mono compatibility and fatigue. Check the decoded streams separately from the dashboard meters.

## Preparing the release

Build with `python3 -B tools/pack_linux.py`. Compare the output with the tracked `deep.sh` and `deep.sh.sha256`. Verify that the README terminal command and release notes both use the same SHA-256. Use the exact same `build/deep.sh` file for the release and attach `build/deep.sh.sha256` for manual verification. The archive uses fixed timestamps and uncompressed entries to keep the digest independent of the compression library. Check the public download against the digest before announcing availability.
