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

**Release checks.** The [terminal test](../tests/terminal.sh) substitutes a local copy for the download. It checks the success path, an incomplete download, a checksum mismatch and an existing directory. The [removal tests](../tests/uninstall.py) simulate the target checks, user cancellation, rollback, persistence and successful removal. Neither test deploys anything.

The local bypass test reached −0.087 dBFS in both cases. This is a sample peak on these inputs. It does not establish a universal true-peak ceiling. The neutral WAV test compared 48,000 stereo frames bit for bit. A full installation on an isolated Linux station, listening tests and live encoder measurements remain open for this revision.

## Earlier station trials

An earlier development kit was tested with a silent source on an isolated AzuraCast station. A transition from AzuraCast 0.24.0 to 0.24.1 with Liquidsoap 2.4.6 preserved the preset bank and all 35 startup values. A separate fresh installation with Liquidsoap 2.4.7 survived recreation with the same container image. These tests predate the new installer sequence.

An earlier engine was also measured on two existing MP3 streams over consecutive six-minute and three-minute windows. The configured limiter ceiling was −2.7 dBTP. The following maxima are historical observations after decoding.

| MP3 bitrate | Pre-encoder gain | Highest decoded true peak |
| --- | ---: | ---: |
| 256 kbps | −0.5 dB | −3.11 dBTP |
| 128 kbps | −1.6 dB | −4.08 dBTP |

Repeat these measurements with the new gain placement. Use the same authorized audio at matched loudness to compare kick attack, bass definition, mono compatibility and fatigue. Check the decoded streams separately from the dashboard meters.


## Preparing the release

Build with `python3 -B tools/pack_linux.py`. Compare the printed SHA-256 with the checksum in the README terminal command. Use the exact same `build/deep.sh` file for the release and attach `build/deep.sh.sha256` for manual verification. The archive uses fixed timestamps and uncompressed entries to keep the digest independent of the compression library. Check the public download against the digest before announcing availability.
