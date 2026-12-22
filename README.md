# OCTview3R

OCTview3R is a Windows desktop application for interactive visualization of
volumetric image data and polygonal data sets. It is written in C++ and uses
Qt for the user interface and VTK for data processing and 3D rendering.

Try the [example data](#example-data) to compare rendering modes. The source
tree includes small cherry scans. A larger fruit fly OCT stack is packaged
separately for v1.1.2 so it does not increase the size of a clone or install.

## Download for Windows

**[v1.1.2](packaging/RELEASE_NOTES-1.1.2.md)** is a release candidate.
The following downloads will be available once this version is published.

For use without setting up Qt, VTK, or Visual Studio, open
[GitHub Releases](https://github.com/janlazer/OCTview3R/releases) and download
`OCTview3R-1.1.2-windows-x64-setup.exe`. The installer includes the required
runtime libraries and Qt plugins. It installs for the current user, provides a
Start menu entry and optional desktop shortcut, and supports uninstalling through
Windows Settings. Administrator rights are normally not required.

Alternatively, extract the complete `OCTview3R-1.1.2-windows-x64-portable.zip`
and run `OCTview3R.exe` from its `OCTview3R` folder. Both downloads require
Windows 10/11 x64, a suitable OpenGL graphics driver, and sufficient memory.
They contain no research datasets and do not change your global PATH.

The installer is currently unsigned; Windows may show a SmartScreen or
unknown-publisher warning. Use only the official release and compare its
SHA-256 checksum with `SHA256SUMS.txt`. Follow your institution's IT policy;
do not disable Windows security. The repository is public; the release draft
is a separate, unpublished preparation step.

## Screenshots

![OCTview3R compact dark interface displaying a grayscale volume with red PolyData surfaces and blue meshes](paper/figures/octview3r-interface.png)

*The compact dark interface displaying a grayscale volume together with
separately imported PolyData: red surfaces and blue meshes. The scene
illustrates joint visualization and per-dataset appearance, opacity, gloss,
transforms, and crop controls; it does not establish segmentation or registration
accuracy. Colours distinguish displayed geometry, not quantitative measurements.
The underlying organoid mesh data are not distributed with the software.*

<p align="center">
  <img src="docs/images/octview3r-about.png" width="520" alt="OCTview3R About dialog in the dark theme with the cyan OCT-volume logo, version 1.1.0, authors, acknowledgements, and license">
</p>

<p align="center"><em>The current About dialog with the OCT-volume logo, version, authors, acknowledgements, and licensing.</em></p>

## Features

- Volume rendering for RAW, TIFF, JPEG stack, and legacy VTK image data,
  including grayscale and RGB image stacks
- Direct Thorlabs `.oct` import for reconstructed float32 intensity volumes,
  retaining dB values, physical calibration, and a zero origin
- Polygonal and point-data import for VTK, STL, PLY, VTP, OBJ, BYU (`.g`),
  VTR, and XYZ files; legacy VTK PolyData versions through 5.1 are accepted
- Maximum-intensity, composite, additive, and minimum-intensity blend modes
- Threshold, opacity, window/level, color-transfer, and polygonal gloss controls
- Per-axis range cropping for volume and polygonal data
- Interactive image plane with optional median filtering and clipping
- Multiple data sets in closable, filename-based tabs
- Per-object translation, rotation, and axis scaling
- Editable transform and crop tables with full-range reset
- Camera presets, fit-selected/all, perspective/orthographic projection,
  orientation marker, scalar bar, and cube axes
- Compact dark interface with cyan accents and an independent 3D background
- Self-contained Qt Designer forms for editing the final static interface,
  including styling, spacing, icons, and layout constraints
- Dataset metadata for volume dimensions, spacing, scalar type, mesh bounds,
  and geometry counts
- Automatic surface display and generated normals for polygonal meshes
- Incremental VTK updates for appearance, transform, crop, and plane changes
- TIFF export of the current render window

Window layout, viewer background, camera options, and the
last-used volume and PolyData directories are restored on the next start.

For headerless RAW files, specify the exact dimensions, 8- or 16-bit unsigned
samples and byte order. The file size must match the requested volume exactly.
During import, reopening the same dialog shows progress without starting a
second load. After loading, only the selected tab's controls are edited,
but a dragged slice always clips the volume that owns it.

### Grayscale and RGB volumes

OCTview3R automatically selects RGB rendering when a loaded volume contains at
least three scalar components. The **Color mode** control can switch such a
data set between its original RGB colours and a luminance-derived grayscale
view. Single-component data remains in grayscale mode.

In RGB mode, **Auto window** preserves 8-bit channel values. Higher-depth
channels share one scale from zero to the largest RGB channel value in the
source, so a dim red channel cannot hide green or blue. Manual window/level
adjusts all channels together and can clip highlights. Thresholding is evaluated
from source luminance: black and rejected voxels
are transparent in the 3D volume, while accepted voxels use the displayed RGB
values and follow the opacity control. Slice planes deliberately keep black
image pixels opaque. Composite blending is the recommended mode for
colour-faithful RGB visualization and is selected automatically when an RGB
volume is first loaded. **MaxIP** selects the brightest accepted voxel along
each viewing ray by luminance and retains its colour. Before switching a large RGB volume to grayscale, OCTview3R
checks the estimated working-memory requirement and keeps RGB active with a
warning if the conversion would be unsafe.

### Threshold, palette scaling, and window/level

These controls are independent and stored per dataset:

- **Composite** accumulates opacity from front to back. By default every
  accepted voxel has the same opacity: at 100% the first visible voxel hides
  everything behind it. Lower values reveal deeper layers. A stack of many
  semi-transparent voxels can still appear opaque.
- **Smooth opacity (Min to Max)** optionally enables intensity-dependent transparency for
  grayscale volumes: opacity rises linearly from zero at Min to the selected
  object opacity at Max. Disable it for uniform opacity and a hard cutoff.
  Source-zero and rejected voxels remain transparent in either mode (except
  genuine Thorlabs dB data: 0 dB is a valid value, not black). This does
  not make slice planes transparent. RGB uses uniform opacity.
- **Autoscale palette** stretches the grayscale or false-colour palette across
  the selected threshold interval. Disable it to keep the full source range as
  the palette reference. This changes colours, not opacity.
- **Auto window (full data range)** sets neutral brightness/contrast using the
  full dataset intensity range. Manual **Window** (contrast) or **Level**
  (brightness) edits disable only Auto window, not Autoscale palette. With
  Autoscale palette enabled, Window/Level acts on the normalized intensities,
  expressed in source-range units; with it disabled, it acts on raw intensities.
  Threshold edits no longer overwrite Window/Level values.

Window, Level and Threshold show the numeric value during dragging and update
the image on release. Keys and wheel steps apply immediately. For the earlier
soft OCT appearance, enable Smooth opacity, Autoscale palette and Auto window. The
transparency ramp is not spatial smoothing or a segmentation operation: the
threshold interval still excludes values outside Min/Max.

### Thorlabs OCT files

In v1.1.2, choose **Open Volume → Open File → Thorlabs
OCT files (*.oct)**. Supported files are ZIP-based `Ocity 1.0` containers with a
reconstructed `data/Intensity.data` float32 volume. No Thorlabs installation or
SDK DLL is needed. Stored and Deflate-compressed members, including ZIP64, are
read directly without extracting the archive to disk.

The original signed dB values are retained, not converted to 8-bit or logged
again. Thresholds and window/level operate in dB using the existing whole-unit
controls; fractional values remain intact in the volume. Rejected voxels use a
transparent value outside the source range, so a valid 0 dB voxel is not erased.
The black floor at the full negative dB minimum is transparent. Use window/level and thresholds to choose
the useful contrast range; automatic full-range display is not a denoising step.
In Composite mode, opacity for all volumes is accumulated per smallest voxel spacing rather
than per 1 mm, so thin, calibrated volumes do not become artificially transparent.
The opacity slider and optional smooth-opacity ramp control transparency independently of the slice plane.

Data are reordered from Thorlabs' Z-fast storage to viewer X/Y/Z axes. Spacing
comes from the intensity object's `RangeX/Y/Z / SizeX/Y/Z`, stored internally in
mm and shown in µm. `RangeZ` is used as stored, without applying the refractive
index twice; `Image/SizeReal` may contain a different optical depth. Missing
ranges remain uncalibrated. The origin is `(0,0,0)`; scanner centre/angle settings
are not automatic registration to a mesh.

Raw-spectra-only files, complex/polarization data without intensity, time series,
freeform scans, unsupported axis orders, corrupt archives, and non-finite or
out-of-range intensity values are rejected with an explanation. Save a regular
processed volume in ThorImageOCT if needed. Available RAM is checked before
allocation, but GPU capacity and driver support still limit large volumes.
Private `.oct` files are excluded from Git and binary release payloads.

The container and processed-intensity conventions are described in the
[Thorlabs ThorImageOCT manual, “OCT File Format”](https://device.report/m/501a40470b50e747b7484088b91604e3e3d2945826e65a514f9f28926f1061a1).
The installed manufacturer's MATLAB reader was also used to verify storage
order; the importer is an independent implementation, not a redistributed SDK.

## Requirements

The current project configuration targets the following toolchain:

- Windows x64
- Visual Studio 2022 with the MSVC v143 toolset
- Windows 10 SDK
- Qt 5.15.2 for `msvc2019_64`
- Qt Visual Studio Tools / Qt MSBuild integration
- VTK 8.2.0 built for x64 with Qt and OpenGL support

Qt and VTK must use ABI-compatible compiler and runtime settings.

## Building

1. Clone the repository:

   ```powershell
   git clone https://github.com/janlazer/OCTview3R.git
   cd OCTview3R
   ```

2. Configure the dependency paths. The project expects these environment
   variables:

   ```powershell
   $env:VTKDIR = "C:\Programming\VTK\include"
   $env:VTKLIB = "C:\Programming\VTK\lib"
   $env:VTKBIN = "C:\Programming\VTK\bin"
   ```

   The project automatically selects the `Debug` or `Release` subdirectory
   below `VTKLIB` and `VTKBIN`. A configuration-specific directory can also
   be supplied directly. Do not add both VTK runtime configurations to the
   global `PATH`; the project prepends only the active configuration.

   This follows the `smartLab` dependency layout:

   - `VTKDIR` contains the VTK 8.2.0 headers.
   - `VTKLIB\Debug` and `VTKLIB\Release` contain the matching import libraries.
   - `VTKBIN\Debug` and `VTKBIN\Release` contain the matching runtime DLLs.

3. Open `OCTview3R.sln` in Visual Studio.

4. Select `Release | x64` or `Debug | x64` and build the solution. The selected
   configuration determines which VTK library subdirectory is used.

The Release configuration can also be built from a Visual Studio developer
shell:

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" `
  .\OCTview3R.sln `
  /t:Build `
  /p:Configuration=Release `
  /p:Platform=x64 `
  /p:VTKLIB="C:\Programming\VTK\lib"
```

## Running

Use the configuration-aware launcher to avoid mixing Debug and Release DLLs:

```powershell
.\run-viewer.ps1 -Configuration Release
```

The launcher prepends `VTKBIN\<Configuration>` and the Qt DLL directory only
for the child process.

## Deployment

For maintainers: [packaging/README.md](packaging/README.md) documents building,
testing, and publishing the Windows installer and portable release artifacts.

After a clean x64 Release build, `build-installer.ps1` automatically refreshes
`OCTview3R\_standalone` and `OCTview3R\_standalone.zip` from the same verified
payload as the installer. The previous pair is backed up under `dist/`.
Preview packages and ordinary Visual Studio builds leave both copies alone.
For a separate runtime-only ZIP without Inno Setup, use a fresh destination:

```powershell
.\deploy-runtime.ps1 -Configuration Release -Standalone -DestinationRoot .\dist\manual-copy
```

This creates `_standalone` and `_standalone.zip` in the chosen directory, containing
the executable, Qt plugins, VTK DLLs, application-local Visual C++/OpenMP
runtime DLLs, and license notices. Extract the entire archive and start
`OCTview3R.exe`; no separate Qt, VTK, or Visual Studio installation is needed
on Windows 10/11 x64. A suitable graphics driver is still required.
The package contains no research datasets. Generated packages are ignored
by Git. To rebuild, move the previous folder and ZIP first, or supply a fresh
parent directory with `-DestinationRoot`.

Create a deployable runtime directory with Qt plugins and the matching VTK
DLLs:

```powershell
.\deploy-runtime.ps1 -Configuration Release
```

The result is written to `dist\Release`. The same deployment can be invoked as
an MSBuild target:

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" `
  .\OCTview3R.sln `
  /t:DeployRuntime `
  /p:Configuration=Release `
  /p:Platform=x64
```

`windeployqt` also places `vc_redist.x64.exe` in the deployment directory.
Install it once on target systems that do not already provide the matching
Microsoft Visual C++ runtime.

## Third-party components

Parts of the dark interface theme are adapted from
[Qt-Frameless-Window-DarkStyle](https://github.com/Jorgen-VikingGod/Qt-Frameless-Window-DarkStyle)
by Juergen Skrotzky and are used under the MIT License. The corresponding
license notice is included in
`OCTview3R/Resources/darkstyle/LICENSE.txt`.

Qt, VTK, the Microsoft runtime, and all components redistributed with a
binary build retain their own licenses. See
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) for versions, notices, and
source links.

## Example data

### Fruit fly: compare two views of the same volume

![OCT of a fruit fly from the same angle: MaxIP highlights bright returns; Composite reveals the contours of the wing and body.](paper/figures/fruit-fly-compare.png)

**A · MaxIP** selects the brightest accepted sample along each viewing ray.
**B · Composite** blends samples from front to back. Follow the ridges on
the wing to see how much detail a bright return can obscure in MaxIP.

1. Once v1.1.2 is published, download `OCTview3R-1.1.2-fruit-fly.zip` (51 MiB) from
   [GitHub Releases](https://github.com/janlazer/OCTview3R/releases). Extract
   the TIFF and choose **Open Volume → Open File**.
2. Select **Greyscale**, Min **30**, Max **255** and **Opacity 100%**.
   Enable **Smooth opacity**, **Autoscale palette** and **Auto window**.
3. Rotate the volume to see the wing, then switch from **MaxIP** to
   **Composite** without moving the camera. The two panels above are
   separate renders, not a split-screen mode.

This 8-bit stack has 1,000 × 237 × 1,000 voxels and no physical calibration.
Use voxel coordinates, not micrometres. See the [data notes](OCTview3R/ImageData/README.md)
for the original filename, SHA-256 digest and camera settings.

### Cherry: quick import checks

The source tree includes 100 × 100 × 100 OCT scans of a market-bought cherry
as 8-bit and 16-bit TIFF stacks and 8-bit RAW. See the
[file list and RAW settings](OCTview3R/ImageData/README.md#cherry).

VTK-family example files are intentionally not distributed in this
repository. The application continues to support VTK, VTI, VTP, and VTR
input files supplied by users.

## Authors

- **Jan Hahn** — Laser Zentrum Hannover e.V. (LZH; affiliation during
  development) and University Medical Center Hamburg-Eppendorf (UKE; current
  affiliation), [ORCID 0000-0003-3416-636X](https://orcid.org/0000-0003-3416-636X)
- **Giovanno Möbes** — Laser Zentrum Hannover e.V. (LZH; affiliation during
  development)
- **Tammo Ripken** — Laser Zentrum Hannover e.V. (LZH; affiliation during
  development)

OCTview3R was developed privately. The affiliations provide scientific
context and do not designate institutional copyright ownership. Further
information is available in [`AUTHORS.md`](AUTHORS.md).

## Acknowledgements

We thank **Miroslav Zabic** for his advice on preparing OCTview3R for public
release. His independent release test is planned; it is not yet reported as
completed validation.

## Citation

If OCTview3R contributes to published work, please cite the software version
used. GitHub can generate a formatted citation from
[`CITATION.cff`](CITATION.cff). A publication-specific DOI can be added after
the first archived release.

For version 1.1.2, the preferred software citation is:

> Hahn, J., Möbes, G., & Ripken, T. (2026). *OCTview3R* (Version 1.1.2)
> [Computer software]. https://github.com/janlazer/OCTview3R

Please also cite the associated scientific paper once one has been
published and added to this section.

## Project Structure

See the [architecture and rendering conventions](docs/architecture.md) for the
dataset model, VTK filter chains, coordinate units, transparency rules, and
current test coverage. The [JOSS draft](paper/paper.md) places these design
choices in the scientific literature. The [developer guide](docs/developer-guide.md)
adds a source-reading order, ownership contracts and UI update dependencies.

```text
OCTview3R.sln
run-viewer.ps1             Configuration-safe development launcher
deploy-runtime.ps1         Qt/VTK runtime deployment
OCTview3R/
  OCTview3R.cpp/.h       Main window and UI event handling
  documentModel.cpp/.h   Data-set ownership and active-document selection
  viewerController.cpp/.h Renderer and global viewer decorations
  volumePipeline.cpp/.h  Volume filtering, transfer functions, and planes
  polyPipeline.cpp/.h    Polygonal-data rendering
  transformableImagePlaneWidget.cpp/.h
                         Plane rendering and interaction in object space
  viewerData.h           Per-data-set viewer state and owned VTK objects
  loading.cpp/.h         Background data loading
  legacyVtkCompatibility.cpp/.h
                         VTK 5.1 PolyData compatibility conversion
  opendata.cpp/.h/.ui    Volume-data import dialog
  openpoly.cpp/.h/.ui    Polygonal-data import dialog
  OCTview3R.ui           Main Qt Designer form
  Resources/             Icons and color-map resources
  ImageData/             Cherry TIFF/RAW examples and fruit fly download notes
```

## Versioning and releases

OCTview3R follows [Semantic Versioning](https://semver.org/). The **v1.1.2**
candidate includes native Thorlabs import, fixes for mesh crops, multi-volume
planes and RGB display, and new regression tests. Release notes are maintained in
[`CHANGELOG.md`](CHANGELOG.md); packaged binaries should be built from the
matching Git tag so source and executable versions remain traceable.

## Development Status

This is a legacy research codebase with targeted automated pipeline and Qt UI
regression tests. With the build prerequisites above configured, run:

```powershell
.\tests\run-threshold-regression.ps1
.\tests\run-gpu-volume-regression.ps1
.\tests\run-oct-import-regression.ps1
.\tests\run-compact-ui-regression.ps1 -Scale 1
```

The tests use synthetic 8-bit, 16-bit and RGB volumes and polygonal meshes.
They check the import dialogs, RAW sizes, transfer functions, colour fidelity,
mesh clipping, exact range reset, threshold interaction and plane ownership.
Control snapshots are saved under
`tmp/threshold-regression/`. They use separate settings and do not change user
datasets or preferences. The separate GPU harness renders scalar/RGB/RGBA
volumes, checks visibility and transparency, and fails on VTK shader errors or
CPU fallback. It needs a working OpenGL context. An optional `-VolumePath` argument
(`-TiffPath` remains supported) checks a local TIFF/OCT through the production loader
and saves two local QA views in ignored `tmp/` storage; no data or images are uploaded.
The OCT harness generates synthetic archives with Python's standard library and
checks ZIP/ZIP64, corruption, axes, calibration, float/dB values, and memory rejection.
These are smoke tests, not scientific image-quality validation.
Several areas still need broader coverage:

- VTR and other scientific-data imports need broader format coverage tests.
- Tab removal and repeated transform/render operations need regression tests.
- Automated visual comparisons of full rendered volumes are not yet covered.
- A future Qt/VTK upgrade should be handled as a dedicated migration because
  both frameworks have breaking API changes beyond the reference versions.

When adding new functionality, prefer small, testable pipeline components and
VTK smart pointers over additional raw-pointer ownership.

## License

OCTview3R is free software licensed under the
[GNU General Public License version 3 only](LICENSE) (`GPL-3.0-only`). You may
use, study, modify, and redistribute it under those terms. The software is
provided without warranty.

Copyright © Jan Hahn, Giovanno Möbes, Tammo Ripken, and OCTview3R contributors.

Files that carry a separate license notice remain governed by that notice.
See [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) for details.
