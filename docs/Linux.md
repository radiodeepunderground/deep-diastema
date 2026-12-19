# Test DEEP on an isolated AzuraCast station

After confirmation the installer recreates the AzuraCast service, interrupting all streams on it. It then changes the station’s processing settings, writes the Liquidsoap block and restarts AutoDJ. Use an off-air test environment. Keep a backup of the station, its Compose files and the current audio settings.

## Supported test setup

- Linux x86_64 or aarch64 with Bash, Python 3.8+, local Docker and Compose v2, curl, OpenSSL, flock and sha256sum.
- One active AzuraCast station, Liquidsoap 2.4.x, persistent station configuration, a standard writable `docker-compose.yml` and no existing Compose override.
- Two MP3 outputs using libmp3lame at 256 and 128 kbps. The custom field before the encoders must be empty. Check any other custom audio processing separately.
- A private IPv4 address with a /24 to /30 prefix and TCP port 8443 available on that address. Keep the dashboard on the private network.
- Access to Docker images and Debian packages for the build. The installer uses temporary containers and requires the default local Docker context.

## Install from GitHub

Use the [terminal commands](../README.md#install-from-the-linux-terminal) to download the verified installer directly from the latest GitHub release. It resolves the latest release URL and uses the expected digest in the download URL to distinguish updated assets. The command checks the SHA-256 pinned in the README and installs the script at `~/deep-diastema/deep.sh`. You do not need Git or a GitHub account. If the digest differs, stop and check the download.

## Build locally

```bash
python3 -B tools/pack_linux.py
bash build/deep.sh --help
bash build/deep.sh config
```

The build produces `build/deep.sh` and `build/deep.sh.sha256`. The last command prints the Liquidsoap block for inspection. The automatic installer handles that block itself. Do not paste a second copy into AzuraCast.

To install a local build, transfer those two files to the Linux account’s home directory. From a Bash terminal on the test host, run the following block.

```bash
(
  set -eu
  cd "$HOME"
  sha256sum -c deep.sh.sha256
  mkdir -m 700 deep-diastema
  mv deep.sh deep.sh.sha256 deep-diastema/
  cd deep-diastema
  bash deep.sh install
)
```

## Confirm and check the installation

Run maintenance commands from `~/deep-diastema` as the original Linux user. If you cancelled at the confirmation prompt, reuse the verified script with `bash deep.sh install`. If installation failed after confirmation, read the recovery notes below before retrying.

Use `--ip` with the local address and CIDR prefix if the host has multiple interfaces. The default prefix is /24. Check the detected station and network before retyping the address. Store the generated password and certificate fingerprint securely.

The installer creates a separate HTTPS dashboard and checks its certificate, authentication and page contents. After verification it writes a dedicated override and recreates only the AzuraCast service. Compose uses the current local image without pulling, building or restarting dependencies. The installer waits for AutoDJ, verifies both read-only bind mounts and binary checksums, then activates the plug-in and records the startup preset. It saves the previous post-processing method and encoder-sharing setting, selects no built-in processor, enables shared encoders and activates DEEP.

The installer keeps the source and build files under `~/deep-diastema/maintenance-*/kit`. The active LADSPA module runs in the AzuraCast container. Preserve the Compose override, its adjacent binary directory and the installation account’s state in `~/.local/share/deep-diastema-016`.

Run `bash deep.sh check` immediately after installation. Both mounts should be active. Check the settings and both decoded streams. A separate Compose command is unnecessary for a fresh installation.

The installer compares the Compose service hash and local image ID with the running container. It stops if the configuration has drifted or the image tag points to another build. Inspect pending changes before retrying. A failure during recreation or mount verification triggers an attempt to restore the original service if its configuration and image are still unchanged. Keep the maintenance files and credentials if the dashboard has already been created. Check service status and the streams before taking further action. Existing deployments are not automatically migrated.

## Open the web dashboard

1. On a device connected to the allowed private network, open the HTTPS address printed at the end of installation. Its format is `https://<server-ip>:8443/`. Replace `<server-ip>` with the Linux server’s private IPv4 address, without the network prefix.
2. The installer generates a self-signed certificate. Compare its SHA-256 fingerprint with the one displayed during setup. If they differ, stop before entering any credentials.
3. Sign in as `rdu` with the generated password. You can now adjust the plug-in and read the output meters in your browser.

To find the exact address again, run `bash deep.sh check` using the installation account on the server. Keep port 8443 private.

## Operate and recover

| Command | Effect |
| --- | --- |
| `bash deep.sh check` | Read-only diagnostic. Exit code 2 reports discrepancies. |
| `bash deep.sh off` | Remove the recognized block and restore the saved AutoDJ options. |
| `bash deep.sh on` | Reapply the standard block to an empty field. |
| `bash deep.sh repair` | Review proposed repairs and confirm before restoring a missing file or restarting a stopped dashboard. |

Save any temporary control changes before switching. A change of state restarts AutoDJ. Switching off leaves the dashboard and the preset bank installed. Custom web exports contain the MP3 gains. An edited block requires manual review because automatic switching only recognizes the original block.

If initial HTTPS verification fails, the installer tries to remove only its own temporary container and volumes. Check the reported error before retrying. The maintenance folder, temporary build files and an empty station directory may remain. A power loss, forced termination or Docker failure can prevent cleanup.

If verification succeeded but activation failed, preserve the displayed credentials and maintenance folder. Run `check` and inspect the station before taking further action. The installer refuses to overwrite an existing deployment. Repair cannot reconstruct an entire missing service or undo arbitrary Compose changes.

## Remove DEEP from AzuraCast

Use the original installation account and run the simulation first from `~/deep-diastema`. Back up the station first and schedule downtime. To switch processors temporarily, use `bash deep.sh off` instead.

```bash
bash deep.sh uninstall --dry-run
bash deep.sh uninstall
```

The first command inspects the local deployment without modifying it. The second requires the station short name. It runs the existing off procedure, which restores saved AutoDJ options when available, moves the dedicated Compose override to a private backup beside the project, and recreates only the AzuraCast service with the same image. All streams on this service will be interrupted. A successful check requires a running AutoDJ and no DEEP references or installed DEEP binaries. Then the command removes the dashboard container. Verify the actual streams after the operation.

If the service fails to return, the command attempts to restore the previous mounts. The processor may remain disabled. The dashboard data, keys, startup preset, recovery files and maintenance directory are retained. The fresh installer will detect these files and refuse a clean reinstall. Mixed overrides, unrecognized blocks and legacy deployments need separate review.
