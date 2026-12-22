# Changelog

All notable changes to OCTview3R are documented in this file. The project
uses [Semantic Versioning](https://semver.org/).

## [1.1.2] - Release candidate

### Added

- An optional fruit fly OCT example ZIP with a MaxIP/Composite comparison
  and reproducible display settings. The scan is separate from the software.
- Native Thorlabs `.oct` import for reconstructed float32 dB intensity volumes,
  with ZIP/ZIP64 Stored/Deflate streaming, CRC/metadata validation, memory checks,
  progress, correct ZXY-to-XYZ ordering, and intensity-object physical calibration.
- A read-only float32 OCT type in the Designer import form and support for
  singleton or larger-than-4000-pixel dimensions without silent clamping.
- Separate OCT dB masking: valid zero/negative values are preserved; existing
  TIFF/RGB source-black transparency is unchanged.
- Synthetic OCT import regression tests and local GPU/visual tests. Research
  `.oct` files are excluded from Git and binary payloads. Raw spectra are not reconstructed.
- Clean release packaging refreshes the local `_standalone` folder and ZIP
  from the verified installer payload, backing up the previous pair.

### Fixed

- Apply uniform opacity by default and use the smallest voxel spacing for
  Composite, including dependent RGB. Smooth opacity remains available for
  grayscale. Black pixels on slice planes remain opaque.
- Rank RGB MaxIP samples by luminance and keep thresholds consistent across crops.
- Reuse volume inputs for common threshold and window changes. Commit Window
  and Level drags on release instead of rendering every intermediate value.
- Add GPU regression checks for background occlusion, coordinate-scale
  invariance, and OCT opacity/threshold controls rather than visibility alone.
- Clip mesh faces against successive crop planes, even when no original vertex
  lies in the cropped region. Restore exact native bounds on **Full range**.
- Route slice interactions to the owning volume, including across tab changes.
- Reject invalid headerless RAW sizes, unsafe allocations and reader failures.
- Keep each import bound to its original file, block duplicate requests and
  allow both file dialogs to reopen after Escape.
- Preserve 8-bit RGB values in Auto window and scale higher-depth colour
  channels together. Retain the independent luminance mask and grayscale path.
- Apply threshold key, wheel and page steps as well as drag and numeric edits.

## [1.1.1] - Previous release candidate

### Fixed

- Initialize a neutral, disabled gradient-opacity table for VTK 8.2 so the
  RGBA volume shader cannot emit an unnamed sampler. Scalar opacity, thresholds,
  window/level, and the shared VTK installation remain unchanged.
- Pass RGB slice-plane colours through as three opaque channels instead of
  requesting an unsupported RGB-to-RGBA conversion without a lookup table.

### Added

- Real GPU rendering regression tests for scalar, RGB and RGBA volumes, all
  blend modes, colour-mode changes, transparency, and slice planes; optional
  local TIFF checks use the production reader without distributing the data.
- GPU regression checks against the DLLs from an isolated test installation.
- Ignore local root-level TIFF inputs while retaining the documented cherry
  examples. Prepare a new v1.1.1 tag without rewriting the existing v1.1.0 tag.

## [1.1.0] - Previous release candidate

### Added

- Self-contained Windows x64 installer with per-user installation, Start menu
  and optional desktop shortcuts, uninstall support, portable ZIP, build
  manifests, and SHA-256 download checksums.
- Cyan OCT-volume logo, embedded Windows application icon, and branding in
  the main window and About dialog.
- PolyData range cropping with floating-point bounds.
- PolyData gloss control and improved initial lighting.
- Dataset metadata, loading progress, a dark interface, and an About dialog.
- Camera fit actions and improved object, plane, and transform interaction.
- Configuration-aware development and deployment scripts.
- Citation, license, third-party, and example-data documentation.
- Native RGB volume rendering with per-dataset grayscale conversion.

### Changed

- Updated the shared README/paper screenshot to the compact interface with
  independently loaded grayscale volume and organoid geometry, and added a
  reproducible DRAFT-labelled manuscript review PDF. The literature comparison
  also covers Open Chrono-Morph Viewer and napari; the paper remains unsubmitted.
- Restored smooth intensity-dependent opacity for grayscale volumes, with an
  optional uniform-opacity mode retaining the hard threshold appearance.
- Separated threshold-based palette autoscaling from automatic and manual
  window/level adjustments; threshold edits no longer overwrite window/level.
- Added synthetic pipeline and Qt-control regression tests for threshold,
  palette, window/level, opaque-black planes, and RGB behavior.
- Refreshed the dark theme with graphite panels, cyan accents, clearer
  control states, and visible spin-box and combo-box arrows.
- Refined the Qt Designer forms and reorganized the controls for clearer use.
- Made dark mode the only interface theme and reduced control/toolbar spacing.
- Moved all static palette, styling, icons and sizing into the four `.ui` forms,
  with independent Designer previews and no delayed runtime dock-width override.
- Preserved Designer-defined swatch styling when dataset colours change.
- Added standalone-form and compact-UI checks at 100%, 150% and 200% scaling.
- Detached VTK widgets before closing the Qt render window to prevent a transient
  VTK diagnostic window and unwanted rendering during shutdown.
- Synchronized planes with object rotation, translation, and scaling.
- Improved loading validation and error reporting for volume and PolyData input.
- Standardized the application version as 1.1.0.
- Corrected author and historical affiliation metadata.
- Corrected RGB TIFF luminance ranges and guarded large RGB-to-grayscale
  switches against excessive working-memory use.

### Removed

- Legacy VTK-family example data from the distributed repository.

[1.1.0]: https://github.com/janlazer/OCTview3R/releases/tag/v1.1.0
[1.1.1]: https://github.com/janlazer/OCTview3R/releases/tag/v1.1.1
[1.1.2]: packaging/RELEASE_NOTES-1.1.2.md
