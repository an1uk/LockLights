# Publishing a release

## 1. Release

1. Set `APP_VERSION` (and the `APP_VER_*` numbers) in `src/resource.h`.
2. Open a pull request for the version change. After the required checks
   pass and the change is merged, tag the corresponding commit on `main`
   and push the tag. Replace the example version and commit below.

   ```
   git fetch origin main
   git tag v1.2.3 <release-commit-on-origin/main>
   git push origin v1.2.3
   ```

The **build** workflow then builds x64 and ARM64 with warnings as errors,
smoke-tests the app, builds the installer and portable zips, writes
`SHA256SUMS.txt`, attests build provenance and publishes the GitHub Release.
It refuses to publish if the tag doesn't match `APP_VERSION`.

GitHub release immutability is enabled for new releases. The workflow
uploads all assets before GitHub publishes the release. Verify the release
with `gh release verify v1.2.3 --repo an1uk/LockLights` and verify a
download with the attestation command in [SECURITY.md](../SECURITY.md).
Publish a new version if a file needs correcting. Releases through 1.5.5
predate this setting.

Optional: add a repository secret `VT_API_KEY` (a free
[VirusTotal](https://www.virustotal.com) API key) and the workflow also
scans each download and adds the report links to the release notes.

## 2. Scoop and winget

After the release is published:

```
powershell -ExecutionPolicy Bypass -File tools/update-packaging.ps1 -Version 1.2.3
```

This writes `bucket/locklights.json` (this repository doubles as a Scoop
bucket) and `packaging/winget/1.2.3/`. Commit both.

- **Scoop** users install with:

  ```
  scoop bucket add locklights https://github.com/an1uk/LockLights
  scoop install locklights
  ```

- **winget** needs a one-time submission to Microsoft's package repository,
  made from your GitHub account:

  ```
  winget install Microsoft.WingetCreate
  wingetcreate submit --token <GitHub token> packaging/winget/1.2.3
  ```

  After Microsoft's checks pass, users can run `winget install an1uk.LockLights`.

## 3. Code signing

LockLights' Windows releases are unsigned and may trigger a Windows
SmartScreen warning. The SignPath Foundation declined the project's
application. The steps below apply if a future application is accepted.

1. Apply at <https://signpath.org/apply> with the repository URL. The
   project must be open source, actively maintained, and build its release
   files in CI. LockLights already meets the CI requirements. Their terms
   (<https://signpath.org/terms>) also require:
   - a **Code signing policy** section on the home and download pages
     (README, and every release's notes via the workflow), naming the
     committers, reviewers and approvers and stating the privacy position;
   - multi-factor sign-in for everyone on GitHub and SignPath;
   - verifiable reputation for downloadable programs (stars, downloads,
     package listings), so a very new project may be asked to wait;
   - product name and version set in every signed file's metadata;
   - manual approval of each release's signing request.
   After acceptance, change the README's first policy line to their exact
   wording: "Free code signing provided by SignPath.io, certificate by
   SignPath Foundation".
2. Once accepted, SignPath gives you an organization id, a project slug and
   an API token. Add the token as the repository secret
   `SIGNPATH_API_TOKEN`.
3. In `.github/workflows/build.yml`, after "Package and checksum", add a step
   using `signpath/github-action-submit-signing-request` (pinned to a commit)
   that submits `build/x64/LockLights.exe`, `build/arm64/LockLights.exe` and
   the installer, and waits for the signed files. Re-run the packaging step
   on the signed files so the checksums match.

SmartScreen reputation then builds up as people download the signed files.

## 4. Microsoft Store

See the [Store package guide](../packaging/store/README.md) to build the
tray-only MSIX bundle and check it with a private audience before release.
