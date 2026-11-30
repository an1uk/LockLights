# Security policy

## Reporting a vulnerability

Please report security problems **privately** through GitHub:
[Report a vulnerability](https://github.com/an1uk/LockLights/security/advisories/new).
Please don't open a public issue for them.

You should get a reply within a week. Fixes are released as a new version.

## Supported versions

Only the latest release is supported.

## How releases are built

- Every release file is built by GitHub Actions from the tagged source code
  ([build workflow](.github/workflows/build.yml)), never on a developer's PC.
- Each release lists SHA-256 checksums and carries signed build provenance.
  To check a download came from this repository's workflow:

  ```
  gh attestation verify LockLights-<version>-setup.exe -R an1uk/LockLights
  ```

- The signed provenance is also attached to each release as
  `LockLights-<version>.intoto.jsonl`, for offline verification.
- All GitHub Actions are pinned to exact commits, the compiler download is
  pinned by checksum, and the fuzzing image is pinned by digest.
- The code is scanned by CodeQL, and supply-chain practices are checked by
  OpenSSF Scorecard.
- The parsers for data LockLights reads from the internet (`src/parse.c`)
  have unit tests that run on every build, and are fuzzed with
  ClusterFuzzLite under AddressSanitizer and UndefinedBehaviorSanitizer.

## What LockLights does with your keyboard

LockLights registers for keyboard *Raw Input* only to notice when a lock
key (Caps, Num, Scroll, Insert, Kana) is pressed. It looks at which key went
down and ignores everything else. It never records, stores or sends
keystrokes.

## Network use

The only network traffic is the optional update check (on by default, at
most once a week): an HTTPS request to the GitHub API for this
repository's latest release. When the user chooses to install an update,
LockLights downloads that release's installer and `SHA256SUMS.txt` over
HTTPS from github.com. It runs the installer only if its SHA-256 matches
the published checksum. Turning off "Check for updates automatically"
stops all traffic except checks the user starts from the tray menu.
