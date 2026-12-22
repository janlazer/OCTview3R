# Windows release packaging

Installer and portable copies share a freshly deployed runtime. End users do not need
Qt, VTK, Visual Studio, Python, or Internet access during installation.
Supported systems are Windows 10/11 x64 with a suitable graphics driver.

## Build

1. Build `Release | x64` and run `tests/run-threshold-regression.ps1`.
2. Make sure the source tree is committed and obtain the official
   [Inno Setup 7.1+ compiler](https://jrsoftware.org/isdl.php).
3. Close any running standalone copy. Build from PowerShell (adapt the compiler location):

   ```powershell
   .\build-installer.ps1 -ISCC 'C:\Tools\Inno Setup 7\ISCC.exe' -IncludeFruitFly
   ```

For the full v1.1.2 draft, place the [approved original TIFF](../OCTview3R/ImageData/README.md#fruit-fly)
in `OCTview3R/ImageData/` before using `-IncludeFruitFly`. The switch is
optional for building the application. Omit it on a fresh checkout without
the external dataset. Only clean releases can create the separate example
ZIP. The script checks the TIFF's SHA-256 before packing and again from the
ZIP, never scans the directory for other inputs, and adds the archive digest
to `SHA256SUMS.txt`. A missing or changed TIFF stops that build.

The About dialog and the Windows executable share `OCTview3R/applicationVersion.h`.
Update that header, `CITATION.cff` and the matching release notes before building.
Packaging reads the compiled product version and checks it against the citation.
The build requires the existing Qt source distribution at `QTDIR\..\Src`
for runtime license texts. It rejects missing runtime files, mismatched
standalone/Release executables, reparse points, and research/debug files.
By default the script runs `deploy-runtime.ps1` into an isolated payload using
the current Release EXE, Qt, VTK and Visual C++ runtimes. No existing standalone
folder or manual deployment is required. `-StandaloneDirectory` optionally
supplies a pre-deployed input. Use `-OutputDirectory` for a custom output path.
Existing output directories must be empty; earlier releases are not overwritten.

Outputs under `dist/release-<version>/` (or `dist/preview-<version>/` for previews):

- `OCTview3R-<version>-windows-x64-setup.exe`
- `OCTview3R-<version>-windows-x64-portable.zip`
- `OCTview3R-<version>-source.zip` (clean release builds only, from the manifest commit)
- `OCTview3R-<version>-fruit-fly.zip` (only with `-IncludeFruitFly`)
- `SHA256SUMS.txt`
- `payload/OCTview3R/`, including `BUILD-MANIFEST.json` with source commit,
  compiler version, and per-file hashes

After a successful release build, both `OCTview3R\_standalone` and
`OCTview3R\_standalone.zip` are staged, checked against the manifest and
replaced together. The local ZIP keeps its `_standalone/` root; upload the
versioned portable ZIP with its `OCTview3R/` root to GitHub. Previous local
copies are kept in `dist/standalone-backup-<timestamp>-<id>/`. A failed
swap rolls back the previous files. `-TestPackage` and `-AllowDirty` always
skip refresh, as do ordinary builds. No command here publishes to GitHub.
Run `.\tests\test-standalone-refresh.ps1` for an isolated replacement and
rollback test; optionally pass `-ReleasePayload .\dist\release-<version>\payload\OCTview3R`.

The payload includes the README's screenshots, fruit fly comparison and
example-data notes for offline reading. The loadable fruit fly TIFF is never
part of the source archive, runtime, standalone ZIP or installer.

`-AllowDirty` permits local preview builds, not release publication.
`-TestPackage` changes the installer AppId to isolate smoke-test registration.
Never upload artifacts whose manifest has `source_dirty` or `test_package` set.
The packaging compiler is a build dependency, not a runtime dependency.

## Installer behaviour

Installation defaults to `%LOCALAPPDATA%\Programs\OCTview3R` for the current
Windows user. No elevation, global environment changes, or file associations
are required. English and German wizard translations are included. The
application's embedded icon is used for setup and shortcuts.

`OCTview3R.Desktop.x64` is the stable installer AppId for upgrades. Close the
viewer before updating. Only installer-owned files are removed on uninstall;
additional user files and existing application preferences are retained. Keep
datasets outside the installation directory. There is no recursive wildcard
cleanup of the install directory.

The current installer is unsigned. Do not represent it as a verified publisher
or recommend disabling SmartScreen. Signing requires an author-controlled
certificate or signing service and is a separate release-management decision.

## Verification and release

Test a fresh installation, a second installation over it, launch with developer
dependency paths removed, and uninstall. Use an isolated test AppId and directory
for local smoke tests. A local development-machine test does not replace a test
on a clean Windows PC or VM without Qt/VTK installed.

The automated harness installs twice, checks the payload hashes, runs the
production-pipeline/Qt regression executable beside the installed DLLs with
development paths removed, and verifies uninstall and preservation of an
additional synthetic user file:

```powershell
.\tests\run-threshold-regression.ps1
.\tests\run-gpu-volume-regression.ps1
.\build-installer.ps1 -ISCC 'C:\Tools\Inno Setup 7\ISCC.exe' -TestPackage -OutputDirectory .\dist\installer-test
.\tests\test-installer.ps1 -PackageDirectory .\dist\installer-test
```

The test package uses a separate registration and does not create the normal
Start menu or desktop shortcuts. Tests do not launch the normal user session;
the pipeline and real-GPU regression harnesses use separate INI preferences.
The GPU checks require an OpenGL-capable session and use only synthetic data.
Test logs and preserved
probe files remain in a unique directory under `tmp/installer-smoke-*`.

Before publication, verify that the packaged EXE matches the tested Release
build, the manifest is clean, the tag identifies that source commit, and the
checksums match. Create the GitHub release as a draft, upload the installer,
portable ZIP, checksums, matching source archive and any example ZIP listed
in the release notes, then publish only when
all uploads succeed. Do not overwrite an existing published release's tag or
assets. Do not change repository visibility as part of release packaging.

Release notes should explain the downloads, graphics/memory requirements,
unsigned-installer warning, source and dependency-license links, and tests run.
GitHub's automatic source archives do not contain runtime binaries. The Qt/VTK
source links and redistributed license notices are in `THIRD_PARTY_NOTICES.md`.
Recipients need repository access while it remains private.
