# LockLights security baseline

LockLights earned the [OpenSSF OSPS Baseline Level 1 self-assessment badge](https://www.bestpractices.dev/en/projects/17341/baseline-1) on 1 December 2026. The public entry records 23 controls met and one inapplicable control for projects with multiple repositories.

Maintainer self-assessment against the [OpenSSF OSPS Baseline Level 1 checklist, version 2026.08.28](https://baseline.openssf.org/versions/2026-08-28-checklist.md), reviewed 1 December 2026. The assessment covers the LockLights source repository, its GitHub Actions workflows and GitHub downloads. GitHub settings can change independently of this document. The account-security entry records the sole maintainer's confirmation.

| Level 1 control | Status and evidence |
| --- | --- |
| OSPS-AC-01.01 | **Owner-confirmed.** The sole account with write or administrative access uses multi-factor authentication and has a recovery method. The access policy requires checking MFA before adding collaborators. [Governance](../GOVERNANCE.md) |
| OSPS-AC-02.01 | **Met.** The owner grants collaborator access manually and assigns permissions according to the role. [Governance](../GOVERNANCE.md) |
| OSPS-AC-03.01 | **Met.** The active rule for `main` requires a pull request and has an empty bypass list. [Branch rules](https://github.com/an1uk/LockLights/rules/28479840) |
| OSPS-AC-03.02 | **Met.** GitHub blocks deletion of `main`. [Branch rules](https://github.com/an1uk/LockLights/rules/28479840) |
| OSPS-BR-01.01 | **Met in the assessed workflows.** Pull request titles and bodies are unused in shell commands. The build validates the numeric source version, and the release job passes the tag via an environment variable and checks it against that version. [Build workflow](../.github/workflows/build.yml) |
| OSPS-BR-01.03 | **Met.** Pull request builds and fuzzers have read access. CodeQL can submit analysis results. Release write permissions and release credentials are scoped to the tag job. [Build](../.github/workflows/build.yml) · [CodeQL](../.github/workflows/codeql.yml) · [Fuzz](../.github/workflows/fuzz.yml) |
| OSPS-BR-03.01 | **Met.** Public source, support, security reporting and release channels use HTTPS. [User guide](../README.md) · [Security contacts](../SECURITY.md) |
| OSPS-BR-03.02 | **Met.** Downloads use HTTPS on GitHub. Users can verify published digests and signed build provenance. [Releases](https://github.com/an1uk/LockLights/releases) · [Verification](../SECURITY.md) |
| OSPS-BR-07.01 | **Enabled.** The maintainer verified that GitHub secret scanning and push protection are enabled. Detection covers supported secret patterns. [GitHub push protection](https://docs.github.com/en/code-security/secret-scanning/introduction/about-push-protection) |
| OSPS-DO-01.01 | **Met.** The README covers installation, indicators, settings, keyboard shortcuts and use of the two taskbar editions. [User guide](../README.md) |
| OSPS-DO-02.01 | **Met.** The contribution guide explains where to report a defect and which details to include. [Reporting bugs](../CONTRIBUTING.md#reporting-bugs-and-requesting-features) |
| OSPS-GV-02.01 | **Met.** Anyone can discuss changes and usage problems through public issues and pull requests. [Issues](https://github.com/an1uk/LockLights/issues) · [Pull requests](https://github.com/an1uk/LockLights/pulls) |
| OSPS-GV-03.01 | **Met.** Contributors can follow the build, test and pull request instructions. [Contribution process](../CONTRIBUTING.md) |
| OSPS-LE-02.01 | **Met.** LockLights source is available under the OSI-approved MIT license. [Project license](../LICENSE) · [OSI license entry](https://opensource.org/license/mit) |
| OSPS-LE-02.02 | **Met.** LockLights releases use the same MIT license. The packaging workflow copies it from the source tree. [Workflow](../.github/workflows/build.yml) · [Installer](../installer/LockLights.iss) |
| OSPS-LE-03.01 | **Met.** The repository contains the license at its root. [LICENSE](../LICENSE) |
| OSPS-LE-03.02 | **Met.** Each tagged source archive includes the license. Portable ZIPs include `LICENSE`, and the installer installs `LICENSE.txt`. [Packaging](../.github/workflows/build.yml) · [Installer](../installer/LockLights.iss) |
| OSPS-QA-01.01 | **Met.** The source is publicly readable at the [LockLights repository](https://github.com/an1uk/LockLights). |
| OSPS-QA-01.02 | **Met.** Git records each commit's author, timestamp and changes in the [public history](https://github.com/an1uk/LockLights/commits/main/). |
| OSPS-QA-02.01 | **Met.** The native app uses Windows system libraries listed in the build script. The optional Dock extension declares direct NuGet dependencies and centrally specifies their versions. [Native build](../build.ps1) · [Dock project](../dock/LockLightsDock/LockLightsDock.csproj) · [Package versions](../dock/Directory.Packages.props) |
| OSPS-QA-04.01 | **Not applicable.** One repository contains the app, Dock extension, Store packaging and release workflows. [Source tree](https://github.com/an1uk/LockLights) |
| OSPS-QA-05.01 | **Met.** A tracked-file inventory found no generated executables. The build and distribution directories are ignored. [Ignore rules](../.gitignore) |
| OSPS-QA-05.02 | **Met.** The tracked binary files are the application icon, three Dock logos and the README images. The README images are `docs/images/taskbar.png`, `taskbar-band.png`, `popup-dark.png`, `popup-light.png`, `dock.png`, `settings-light.png`, `settings-dark.png` and `looks.png`. `taskbar.png` is rendered by `tools/render-taskbar.ps1` and `looks.png` by `tools/render-preview.ps1`; the others are screenshots of the app. Reviewers can regenerate or inspect each image. [Application icon](../res/LockLights.ico) · [Dock logos](../dock/LockLightsDock/Assets) · [README images](images) · [Taskbar render](../tools/render-taskbar.ps1) · [Icon preview render](../tools/render-preview.ps1) |
| OSPS-VM-02.01 | **Met.** The security policy identifies a private contact channel and gives the expected response time. [Security policy](../SECURITY.md) |

## OpenSSF Best Practices Silver

The [Best Practices assessment](https://www.bestpractices.dev/en/projects/17341?criteria_level=1) is tracked separately. The [governance guide](../GOVERNANCE.md) identifies roles, release authority, recovery arrangements and the limits of succession. A single maintainer currently holds release access. An independent second maintainer and a successor who could resume official releases within one week are outstanding.

The Windows build measures LLVM line and branch coverage separately for unit tests, the desktop taskbar and the Store window. These figures cover different binaries and exclude the C# Dock extension. They do not establish 80% project-wide statement coverage. [Test instructions](../CONTRIBUTING.md) · [Build results](https://github.com/an1uk/LockLights/actions/workflows/build.yml)
