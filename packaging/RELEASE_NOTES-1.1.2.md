# OCTview3R 1.1.2

This Windows x64 release candidate adds native Thorlabs OCT import and fixes
eight issues affecting data import, clipping, colour fidelity and controls.

## What's new

- Open reconstructed float32 intensity volumes in Thorlabs `.oct` archives
  without installing ThorImageOCT. The reader retains calibrated axis spacing,
  signed dB values and a zero origin. Composite opacity takes voxel spacing
  into account. Raw spectral reconstruction is not supported.
- Crop intersecting mesh faces even when all original vertices lie outside
  the crop. **Full range** restores exact native bounds.
- Drag a slice plane while another volume or mesh is selected. Clipping now
  follows its own volume, even after disabling a different plane.
- Reject truncated or oversized headerless RAW files, unsafe dimensions and
  reader errors. Width × height × depth × bytes per sample must match exactly.
- Preserve the source name and format of each background import. Reopening a
  busy dialog cannot start a second import. Escape closes an idle dialog
  without preventing subsequent use.
- **Auto window** preserves 8-bit RGB values and applies a common gain to
  higher-depth colour data. Luminance still controls thresholds and grayscale,
  including when red is absent. Black stays opaque on slice planes.
- Apply threshold changes made by wheel, keys and page steps as well as by
  dragging the slider or editing its numeric field.

## Downloads

- **OCTview3R-1.1.2-windows-x64-setup.exe** — per-user setup with Start menu,
  optional desktop shortcut, upgrade and uninstall support.
- **OCTview3R-1.1.2-windows-x64-portable.zip** — extract the complete ZIP
  before starting `OCTview3R.exe` inside the OCTview3R folder.
- **OCTview3R-1.1.2-source.zip** — source snapshot of the commit recorded in
  the binary packages' `BUILD-MANIFEST.json`.
- **SHA256SUMS.txt** — SHA-256 checksums for all three downloads.

The installer and portable ZIP bundle Qt 5.15.2, VTK 8.2, Qt plugins and the
Visual C++/OpenMP runtime. They do not contain research scans. The source
archive includes the documented market-cherry examples.

## Requirements and verification

Windows 10/11 x64, an OpenGL-capable driver and enough RAM and VRAM for the
selected data. Close OCTview3R before updating. **The installer is unsigned.**
Verify the checksum and follow institutional IT policy.

Local regression coverage includes real GPU rendering, a local Thorlabs
volume, synthetic mesh and RGB/RAW fixtures, and UI tests at 100%, 150% and
200% scaling. These checks do not replace independent testing on a clean PC
or scientific validation. OCTview3R is for research, not clinical use.

License: [GPL-3.0-only](https://github.com/janlazer/OCTview3R/blob/main/LICENSE).
[Dependency notices and sources](https://github.com/janlazer/OCTview3R/blob/main/THIRD_PARTY_NOTICES.md).
