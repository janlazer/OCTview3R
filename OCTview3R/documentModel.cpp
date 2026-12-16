#include "documentModel.h"

#include "transformableImagePlaneWidget.h"
#include "viewerData.h"

#include <vtkActor.h>
#include <vtkColorTransferFunction.h>
#include <vtkExtractVOI.h>
#include <vtkGPUVolumeRayCastMapper.h>
#include <vtkObjectFactory.h>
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
#include <vtkImplicitPlaneWidget.h>
#include <vtkPiecewiseFunction.h>
#include <vtkPlane.h>
#include <vtkPlaneCollection.h>
#include <vtkPolyDataMapper.h>
#include <vtkPolyDataNormals.h>
#include <vtkSmartVolumeMapper.h>
#include <vtkTransform.h>
#include <vtkVolume.h>
#include <vtkVolumeProperty.h>
#include <vtkVersion.h>

#include <algorithm>

namespace
{
// VTK 8.2 samples dependent RGBA textures as bytes / 255, but normally
// stretches its opacity table over the observed fourth-channel range.
// Match the table to the texture even after cropping away the darkest voxel.
class ViewerVolumeMapper : public vtkSmartVolumeMapper
{
public:
	static ViewerVolumeMapper* New();
	vtkTypeMacro(ViewerVolumeMapper, vtkSmartVolumeMapper);

	void Render(vtkRenderer* renderer, vtkVolume* volume) override
	{
		const int range = volume->GetProperty()->GetIndependentComponents()
			? vtkGPUVolumeRayCastMapper::SCALAR : vtkGPUVolumeRayCastMapper::NATIVE;
		for (auto* mapper : { GPUMapper, GPULowResMapper })
			if (mapper)
				mapper->SetScalarOpacityRangeType(range);
		Superclass::Render(renderer, volume);
	}
};
vtkStandardNewMacro(ViewerVolumeMapper);
}

DocumentModel::~DocumentModel() = default;

ImageData& DocumentModel::create()
{
	auto document = std::make_unique<ImageData>();
	document->threshold = vtkSmartPointer<vtkImageThreshold>::New();
	document->colorFun =
		vtkSmartPointer<vtkColorTransferFunction>::New();
	document->opacityFun = vtkSmartPointer<vtkPiecewiseFunction>::New();
	document->planeWidget =
		vtkSmartPointer<TransformableImagePlaneWidget>::New();
	document->median = vtkSmartPointer<vtkImageMedian3D>::New();
	document->extractVOI = vtkSmartPointer<vtkExtractVOI>::New();
	document->rgbComponents =
		vtkSmartPointer<vtkImageExtractComponents>::New();
	document->volume = vtkSmartPointer<vtkVolume>::New();
#if VTK_MAJOR_VERSION == 8 && VTK_MINOR_VERSION == 2
	// VTK 8.2's ComputeGradientOpacity1DDecl emits an unnamed sampler when
	// HasGradientOpacity() is false (notably with dependent RGBA components).
	// Register a neutral table before the first render so its sampler is named,
	// but disable gradient opacity to avoid gradient-based transparency/shading.
	// Keep this per-volume: do not patch the shared VTK DLL or alter scalar alpha.
	auto neutralGradient = vtkSmartPointer<vtkPiecewiseFunction>::New();
	neutralGradient->AddPoint(0.0, 1.0);
	neutralGradient->AddPoint(255.0, 1.0);
	neutralGradient->ClampingOn();
	document->volume->GetProperty()->SetGradientOpacity(neutralGradient);
	document->volume->GetProperty()->DisableGradientOpacityOn();
#endif
	document->actor = vtkSmartPointer<vtkActor>::New();
	document->transform = vtkSmartPointer<vtkTransform>::New();
	document->luminance = vtkSmartPointer<vtkImageLuminance>::New();
	document->rgbMaskThreshold = vtkSmartPointer<vtkImageThreshold>::New();
	document->rgbRank = vtkSmartPointer<vtkImageShiftScale>::New();
	document->rgbWindowLevel = vtkSmartPointer<vtkImageShiftScale>::New();
	document->rgbMask = vtkSmartPointer<vtkImageMask>::New();
	document->rgbaVolume =
		vtkSmartPointer<vtkImageAppendComponents>::New();
	// RGB volumes can be substantially larger than scalar OCT stacks. Allow
	// intermediate outputs to be released once their consumers have produced
	// the cached mapper or plane input.
	document->extractVOI->ReleaseDataFlagOn();
	document->rgbComponents->ReleaseDataFlagOn();
	document->luminance->ReleaseDataFlagOn();
	document->rgbMaskThreshold->ReleaseDataFlagOn();
	document->rgbRank->ReleaseDataFlagOn();
	document->rgbWindowLevel->ReleaseDataFlagOn();
	document->rgbMask->ReleaseDataFlagOn();
	document->colorMap = vtkSmartPointer<vtkImageMapToColors>::New();
	document->volumeMapper = vtkSmartPointer<ViewerVolumeMapper>::New();
	document->polyMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
	document->polyNormals = vtkSmartPointer<vtkPolyDataNormals>::New();
	document->polyActor = vtkSmartPointer<vtkActor>::New();
	document->clipPlane = vtkSmartPointer<vtkPlane>::New();
	document->implicitPlane = vtkSmartPointer<vtkImplicitPlaneWidget>::New();
	document->image = vtkSmartPointer<vtkImageData>::New();
	document->planeCollection = vtkSmartPointer<vtkPlaneCollection>::New();
	document->fileChanged = true;

	ImageData& result = *document;
	m_documents.emplace_back(std::move(document));
	m_activeIndex = static_cast<int>(m_documents.size()) - 1;
	return result;
}

DocumentModel::Document DocumentModel::takeAt(int index)
{
	if (index < 0 || index >= size())
		return {};

	Document document = std::move(m_documents[static_cast<std::size_t>(index)]);
	m_documents.erase(m_documents.begin() + index);
	if (m_documents.empty())
		m_activeIndex = -1;
	else
		m_activeIndex = std::min(index, size() - 1);
	return document;
}

void DocumentModel::clear()
{
	m_documents.clear();
	m_activeIndex = -1;
}

ImageData* DocumentModel::at(int index) const
{
	if (index < 0 || index >= size())
		return nullptr;
	return m_documents[static_cast<std::size_t>(index)].get();
}

ImageData* DocumentModel::active() const
{
	return at(m_activeIndex);
}

int DocumentModel::activeIndex() const
{
	return m_activeIndex;
}

void DocumentModel::setActiveIndex(int index)
{
	m_activeIndex = index >= 0 && index < size() ? index : -1;
}

int DocumentModel::indexOf(const ImageData* document) const
{
	for (std::size_t i = 0; i < m_documents.size(); ++i)
	{
		if (m_documents[i].get() == document)
			return static_cast<int>(i);
	}
	return -1;
}

int DocumentModel::size() const
{
	return static_cast<int>(m_documents.size());
}

bool DocumentModel::empty() const
{
	return m_documents.empty();
}

const DocumentModel::Documents& DocumentModel::documents() const
{
	return m_documents;
}
