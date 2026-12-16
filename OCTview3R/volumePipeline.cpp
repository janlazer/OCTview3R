#include "volumePipeline.h"

#include "transformableImagePlaneWidget.h"
#include "viewerData.h"

#include <vtkColorTransferFunction.h>
#include <vtkDataArray.h>
#include <vtkExtractVOI.h>
#include <vtkImageAppendComponents.h>
#include <vtkImageData.h>
#include <vtkImageExtractComponents.h>
#include <vtkImageLuminance.h>
#include <vtkImageMapToColors.h>
#include <vtkImageMask.h>
#include <vtkImageMedian3D.h>
#include <vtkImagePlaneWidget.h>
#include <vtkImageShiftScale.h>
#include <vtkImageThreshold.h>
#include <vtkPiecewiseFunction.h>
#include <vtkPlane.h>
#include <vtkPlaneCollection.h>
#include <vtkPointData.h>
#include <vtkProperty.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderer.h>
#include <vtkSmartVolumeMapper.h>
#include <vtkTransform.h>
#include <vtkVolume.h>
#include <vtkVolumeProperty.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace
{
using Rgb = std::array<double, 3>;

double clamp01(double value)
{
	return std::max(0.0, std::min(1.0, value));
}

Rgb interpolate(const Rgb& first, const Rgb& second, double factor)
{
	return {
		first[0] + factor * (second[0] - first[0]),
		first[1] + factor * (second[1] - first[1]),
		first[2] + factor * (second[2] - first[2])
	};
}

Rgb rainbow(double value)
{
	static const std::array<double, 6> positions = {
		0.0, 0.125, 0.375, 0.625, 0.875, 1.0
	};
	static const std::array<Rgb, 6> colors = {{
		{ 0.0, 0.0, 0.5 },
		{ 0.0, 0.0, 1.0 },
		{ 0.0, 1.0, 1.0 },
		{ 1.0, 1.0, 0.0 },
		{ 1.0, 0.0, 0.0 },
		{ 0.5, 0.0, 0.0 }
	}};

	const double t = clamp01(value);
	for (std::size_t i = 1; i < positions.size(); ++i)
	{
		if (t <= positions[i])
		{
			const double segment =
				(t - positions[i - 1]) / (positions[i] - positions[i - 1]);
			return interpolate(colors[i - 1], colors[i], segment);
		}
	}
	return colors.back();
}

Rgb blackBody(double value)
{
	const double t = clamp01(value);
	if (t <= 0.25)
		return { 4.0 * t, 0.0, 0.0 };
	if (t <= 0.75)
		return { 1.0, 2.0 * t - 0.5, 0.0 };
	return { 1.0, 1.0, 4.0 * t - 3.0 };
}

Rgb colorAt(const ImageData& data, double value)
{
	double t = data.invertColormap ? 1.0 - clamp01(value) : clamp01(value);
	const Rgb selected = {
		data.volumeColor.redF(),
		data.volumeColor.greenF(),
		data.volumeColor.blueF()
	};

	if (data.colormapName == "Rainbow")
		return rainbow(t);
	if (data.colormapName == "Black Body")
		return blackBody(t);
	if (data.colormapName == "White to")
		return interpolate({ 1.0, 1.0, 1.0 }, selected, t);
	if (data.colormapName == "Black to")
		return interpolate({ 0.0, 0.0, 0.0 }, selected, t);
	if (data.colormapName == "Color all to")
		return selected;
	return { t, t, t };
}

bool usesRgbRendering(const ImageData& data)
{
	return data.renderRgb && data.image != nullptr &&
		data.image->GetNumberOfScalarComponents() >= 3;
}

// A lower cutoff cannot change which sample wins MaxIP, but an upper
// cutoff can: the next brightest valid voxel must then win instead.
// The plane always keeps its own thresholded input. High-depth RGB must
// be thresholded before converting luminance to an 8-bit display rank.
bool useRawScalars(const ImageData& data)
{
	return (data.blendMode == 1 ||
		(data.blendMode == 0 && data.currentMaxThreshold >= data.maxValue)) &&
		(!usesRgbRendering(data) || data.image->GetScalarType() == VTK_UNSIGNED_CHAR);
}

std::vector<double> gradientStops(const QString& name)
{
	if (name == "Rainbow")
		return { 0.0, 0.125, 0.375, 0.625, 0.875, 1.0 };
	if (name == "Black Body")
		return { 0.0, 0.25, 0.75, 1.0 };
	return { 0.0, 1.0 };
}

void addColorPoint(ImageData& data, double scalar, double normalizedPosition)
{
	const Rgb color = colorAt(data, normalizedPosition);
	data.colorFun->AddRGBPoint(scalar, color[0], color[1], color[2]);
}

double scalarStep(const ImageData& data)
{
	if (data.image == nullptr)
		return 1.0;
	const int scalarType = data.image->GetScalarType();
	if (scalarType != VTK_FLOAT && scalarType != VTK_DOUBLE)
		return 1.0;
	const double range = std::abs(
		static_cast<double>(data.maxValue - data.minValue));
	return std::max(1e-12, range * 1e-6);
}

double opacityUnitDistance(const ImageData& data)
{
	// VTK accumulates transfer-function opacity over this distance (default 1).
	// Use a voxel, not a millimetre, for *every* composite input. Otherwise
	// at 0.003 mm spacing the jump from 100% to 99% gives ~1.4% per voxel.
	if (data.blendMode != 1 || !data.image)
		return 1.0;
	double distance = 1.0;
	bool found = false;
	for (int axis = 0; axis < 3; ++axis)
	{
		const double spacing = std::abs(data.image->GetSpacing()[axis]);
		if (std::isfinite(spacing) && spacing > 0.0 && (!found || spacing < distance))
		{
			distance = spacing;
			found = true;
		}
	}
	return distance;
}

void configureOpacity(
	ImageData& data,
	double lower,
	double upper)
{
	data.opacityFun->RemoveAllPoints();
	data.opacityFun->ClampingOff();
	const double opacity = clamp01(data.objectOpacity);
	const double step = scalarStep(data);

	// Smooth mode restores the original intensity-dependent transparency:
	// Min is transparent, Max reaches the selected object opacity. Uniform
	// mode retains the hard-cutoff appearance. Neither depends on the palette
	// or window/level, and the zero-valued background mask is always invisible.
	const auto opacityAt = [&](double scalar) {
		return data.smoothOpacity && upper > lower
			? opacity * clamp01((scalar - lower) / (upper - lower))
			: opacity;
	};
	if (!data.zeroIsTransparent)
	{
		// Signed dB values must remain intact, including zero. Rejected OCT
		// voxels use a sentinel below the complete source range, never 0 dB.
		const double edge = std::min(0.5, (static_cast<double>(data.maxValue) - data.minValue + 1.0) / 4096.0);
		data.opacityFun->AddPoint(lower - edge, 0.0);
		// Preserve the black floor of the full dB range, never a valid
		// 0 dB measurement or an explicitly selected threshold endpoint.
		const bool blackFloor = lower == data.minValue && lower < 0 && upper > lower;
		data.opacityFun->AddPoint(lower, blackFloor ? 0.0 : opacityAt(lower));
		if (blackFloor && !data.smoothOpacity)
			data.opacityFun->AddPoint(lower + edge, opacity);
		if (upper > lower)
			data.opacityFun->AddPoint(upper, opacityAt(upper));
		return;
	}
	// With the original scalars on the GPU, do not interpolate a long
	// opacity ramp from zero up to the lower cutoff (or down from upper).
	data.opacityFun->AddPoint(0.0, 0.0);
	if (lower > step)
		data.opacityFun->AddPoint(lower - step, 0.0);
	if (upper < -step)
		data.opacityFun->AddPoint(upper + step, 0.0);
	if (lower < 0.0)
	{
		data.opacityFun->AddPoint(lower, opacityAt(lower));
		const double negativeEnd = std::min(upper, -step);
		if (negativeEnd > lower)
			data.opacityFun->AddPoint(negativeEnd, opacityAt(negativeEnd));
	}
	if (upper > 0.0)
	{
		const double positiveStart = std::max(lower, step);
		if (positiveStart <= upper)
		{
			data.opacityFun->AddPoint(positiveStart, opacityAt(positiveStart));
			if (upper > positiveStart)
				data.opacityFun->AddPoint(upper, opacityAt(upper));
		}
	}
}

void configureRgbOpacity(ImageData& data)
{
	data.opacityFun->RemoveAllPoints();
	data.opacityFun->ClampingOff();
	const double opacity = clamp01(data.objectOpacity);
	// VTK chooses an RGBA maximum by the fourth component, not the RGB
	// channels. Its magnitude ranks accepted samples but never dims them.
	const int low = useRawScalars(data) ? std::max(1, data.currentMinThreshold) : 1;
	const int high = useRawScalars(data) ? data.currentMaxThreshold : 255;
	data.opacityFun->AddPoint(0.0, 0.0);
	if (low > 1)
		data.opacityFun->AddPoint(low - 1.0, 0.0);
	if (high >= low)
	{
		data.opacityFun->AddPoint(low, opacity);
		if (high > low)
			data.opacityFun->AddPoint(high, opacity);
	}
	if (high < 255)
	{
		data.opacityFun->AddPoint(high + 1.0, 0.0);
		data.opacityFun->AddPoint(255.0, 0.0);
	}
}

void releaseRgbOutputs(ImageData& data)
{
	data.rgbaVolume->GetOutput()->ReleaseData();
	data.colorMap->GetOutput()->ReleaseData();
	data.median->GetOutput()->ReleaseData();
	data.rgbMask->GetOutput()->ReleaseData();
	data.rgbWindowLevel->GetOutput()->ReleaseData();
	data.rgbRank->GetOutput()->ReleaseData();
	data.rgbMaskThreshold->GetOutput()->ReleaseData();
	data.rgbComponents->GetOutput()->ReleaseData();
}
}

std::pair<int, int> VolumePipeline::windowBounds(const ImageData& data)
{
	if (!usesRgbRendering(data))
		return {data.minValue, data.maxValue};
	// Eight-bit RGB is already display-ready. For higher-depth microscopy
	// stacks, use one shared gain (e.g. 12-bit data stored as uint16), never
	// the weighted luminance maximum or separate gains for each component.
	if (data.image->GetScalarType() == VTK_UNSIGNED_CHAR)
		return {0, 255};
	auto* scalars = data.image->GetPointData()->GetScalars();
	double peak = 1.0;
	for (int c = 0; c < 3; ++c)
		peak = std::max(peak, scalars->GetRange(c)[1]);
	// The integer Window editor needs space for the inclusive width (peak + 1).
	constexpr double maxPeak = std::numeric_limits<int>::max() - 1.0;
	return {0, static_cast<int>(std::min(std::ceil(peak), maxPeak))};
}

void VolumePipeline::update(
	ImageData& data,
	const Settings& settings,
	vtkRenderer* renderer,
	vtkRenderWindowInteractor* interactor) const
{
	Q_UNUSED(settings);
	const bool initialize = !data.pipelineInitialized;
	const bool transformChanged = initialize || data.transformDirty;
	const bool appearanceChanged = initialize || data.appearanceDirty;
	const bool inputChanged = initialize || data.dataPipelineDirty;
	const bool planeChanged = initialize || data.planeDirty;
	const bool visibilityChanged = initialize || data.visibilityDirty;

	// Capture flags before consuming any stage. Plane clipping depends on the new
	// transform and input; mapper setup must follow both to avoid a mixed old/new state.
	if (transformChanged)
	{
		data.transform->Identity();
		data.transform->PostMultiply();
		data.transform->Scale(data.scale);
		data.transform->RotateX(data.rot[0]);
		data.transform->RotateY(data.rot[1]);
		data.transform->RotateZ(data.rot[2]);
		data.transform->Translate(data.shift);
	}
	if (appearanceChanged)
		updateTransferFunctions(data);
	if (inputChanged)
		updateImageFilters(data);
	if (transformChanged || inputChanged || planeChanged)
		updatePlane(data, interactor);
	if (transformChanged || appearanceChanged || inputChanged ||
		planeChanged || visibilityChanged)
		updateVolume(data, renderer);

	data.transformDirty = false;
	data.appearanceDirty = false;
	data.dataPipelineDirty = false;
	data.planeDirty = false;
	data.visibilityDirty = false;
	data.pipelineInitialized = true;
}

void VolumePipeline::updateTransferFunctions(ImageData& data) const
{
	data.colorFun->RemoveAllPoints();
	data.colorFun->SetColorSpaceToRGB();

	const double thresholdLower = data.currentMinThreshold;
	const double thresholdUpper =
		data.currentMaxThreshold > data.currentMinThreshold
		? data.currentMaxThreshold
		: data.currentMinThreshold + 1.0;
	const double sourceLower = data.minValue;
	const double sourceSpan = std::max(1.0, data.maxValue - sourceLower);
	const double paletteLower = data.adjustColormap ? thresholdLower : sourceLower;
	const double paletteSpan = data.adjustColormap
		? thresholdUpper - thresholdLower : sourceSpan;
	const double center = data.autoWindow
		? sourceLower + 0.5 * sourceSpan
		: static_cast<double>(data.windowLevel) - 0.5;
	const double windowSpan = data.autoWindow ? sourceSpan
		: std::max(1.0, static_cast<double>(data.windowWidth) - 1.0);
	// First select the palette domain (thresholds or source range), then apply
	// window/level as an independent contrast/brightness adjustment. Window
	// values use source-range units after palette normalization. Auto window
	// is neutral, so Auto palette alone reproduces the original LUT scaling.
	auto windowPosition = [=](double scalar) {
		const double mapped = sourceLower +
			(scalar - paletteLower) * sourceSpan / paletteSpan;
		return clamp01((mapped - center) / windowSpan + 0.5);
	};
	auto scalarAtWindowPosition = [=](double position) {
		const double mapped = center + (position - 0.5) * windowSpan;
		return paletteLower + (mapped - sourceLower) * paletteSpan / sourceSpan;
	};
	const std::vector<double> stops = gradientStops(data.colormapName);

	// Window/level controls the colour mapping only; thresholding and the
	// zero-opacity mask remain independent. Endpoints at the threshold limits
	// keep values outside the window saturated instead of turning them black.
	addColorPoint(data, thresholdLower, windowPosition(thresholdLower));
	for (double stop : stops)
	{
		if (data.invertColormap)
			stop = 1.0 - stop;
		const double scalar = scalarAtWindowPosition(stop);
		if (scalar > thresholdLower && scalar < thresholdUpper)
			addColorPoint(data, scalar, stop);
	}
	addColorPoint(data, thresholdUpper, windowPosition(thresholdUpper));
	data.colorFun->ClampingOff();

	if (usesRgbRendering(data))
		configureRgbOpacity(data);
	else
		configureOpacity(data, thresholdLower, data.currentMaxThreshold);
}

void VolumePipeline::updateImageFilters(ImageData& data) const
{
	const bool colorInput =
		data.image->GetNumberOfScalarComponents() >= 3;
	data.extractVOI->SetInputData(data.image);
	// UI/model volume ranges are half-open [min, max); vtkExtractVOI takes an
	// inclusive maximum. Keep this conversion here, not in the stored VOI values.
	data.extractVOI->SetVOI(
		static_cast<int>(data.VOI[0]), static_cast<int>(data.VOI[1]) - 1,
		static_cast<int>(data.VOI[2]), static_cast<int>(data.VOI[3]) - 1,
		static_cast<int>(data.VOI[4]), static_cast<int>(data.VOI[5]) - 1);
	if (colorInput)
	{
		if (data.image->GetNumberOfScalarComponents() == 3)
		{
			data.luminance->SetInputConnection(data.extractVOI->GetOutputPort());
		}
		else
		{
			data.rgbComponents->SetInputConnection(
				data.extractVOI->GetOutputPort());
			data.rgbComponents->SetComponents(0, 1, 2);
			data.luminance->SetInputConnection(
				data.rgbComponents->GetOutputPort());
		}
		data.threshold->SetInputConnection(data.luminance->GetOutputPort());
	}
	else
	{
		data.threshold->SetInputConnection(data.extractVOI->GetOutputPort());
	}
	data.threshold->ThresholdBetween(
		static_cast<double>(data.currentMinThreshold),
		static_cast<double>(data.currentMaxThreshold));
	// Preserve every accepted source intensity so the original greyscale is
	// rendered. Only rejected voxels are replaced by the transparent mask.
	data.threshold->ReplaceInOff();
	data.threshold->ReplaceOutOn();
	data.threshold->SetOutValue(data.zeroIsTransparent ? 0.0
		: static_cast<double>(data.minValue) - 1.0);
	const bool showRgb = usesRgbRendering(data);
	const bool direct = useRawScalars(data);
	// A direct mapper input must survive consumption by the plane branch.
	data.extractVOI->SetReleaseDataFlag(colorInput || !direct);
	data.luminance->SetReleaseDataFlag(showRgb || !direct);
	if (colorInput && !showRgb && data.rgbaVolume->GetOutput()->GetNumberOfPoints() > 0)
	{
		// Free the old RGB working set before allocating/updating the scalar
		// luminance output. This avoids the peak-memory spike during a mode
		// change on large stacks.
		releaseRgbOutputs(data);
	}
	// Lazily execute thresholding only if the mapper or slice needs it.
	// Scalar Min/Max and Window edits normally change just the transfer tables.
	if (!showRgb)
	{
		if (!direct)
			data.threshold->Update();
		else if (colorInput)
			data.luminance->Update();
		else
			data.extractVOI->Update();
		return;
	}

	// Keep the source luminance for MaxIP instead of tying every accepted
	// sample at 255. Zero is reserved for source black and rejected samples.
	const double alphaLower = std::max(
		static_cast<double>(data.currentMinThreshold),
		scalarStep(data));
	data.rgbMaskThreshold->SetInputConnection(
		data.luminance->GetOutputPort());
	data.rgbMaskThreshold->ThresholdBetween(
		alphaLower,
		static_cast<double>(data.currentMaxThreshold));
	data.rgbMaskThreshold->ReplaceInOff();
	data.rgbMaskThreshold->ReplaceOutOn();
	data.rgbMaskThreshold->SetOutValue(0.0);
	data.rgbMaskThreshold->SetOutputScalarType(data.image->GetScalarType());
	auto* rank = data.rgbMaskThreshold->GetOutputPort();
	if (data.image->GetScalarType() != VTK_UNSIGNED_CHAR)
	{
		// RGBA display requires 8 bits per component. Reserve bin 0 for
		// rejected voxels and map accepted luminance monotonically to 1..255.
		const double span = std::max(1.0, static_cast<double>(data.maxValue));
		data.rgbRank->SetInputConnection(rank);
		data.rgbRank->SetShift(span / 254.0 - 0.5 * scalarStep(data));
		data.rgbRank->SetScale(254.0 / span);
		data.rgbRank->SetOutputScalarTypeToUnsignedChar();
		data.rgbRank->ClampOverflowOn();
		rank = data.rgbRank->GetOutputPort();
	}

	// With no slice, 8-bit RGB can stay neutral in the cached texture.
	// A slice needs the window applied to its pixels before colour mapping.
	const bool neutral = data.autoWindow ||
		(!data.showPlane && data.image->GetScalarType() == VTK_UNSIGNED_CHAR);
	const double windowSpan = neutral
		? windowBounds(data).second
		: std::max(1.0, static_cast<double>(data.windowWidth) - 1.0);
	const double windowLower = neutral
		? 0.0 : static_cast<double>(data.windowLevel) - 0.5 - 0.5 * windowSpan;
	data.rgbWindowLevel->SetInputConnection(
		data.image->GetNumberOfScalarComponents() == 3
			? data.extractVOI->GetOutputPort()
			: data.rgbComponents->GetOutputPort());
	data.rgbWindowLevel->SetShift(-windowLower);
	data.rgbWindowLevel->SetScale(255.0 / windowSpan);
	data.rgbWindowLevel->SetOutputScalarTypeToUnsignedChar();
	data.rgbWindowLevel->ClampOverflowOn();

	data.rgbMask->SetInputConnection(
		0,
		data.rgbWindowLevel->GetOutputPort());
	data.rgbMask->SetInputConnection(1, rank);
	data.rgbMask->SetMaskedOutputValue(0.0, 0.0, 0.0);
	data.rgbMask->NotMaskOff();

	// Keep the full-resolution RGBA texture cached across 8-bit display
	// edits. The plane still uses the windowed, masked RGB branch above.
	// Keep the shift/scale output as a distinct branch. Its input is shared
	// with luminance and VTK may release it before the append filter runs.
	auto* rgb = data.rgbWindowLevel->GetOutputPort();
	if (useRawScalars(data))
		rank = data.luminance->GetOutputPort();
	if (data.rgbaVolume->GetNumberOfInputConnections(0) != 2 ||
		data.rgbaVolume->GetInputConnection(0, 0) != rgb ||
		data.rgbaVolume->GetInputConnection(0, 1) != rank)
	{
		// SetInputConnection can be a no-op if the first input is unchanged.
		// Do not append a third input when changing the rank source.
		data.rgbaVolume->RemoveAllInputConnections(0);
		data.rgbaVolume->SetInputConnection(0, rgb);
		data.rgbaVolume->AddInputConnection(0, rank);
	}
}

void VolumePipeline::updatePlane(
	ImageData& data,
	vtkRenderWindowInteractor* interactor) const
{
	data.planeWidget->SetInteractor(interactor);
	data.planeWidget->SetTextureVisibility(data.planeIsVisible ? 1 : 0);
	data.planeWidget->GetMarginProperty()->SetOpacity(
		data.planeIsVisible ? 1.0 : 0.0);
	TransformableImagePlaneWidget* transformedPlane =
		TransformableImagePlaneWidget::SafeDownCast(data.planeWidget);
	if (transformedPlane != nullptr)
		transformedPlane->SetDisplayTransform(data.transform);

	// Moving the existing widget must not reconnect its input/reset its placement.
	// UI changes that need reconnection explicitly set changePlaneInput as well
	// as the appropriate dirty flag (see docs/developer-guide.md).
	if (!data.changePlaneInput)
		return;

	data.changePlaneInput = false;
	if (!data.showPlane)
	{
		data.planeWidget->DisplayTextOff();
		data.planeWidget->Off();
		return;
	}

	const bool showRgb = usesRgbRendering(data);
	data.colorMap->SetLookupTable(showRgb ? nullptr : data.colorFun.GetPointer());
	// RGB passes through directly; grayscale uses the selected colour transfer
	// function. In both modes the plane output remains opaque, so black pixels
	// stay visible instead of adopting the volume's zero-opacity mask.
	// Without a lookup table vtkImageMapToColors only passes input through;
	// it cannot append alpha to RGB. Three-channel texture pixels are opaque,
	// including black, while grayscale uses the LUT's explicit RGBA output.
	if (showRgb)
		data.colorMap->SetOutputFormatToRGB();
	else
		data.colorMap->SetOutputFormatToRGBA();
	data.colorMap->PassAlphaToOutputOff();
	data.planeWidget->SetColorMap(data.colorMap);
	data.median->SetInputConnection(
		showRgb
			? data.rgbMask->GetOutputPort()
			: data.threshold->GetOutputPort());
	data.median->SetKernelSize(
		data.checkMedian ? data.medianKernelX : 1,
		data.checkMedian ? data.medianKernelY : 1,
		data.checkMedian ? data.medianKernelZ : 1);
	data.planeWidget->SetInputConnection(data.median->GetOutputPort());

	if (data.orientChanged)
	{
		data.orientChanged = false;
		data.planeWidget->SetPlaneOrientation(data.orientIndex);
		const int extent[6] = {
			static_cast<int>(data.VOI[0]),
			static_cast<int>(data.VOI[1]) - 1,
			static_cast<int>(data.VOI[2]),
			static_cast<int>(data.VOI[3]) - 1,
			static_cast<int>(data.VOI[4]),
			static_cast<int>(data.VOI[5]) - 1
		};
		const int axis = data.orientIndex;
		data.planeWidget->SetSliceIndex(
			(extent[2 * axis] + extent[2 * axis + 1]) / 2);
	}

	data.planeWidget->GetOrigin(data.planeOrigin);
	data.planeOrientation = data.planeWidget->GetPlaneOrientation();
	data.planeWidget->GetPoint1(data.planeP1);
	data.planeWidget->GetPoint2(data.planeP2);
	data.planeWidget->SetRightButtonAction(
		vtkImagePlaneWidget::VTK_CURSOR_ACTION);
	data.planeWidget->SetRightButtonAutoModifier(
		vtkImagePlaneWidget::VTK_NO_MODIFIER);
	data.planeWidget->UpdatePlacement();
	data.planeWidget->DisplayTextOn();
	data.planeWidget->On();
}

void VolumePipeline::updateVolume(
	ImageData& data,
	vtkRenderer* renderer) const
{
	data.volumeMapper->RemoveAllClippingPlanes();
	data.fileChanged = false;
	const bool showRgb = usesRgbRendering(data);
	// Replace the mapper input before toggling dependent components so a mode
	// change never exposes a transient scalar-as-RGBA or RGBA-as-scalar state.
	auto* input = data.threshold->GetOutputPort();
	if (showRgb)
		input = data.rgbaVolume->GetOutputPort();
	else if (useRawScalars(data))
		input = data.image->GetNumberOfScalarComponents() >= 3
			? data.luminance->GetOutputPort() : data.extractVOI->GetOutputPort();
	if (data.volumeMapper->GetInputConnection(0, 0) != input)
		data.volumeMapper->SetInputConnection(input);
	const bool rgbWindow = showRgb && !data.showPlane && !data.autoWindow &&
		data.image->GetScalarType() == VTK_UNSIGNED_CHAR;
	data.volumeMapper->SetFinalColorWindow(rgbWindow
		? std::max(1, data.windowWidth - 1) / 255.0f : 1.0f);
	data.volumeMapper->SetFinalColorLevel(rgbWindow
		? (data.windowLevel - 0.5f) / 255.0f : 0.5f);
	data.volume->GetProperty()->SetIndependentComponents(showRgb ? 0 : 1);
	data.volume->GetProperty()->SetColor(data.colorFun);
	data.volume->GetProperty()->SetScalarOpacity(data.opacityFun);
	const double distance = opacityUnitDistance(data);
	data.volume->GetProperty()->SetScalarOpacityUnitDistance(distance);
	// VTK 8.2 uses lookup table 0 but unit distance 3 for dependent RGBA.
	data.volume->GetProperty()->SetScalarOpacityUnitDistance(3, distance);
	// Interpolating a rejected voxel with a valid one produces an artificial
	// dark shell in front of solid material. Sample actual voxels in this mode.
	if (data.blendMode == 1 && (showRgb || !data.smoothOpacity))
		data.volume->GetProperty()->SetInterpolationTypeToNearest();
	else
		data.volume->GetProperty()->SetInterpolationTypeToLinear();

	if (data.showPlane)
	{
		// Mapper clipping planes live in world space, unlike the widget's local
		// image-space plane. Transform the normal correctly under anisotropic scale.
		double worldOrigin[3] = {};
		double worldNormal[3] = {};
		data.transform->TransformPoint(
			data.planeWidget->GetOrigin(), worldOrigin);
		data.transform->TransformNormal(
			data.planeWidget->GetNormal(), worldNormal);
		data.clipPlane->SetOrigin(worldOrigin);
		const double direction = data.switchPlane ? -1.0 : 1.0;
		data.clipPlane->SetNormal(
			direction * worldNormal[0],
			direction * worldNormal[1],
			direction * worldNormal[2]);
		data.planeCollection->RemoveAllItems();
		data.planeCollection->AddItem(data.clipPlane);
		data.volumeMapper->SetClippingPlanes(data.planeCollection);
	}
	else
	{
		data.planeCollection->RemoveAllItems();
	}

	switch (data.blendMode)
	{
	case 1:
		data.volumeMapper->SetBlendModeToComposite();
		break;
	case 2:
		data.volumeMapper->SetBlendModeToAdditive();
		break;
	case 3:
		data.volumeMapper->SetBlendModeToMinimumIntensity();
		break;
	default:
		data.volumeMapper->SetBlendModeToMaximumIntensity();
		break;
	}

	data.volume->SetMapper(data.volumeMapper);
	data.volume->SetScale(1.0, 1.0, 1.0);
	data.volume->SetUserTransform(data.transform);
	if (!renderer->HasViewProp(data.volume))
		renderer->AddVolume(data.volume);
	data.volume->SetVisibility(data.showObject);
}
