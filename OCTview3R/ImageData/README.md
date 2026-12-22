# Example data

## Fruit fly

Jan Hahn supplied this cropped OCT volume of a fruit fly and approved public
distribution of the recording and its renderings. It is an intensity volume,
not a segmentation or a calibrated size reference. The TIFF is distributed
separately from the source tree, installer and portable application.

After publication of v1.1.2, find **OCTview3R-1.1.2-fruit-fly.zip** under
[GitHub Releases](https://github.com/janlazer/OCTview3R/releases). Check the
ZIP against the release's `SHA256SUMS.txt`, then extract its single file:

| Property | Value |
| --- | --- |
| Original TIFF | `2022-09-08_Fruitfly_LSM02_0002_Mode3D_cropped.tif` |
| Format | 1,000 slices of 1,000 × 237 pixels, unsigned 8-bit grayscale |
| Extracted size | 237,174,080 bytes |
| TIFF SHA-256 | `af0558aeb61f330fedf08e18d2a46b593e0e80775fb8fa72f86e94df6eec6185` |
| Calibration | No physical unit or slice spacing; use voxel indices on all axes |

### Reproduce the comparison

1. Choose **Open Volume → Open File** and select the extracted TIFF. Keep
   the entire volume at its original scale, with no plane or other dataset.
2. Use **Greyscale** with **Autoscale palette** and **Auto window** on.
   Set **Min** to 30, **Max** to 255 and **Opacity** to 100%. Tick
   **Smooth opacity (Min to Max)**. At Min 0 with uniform opacity, faint
   foreground signal can hide much of the fly in Composite.
3. Use **Orthographic** projection. Compare **MaxIP** and **Composite**
   from the same angle. The threshold is a display choice, not a biological
   boundary. The cropped recording cuts off the tip of the wing.

![MaxIP and composite renderings of the fruit fly OCT volume](../../paper/figures/fruit-fly-compare.png)

For exact camera placement, the figure used the OCTview3R volume pipeline
with two VTK viewports of 1,140 × 1,040 pixels. The camera started on the
positive Z axis relative to its focal point (373, 118, 380) with +Y up,
parallel scale 470, elevation 55 degrees and roll 12 degrees, in that order.
The unit spacing used for display does not imply isotropic physical sampling.

## Cherry

These OCT scans show an ordinary cherry purchased at a market. Jan Hahn
confirmed their origin and the selection below on 15 September 2026.

| File | Format | Dimensions |
| --- | --- | --- |
| `100x100x100_8bit.tif` | 8-bit TIFF stack | 100 x 100 x 100 |
| `100x100x100_16bit.tif` | 16-bit TIFF stack | 100 x 100 x 100 |
| `100x100x100_8bit.raw` | Unsigned 8-bit, headerless RAW | 100 x 100 x 100 |

For RAW import, enter the dimensions explicitly; the RAW file does not encode
them or a physical voxel spacing. These cherry examples can exercise loading,
thresholds, cropping, planes and rendering. They are distributed under GPL-3.0-only.

## Distribution scope

Removed VTK-family exports and obsolete example-data paths are excluded from
the rewritten branch/tag history. Their private local backup is not part of
the repository or release packages. The application still accepts users' own
VTK, VTI, VTP and VTR inputs.

The former PDF/text reference material has also been removed from the working
tree, rewritten branch/tag history and refreshed release archives at Jan Hahn's
request. Only the three cherry images and this README are tracked in ImageData.
Private backups are not distributed. See
[public-release checks](../../docs/public-release-checklist.md).
