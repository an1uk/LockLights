# Contributing to LockLights

Thanks for helping! Bug reports, ideas, translations and code are all
welcome.

The [governance guide](GOVERNANCE.md) describes who can review, merge and
release changes. The [code of conduct](CODE_OF_CONDUCT.md) applies in project spaces.

## Reporting bugs and requesting features

- **Bugs and feature requests:** open a
  [GitHub issue](https://github.com/an1uk/LockLights/issues). Please include
  your Windows version, the LockLights version (tray menu > About) and steps
  to reproduce. Issues are public and kept as a searchable archive.
- **Security problems:** please report them privately as described in
  [SECURITY.md](SECURITY.md), not as a public issue.

Reports are usually acknowledged within a week.

## Contributing code or translations

1. Fork the repository and create a branch.
2. Make your change and build it (see the README):

   ```powershell
   powershell -ExecutionPolicy Bypass -File build.ps1 -Arch x64 -Werror
   powershell -ExecutionPolicy Bypass -File build.ps1 -Arch arm64 -Werror
   powershell -ExecutionPolicy Bypass -File tests/run-tests.ps1
   ```

   For Settings or taskbar changes, add `-StoreWindow -TaskbarWindow` to
   the test command. The window tests run on private desktops with temporary
   settings and can run alongside an installed copy.

   With LLVM-MinGW installed, pass `-Coverage` to run both window suites
   and the unit tests with instrumentation. CI publishes the LLVM line and
   branch counts for each suite in the build summary. The local report is
   written to `build/tests/native-coverage.txt`. It covers native C sources
   exercised by the test binaries. The optional C# Dock extension has a
   separate build.

3. Open a pull request describing what changed and why.

By contributing you agree that your contribution is licensed under the
[MIT License](LICENSE).

### Requirements for code

- **C11, Win32 only, no new dependencies.** LockLights stays small and
  light: no polling loops, no background work while idle, no new libraries.
- **No compiler warnings.** CI builds with `-Wall -Wextra -Werror` for x64
  and ARM64, and also compiles with MSVC for CodeQL analysis.
- **Match the existing style**: 4-space indentation, comments explaining
  *why* rather than *what*, and user-visible text in the string tables
  (`src/lang/*.rc`), not in code.
- **All CI checks must pass**: build and smoke test, unit tests, CodeQL and
  fuzzing.

### Testing policy

- New or changed code that **parses data from outside the app** (the
  network, files) must go in `src/parse.c` (or another portable file) with
  **unit tests** in `tests/` and coverage by the **fuzz target** in `fuzz/`.
- **Bug fixes** should add a test that fails without the fix where
  practical.
- **New features** should add tests for their logic where it can be tested
  without the Windows UI. UI changes should be described in the pull request
  with screenshots in light and dark mode.

### Checking spoken changes with a screen reader

With Narrator or NVDA running, open Settings and use Tab to reach the speech controls. Each checkbox should announce its lock name and checked state. Enable Caps and Num, apply, and return to a text editor. Toggle Caps twice quickly, then toggle Num. Listen for the final states and check that typing focus stays in the editor. Toggle an unselected lock, then clear both speech selections and repeat. If the reader echoes lock keys itself, compare its output with LockLights speech turned off. Repeat with the other reader.

### Translations

Each language is one file in [src/lang](src/lang). Copy
[en.rc](src/lang/en.rc) and follow the instructions at its top. Corrections
to the existing machine translations are especially welcome.
