# DEEP ΔΙΑΣΤΗΜΑ

**DEEP DIASTEMA V1** is Radio Deep Underground’s first broadcast processing plug-in, built for independent internet radio stations running AzuraCast.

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

## What we’ve measured

On one existing station, we measured both MP3 streams after decoding, first for six minutes and then for three. We set the limiter ceiling to −2.7 dBTP and applied the gains below after DEEP.

| MP3 stream | Gain before encoding | Highest decoded true peak |
| --- | ---: | ---: |
| 256 kbps | −0.5 dB | −3.11 dBTP |
| 128 kbps | −1.6 dB | −4.08 dBTP |

Other tracks may peak higher. To judge kick attack and bass definition, we still need to compare the same tracks with and without processing at matched loudness.

## Trying DEEP

We want stations to be able to try DEEP off air with a single preset. In a separate Linux test, we installed a development build on a fresh AzuraCast station running Liquidsoap 2.4.7. After we recreated the container with the same image, all 35 preset settings were intact and both MP3 streams were running at the expected bitrates.

That silent test covered setup and restart only. We still need to test an upgrade between AzuraCast versions, check the preset and stream gains, and measure both decoded streams with music.

## Built with independent stations in mind

We plan to release DEEP as free, open-source software, supported by voluntary donations. We haven’t chosen a license or a donation platform yet.

When testing opens, we’d love to hear from other stations. Which transition still makes you reach for the volume knob?
