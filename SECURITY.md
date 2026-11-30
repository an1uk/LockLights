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

- All GitHub Actions are pinned to exact commits, and the compiler download
  is pinned by checksum.
- The code is scanned by CodeQL, and supply-chain practices are checked by
  OpenSSF Scorecard.

## What LockLights does with your keyboard

LockLights registers for keyboard *Raw Input* only to notice when a lock
key (Caps, Num, Scroll, Insert, Kana) is pressed. It looks at which key went
down and ignores everything else. It never records, stores or sends
keystrokes, and it makes no network connections.
