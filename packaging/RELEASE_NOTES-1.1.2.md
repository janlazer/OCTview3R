# OCTview3R 1.1.2

This Windows x64 release candidate adds native Thorlabs OCT import and
improves volume rendering, interactive controls, clipping and data import.

## What's new

- Open reconstructed float32 intensity volumes in Thorlabs `.oct` archives
  without installing ThorImageOCT. The reader retains calibrated axis spacing,
  signed dB values and a zero origin. Raw spectral reconstruction is not supported.
- **Composite** now uses uniform per-voxel opacity by default for grayscale
  and colour volumes. Calibrated volumes retain their density when moving
  from 100% to 99% opacity. Enable **Smooth opacity** for the intensity ramp.
- **MaxIP** now selects the brightest accepted RGB sample by luminance
  instead of treating all visible colours as equally bright.
- **Window**, **Level** and **Threshold** preview the numeric value during a
  drag and render on release. Common adjustments reuse the volume data.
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
- **OCTview3R-1.1.2-fruit-fly.zip** — optional 8-bit fruit fly OCT stack
  (1,000 × 237 × 1,000 voxels). The ZIP contains only the original TIFF.
- **SHA256SUMS.txt** — SHA-256 checksums for all four downloads.

The installer and portable ZIP bundle Qt 5.15.2, VTK 8.2, Qt plugins and the
Visual C++/OpenMP runtime. They do not contain research scans. The source
archive includes the documented market-cherry examples.

## Try the fruit fly example

Extract the example ZIP, open the TIFF via **Open Volume → Open File**,
and compare **MaxIP** with **Composite**. Use **Greyscale**, Min **30**,
Max **255**, **Opacity 100%**, **Smooth opacity**, **Auto window** and
**Autoscale palette**. The TIFF has no physical calibration. See the
[comparison and data notes](https://github.com/janlazer/OCTview3R/blob/main/OCTview3R/ImageData/README.md#fruit-fly)
for the camera settings and extracted TIFF checksum.

## Requirements and verification

Windows 10/11 x64, an OpenGL-capable driver and enough RAM and VRAM for the
selected data. Close OCTview3R before updating. **The installer is unsigned.**
Verify the checksum and follow institutional IT policy.

Local checks include layered grayscale/RGB rendering, a Thorlabs volume,
the fruit fly TIFF, a four-channel TIFF, synthetic mesh and RAW fixtures,
and UI controls. The latest rendering checks used software OpenGL, not a hardware performance
benchmark. These checks do not replace independent testing on a clean PC
or scientific validation. OCTview3R is for research, not clinical use.

License: [GPL-3.0-only](https://github.com/janlazer/OCTview3R/blob/main/LICENSE).
[Dependency notices and sources](https://github.com/janlazer/OCTview3R/blob/main/THIRD_PARTY_NOTICES.md).
