#include "loading.h"

#include "legacyVtkCompatibility.h"
#include "thorlabsOctReader.h"
#include "opendata.h"
#include "openpoly.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QString>
#include <QtGlobal>

#include <vtkAlgorithm.h>
#include <vtkBYUReader.h>
#include <vtkCallbackCommand.h>
#include <vtkCharArray.h>
#include <vtkCleanPolyData.h>
#include <vtkCommand.h>
#include <vtkDataArray.h>
#include <vtkDelaunay3D.h>
#include <vtkGeometryFilter.h>
#include <vtkImageReader.h>
#include <vtkJPEGReader.h>
#include <vtkOBJReader.h>
#include <vtkPLYReader.h>
#include <vtkPointData.h>
#include <vtkPolyDataReader.h>
#include <vtkSimplePointsReader.h>
#include <vtkSTLReader.h>
#include <vtkStructuredPoints.h>
#include <vtkStructuredPointsReader.h>
#include <vtkTIFFReader.h>
#include <vtkXMLPolyDataReader.h>
#include <vtkXMLRectilinearGridReader.h>

#include <algorithm>
#include <cmath>
#include <limits>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace
{
	struct ProgressContext
	{
		loading* worker;
		int startProgress;
		int endProgress;
	};

	bool hasUsableImage(vtkImageData* image)
	{
		if (!image || image->GetNumberOfPoints() <= 0)
			return false;
		auto* scalars = image->GetPointData()->GetScalars();
		return scalars && scalars->GetNumberOfComponents() > 0 &&
			scalars->GetNumberOfTuples() == image->GetNumberOfPoints();
	}

	bool hasUsablePolyData(vtkPolyData* poly)
	{
		return poly != nullptr && poly->GetNumberOfPoints() > 0;
	}

	void displayScalarRange(vtkImageData* image, double range[2])
	{
		range[0] = 0.0;
		range[1] = 0.0;
		if (!hasUsableImage(image))
			return;

		if (image->GetNumberOfScalarComponents() < 3)
		{
			image->GetScalarRange(range);
			return;
		}

		// vtkImageData::GetScalarRange() reports only the first component in
		// VTK 8.2. RGB files whose red channel is empty would therefore be
		// initialized with a false [0, 0] display range. Derive a conservative
		// luminance range from the three component ranges without allocating a
		// second full-size image during loading.
		vtkDataArray* scalars = image->GetPointData()->GetScalars();
		if (scalars == nullptr)
			return;
		constexpr double weights[3] = { 0.30, 0.59, 0.11 };
		double luminanceMinimum = 0.0;
		double luminanceMaximum = 0.0;
		for (int component = 0; component < 3; ++component)
		{
			double componentRange[2] = {};
			scalars->GetRange(componentRange, component);
			luminanceMinimum += weights[component] * componentRange[0];
			luminanceMaximum += weights[component] * componentRange[1];
		}
		if (image->GetScalarType() != VTK_FLOAT &&
			image->GetScalarType() != VTK_DOUBLE)
		{
			luminanceMinimum = std::floor(luminanceMinimum);
			luminanceMaximum = std::floor(luminanceMaximum);
		}
		range[0] = luminanceMinimum;
		range[1] = luminanceMaximum;
	}

	QString tiffMetadataValue(const QString& description, const QString& key)
	{
		const QRegularExpression expression(
			QStringLiteral("(?:^|[\\r\\n])\\s*%1\\s*=\\s*([^\\r\\n]+)")
				.arg(QRegularExpression::escape(key)),
			QRegularExpression::CaseInsensitiveOption);
		const QRegularExpressionMatch match = expression.match(description);
		return match.hasMatch() ? match.captured(1).trimmed() : QString();
	}

	double millimetresPerUnit(QString unit)
	{
		unit = unit.trimmed().toLower();
		// Some ImageJ writers store the Unicode escape literally instead of
		// writing the micro sign as a UTF-8 character.
		unit.replace(QStringLiteral("\\u00b5"), QStringLiteral("u"));
		unit.replace(QChar(0x00b5), QChar('u'));
		unit.replace(QChar(0x03bc), QChar('u'));
		unit.remove(QRegularExpression(QStringLiteral("\\s+")));

		if (unit == QStringLiteral("mm") ||
			unit.startsWith(QStringLiteral("millimet")))
			return 1.0;
		if (unit == QStringLiteral("cm") ||
			unit.startsWith(QStringLiteral("centimet")))
			return 10.0;
		if (unit == QStringLiteral("m") ||
			unit == QStringLiteral("meter") ||
			unit == QStringLiteral("metre"))
			return 1000.0;
		if (unit == QStringLiteral("um") ||
			unit.startsWith(QStringLiteral("micron")) ||
			unit.startsWith(QStringLiteral("micromet")))
			return 0.001;
		if (unit == QStringLiteral("nm") ||
			unit.startsWith(QStringLiteral("nanomet")))
			return 0.000001;
		return 0.0;
	}

	bool metadataNumber(
		const QString& description,
		const QString& key,
		double& value)
	{
		QString text = tiffMetadataValue(description, key);
		text.replace(QChar(','), QChar('.'));
		bool ok = false;
		const double parsed = text.toDouble(&ok);
		if (!ok || !std::isfinite(parsed))
			return false;
		value = parsed;
		return true;
	}

	enum class TiffByteOrder
	{
		LittleEndian,
		BigEndian
	};

	quint16 tiffUInt16(const char* bytes, TiffByteOrder byteOrder)
	{
		const auto* data = reinterpret_cast<const unsigned char*>(bytes);
		return byteOrder == TiffByteOrder::LittleEndian
			? static_cast<quint16>(data[0] | (data[1] << 8))
			: static_cast<quint16>((data[0] << 8) | data[1]);
	}

	quint32 tiffUInt32(const char* bytes, TiffByteOrder byteOrder)
	{
		const auto* data = reinterpret_cast<const unsigned char*>(bytes);
		return byteOrder == TiffByteOrder::LittleEndian
			? static_cast<quint32>(
				static_cast<quint32>(data[0]) |
				(static_cast<quint32>(data[1]) << 8) |
				(static_cast<quint32>(data[2]) << 16) |
				(static_cast<quint32>(data[3]) << 24))
			: static_cast<quint32>(
				(static_cast<quint32>(data[0]) << 24) |
				(static_cast<quint32>(data[1]) << 16) |
				(static_cast<quint32>(data[2]) << 8) |
				static_cast<quint32>(data[3]));
	}

	bool readTiffBytes(
		QFile& file,
		quint32 offset,
		int byteCount,
		QByteArray& bytes)
	{
		if (byteCount < 0 ||
			static_cast<quint64>(offset) + static_cast<quint64>(byteCount) >
				static_cast<quint64>(file.size()) ||
			!file.seek(static_cast<qint64>(offset)))
			return false;
		bytes = file.read(byteCount);
		return bytes.size() == byteCount;
	}

	int tiffTypeSize(quint16 type)
	{
		switch (type)
		{
		case 1:  // BYTE
		case 2:  // ASCII
		case 6:  // SBYTE
		case 7:  // UNDEFINED
			return 1;
		case 3:  // SHORT
		case 8:  // SSHORT
			return 2;
		case 4:  // LONG
		case 9:  // SLONG
		case 11: // FLOAT
			return 4;
		case 5:  // RATIONAL
		case 10: // SRATIONAL
		case 12: // DOUBLE
			return 8;
		default:
			return 0;
		}
	}

	struct TiffCalibrationTags
	{
		double xResolution = 0.0;
		double yResolution = 0.0;
		quint16 resolutionUnit = 1;
		QString description;
		bool hasXResolution = false;
		bool hasYResolution = false;
	};

	bool readTiffCalibrationTags(
		const QString& fileName,
		TiffCalibrationTags& tags)
	{
		QFile file(fileName);
		if (!file.open(QIODevice::ReadOnly))
			return false;

		QByteArray header;
		if (!readTiffBytes(file, 0, 8, header))
			return false;
		TiffByteOrder byteOrder;
		if (header.startsWith("II"))
			byteOrder = TiffByteOrder::LittleEndian;
		else if (header.startsWith("MM"))
			byteOrder = TiffByteOrder::BigEndian;
		else
			return false;

		// The VTK 8.2 reader used by OCTview3R handles classic TIFF. BigTIFF
		// uses a different IFD layout and is therefore left to the reader's
		// default spacing instead of risking a false calibration.
		if (tiffUInt16(header.constData() + 2, byteOrder) != 42)
			return false;
		const quint32 ifdOffset = tiffUInt32(header.constData() + 4, byteOrder);

		QByteArray countBytes;
		if (!readTiffBytes(file, ifdOffset, 2, countBytes))
			return false;
		const quint16 entryCount = tiffUInt16(countBytes.constData(), byteOrder);
		if (entryCount > 4096)
			return false;

		QByteArray entries;
		if (!readTiffBytes(
				file,
				ifdOffset + 2,
				static_cast<int>(entryCount) * 12,
				entries))
			return false;

		for (quint16 index = 0; index < entryCount; ++index)
		{
			const char* entry = entries.constData() + index * 12;
			const quint16 tag = tiffUInt16(entry, byteOrder);
			if (tag != 270 && tag != 282 && tag != 283 && tag != 296)
				continue;

			const quint16 type = tiffUInt16(entry + 2, byteOrder);
			const quint32 valueCount = tiffUInt32(entry + 4, byteOrder);
			const int typeSize = tiffTypeSize(type);
			const quint64 totalSize =
				static_cast<quint64>(valueCount) * static_cast<quint64>(typeSize);
			if (typeSize == 0 || totalSize == 0 || totalSize > 1024 * 1024)
				continue;

			QByteArray payload;
			if (totalSize <= 4)
				payload = QByteArray(entry + 8, static_cast<int>(totalSize));
			else if (!readTiffBytes(
					file,
					tiffUInt32(entry + 8, byteOrder),
					static_cast<int>(totalSize),
					payload))
				continue;

			if ((tag == 282 || tag == 283) && type == 5 && payload.size() >= 8)
			{
				const quint32 numerator = tiffUInt32(payload.constData(), byteOrder);
				const quint32 denominator =
					tiffUInt32(payload.constData() + 4, byteOrder);
				if (denominator == 0)
					continue;
				const double resolution =
					static_cast<double>(numerator) / denominator;
				if (tag == 282)
				{
					tags.xResolution = resolution;
					tags.hasXResolution = true;
				}
				else
				{
					tags.yResolution = resolution;
					tags.hasYResolution = true;
				}
			}
			else if (tag == 296 && type == 3 && payload.size() >= 2)
			{
				tags.resolutionUnit = tiffUInt16(payload.constData(), byteOrder);
			}
			else if (tag == 270 && type == 2)
			{
				const int terminator = payload.indexOf('\0');
				const int length = terminator >= 0 ? terminator : payload.size();
				tags.description = QString::fromUtf8(payload.constData(), length);
			}
		}
		return true;
	}

	unsigned int applyTiffCalibrationInMillimetres(
		const QString& fileName,
		vtkImageData* image)
	{
		if (image == nullptr)
			return 0;

		TiffCalibrationTags tags;
		if (!readTiffCalibrationTags(fileName, tags))
			return 0;

		const double descriptionUnitToMm = millimetresPerUnit(
			tiffMetadataValue(tags.description, QStringLiteral("unit")));
		double resolutionUnitToMm = 0.0;
		if (tags.resolutionUnit == 2) // TIFF RESUNIT_INCH
			resolutionUnitToMm = 25.4;
		else if (tags.resolutionUnit == 3) // TIFF RESUNIT_CENTIMETER
			resolutionUnitToMm = 10.0;
		else if (tags.resolutionUnit == 1) // TIFF RESUNIT_NONE
			resolutionUnitToMm = descriptionUnitToMm;

		double spacing[3] = { 1.0, 1.0, 1.0 };
		image->GetSpacing(spacing);
		unsigned int calibratedAxes = 0;
		if (tags.hasXResolution &&
			tags.xResolution > 0.0 &&
			resolutionUnitToMm > 0.0)
		{
			spacing[0] = resolutionUnitToMm / tags.xResolution;
			calibratedAxes |= 1U << 0;
		}
		if (tags.hasYResolution &&
			tags.yResolution > 0.0 &&
			resolutionUnitToMm > 0.0)
		{
			spacing[1] = resolutionUnitToMm / tags.yResolution;
			calibratedAxes |= 1U << 1;
		}

		double sliceSpacing = 0.0;
		if (descriptionUnitToMm > 0.0 &&
			metadataNumber(
				tags.description,
				QStringLiteral("spacing"),
				sliceSpacing) &&
			sliceSpacing > 0.0)
		{
			spacing[2] = descriptionUnitToMm * sliceSpacing;
			calibratedAxes |= 1U << 2;
		}

		if (calibratedAxes != 0)
			image->SetSpacing(spacing);
		return calibratedAxes;
	}
}

loading::loading(OpenData* openData)
{
	// Construct on the GUI thread, before moveToThread(): copy values, never keep
	// the dialog pointer for later access from the reader thread.
	setData(openData);
}

loading::loading(OpenPoly* openPoly)
{
	setPoly(openPoly);
}

void loading::reportFailure(const QString& message)
{
	reportProgress(0);
	emit failed(message);
	emit finished();
}

void loading::reportProgress(int progress)
{
	const int boundedProgress = qBound(0, progress, 100);
	if (boundedProgress == m_lastProgress)
		return;

	m_lastProgress = boundedProgress;
	emit updateProgress(boundedProgress);
}

void loading::updateWithProgress(
	vtkAlgorithm* algorithm,
	int startProgress,
	int endProgress)
{
	if (algorithm == nullptr)
		return;

	ProgressContext context{
		this,
		qBound(0, startProgress, 100),
		qBound(0, endProgress, 100)
	};
	if (context.endProgress < context.startProgress)
		std::swap(context.startProgress, context.endProgress);

	auto callback = vtkSmartPointer<vtkCallbackCommand>::New();
	// context lives on this stack. The observer is valid only for the synchronous
	// Update() below and must be removed before this function returns.
	callback->SetClientData(&context);
	callback->SetCallback(&loading::vtkProgressCallback);
	const unsigned long observerTag =
		algorithm->AddObserver(vtkCommand::ProgressEvent, callback);

	reportProgress(context.startProgress);
	algorithm->Update();
	reportProgress(context.endProgress);
	algorithm->RemoveObserver(observerTag);
}

void loading::vtkProgressCallback(
	vtkObject* caller,
	unsigned long,
	void* clientData,
	void*)
{
	auto* context = static_cast<ProgressContext*>(clientData);
	auto* algorithm = vtkAlgorithm::SafeDownCast(caller);
	if (context == nullptr || context->worker == nullptr || algorithm == nullptr)
		return;

	const double vtkProgress = qBound(0.0, algorithm->GetProgress(), 1.0);
	const int progress = context->startProgress +
		qRound(vtkProgress * (context->endProgress - context->startProgress));
	context->worker->reportProgress(progress);
}

void loading::loadData()
{
	m_lastProgress = -1;
	reportProgress(0);

	vtkImageData* output = nullptr;

	switch (m_dataFormat)
	{
	case dataType::DATA_OCT:
	{
		ThorlabsOct::Metadata metadata;
		QString error;
		if (!ThorlabsOct::read(m_fileName, m_data, metadata, error,
			[this](int value) { reportProgress(std::min(value, 99)); }))
		{
			reportFailure(error);
			return;
		}
		m_spacingInMillimetresMask = metadata.calibratedAxes;
		break;
	}
	case dataType::DATA_RAW:
	{
		if (m_width <= 0 || m_height <= 0 || m_depth <= 0)
		{
			reportFailure(tr("RAW dimensions must be greater than zero."));
			return;
		}

		if (m_bitsize != BIT8 && m_bitsize != BIT16)
		{
			reportFailure(tr("Unsupported RAW scalar type."));
			return;
		}
		// Headerless RAW has no independent extent. Reject incorrect sizes before
		// VTK can infer an unsigned header offset from a truncated file.
		qint64 bytes = m_bitsize == BIT16 ? 2 : 1;
		for (int dimension : {m_width, m_height, m_depth})
		{
			if (bytes > std::numeric_limits<qint64>::max() / dimension)
			{
				reportFailure(tr("RAW dimensions exceed the supported file size."));
				return;
			}
			bytes *= dimension;
		}
		const QFileInfo file(m_fileName);
		if (!file.isFile() || !file.isReadable() || file.size() != bytes)
		{
			reportFailure(tr("Expected %1 bytes of headerless RAW data, found %2. "
				"Check the dimensions and bit depth.").arg(bytes).arg(file.size()));
			return;
		}
#ifdef Q_OS_WIN
		// Same conservative source/filter/render allowance as the OCT reader.
		MEMORYSTATUSEX memory{};
		memory.dwLength = sizeof(memory);
		constexpr quint64 reserve = 512ULL * 1024 * 1024;
		const quint64 available = GlobalMemoryStatusEx(&memory)
			? std::min(memory.ullAvailPhys, memory.ullAvailVirtual) : 0;
		if (available <= reserve || static_cast<quint64>(bytes) > (available - reserve) / 4)
		{
			reportFailure(tr("Insufficient available memory to load and render this RAW volume."));
			return;
		}
#endif
		auto reader = vtkSmartPointer<vtkImageReader>::New();
		reader->SetHeaderSize(0);
		reader->SetFileName(m_fileName.toLocal8Bit().constData());
		reader->SetDataExtent(0, m_width - 1, 0, m_height - 1, 0, m_depth - 1);
		reader->SetFileDimensionality(m_depth > 1 ? 3 : 2);
		reader->SetDataOrigin(0.0, 0.0, 0.0);

		if (m_bitsize == bitsizeType::BIT16)
			reader->SetDataScalarTypeToUnsignedShort();
		else
			reader->SetDataScalarTypeToUnsignedChar();

		if (m_endian == endianType::BIG)
			reader->SetDataByteOrderToBigEndian();
		else
			reader->SetDataByteOrderToLittleEndian();

		// VTK 8.2 can report a failed read yet return an allocated image.
		bool readError = false;
		auto errors = vtkSmartPointer<vtkCallbackCommand>::New();
		errors->SetClientData(&readError);
		errors->SetCallback([](vtkObject*, unsigned long, void* flag, void*) {
			*static_cast<bool*>(flag) = true;
		});
		const auto tag = reader->AddObserver(vtkCommand::ErrorEvent, errors);
		updateWithProgress(reader, 5, 99);
		reader->RemoveObserver(tag);
		output = reader->GetOutput();
		if (!readError && !reader->GetErrorCode() && hasUsableImage(output) &&
			output->GetNumberOfScalarComponents() == 1 &&
			output->GetNumberOfPoints() == bytes / output->GetScalarSize())
		{
			m_data = vtkSmartPointer<vtkImageData>::New();
			m_data->ShallowCopy(output);
		}
		break;
	}
	case dataType::DATA_TIFF:
	{
		auto reader = vtkSmartPointer<vtkTIFFReader>::New();
		reader->SetFileName(m_fileName.toLocal8Bit().constData());
		updateWithProgress(reader, 5, 99);
		output = reader->GetOutput();
		if (hasUsableImage(output))
		{
			m_spacingInMillimetresMask =
				applyTiffCalibrationInMillimetres(m_fileName, output);
			output->SetOrigin(0.0, 0.0, 0.0);
			m_data = vtkSmartPointer<vtkImageData>::New();
			m_data->ShallowCopy(output);
		}
		break;
	}
	case dataType::DATA_VTK:
	{
		auto reader = vtkSmartPointer<vtkStructuredPointsReader>::New();
		reader->SetFileName(m_fileName.toLocal8Bit().constData());
		updateWithProgress(reader, 5, 99);
		output = reader->GetOutput();
		if (hasUsableImage(output))
		{
			m_data = vtkSmartPointer<vtkImageData>::New();
			m_data->ShallowCopy(output);
		}
		break;
	}
	case dataType::DATA_JPEG:
	{
		const QFileInfo fileInfo(m_fileName);
		const QString baseName = fileInfo.completeBaseName();
		const QString suffix = fileInfo.suffix();
		const QRegularExpressionMatch numberMatch =
			QRegularExpression(QStringLiteral("(\\d+)$")).match(baseName);
		const int depth = qMax(1, m_depth);

		auto reader = vtkSmartPointer<vtkJPEGReader>::New();
		if (depth == 1)
		{
			reader->SetFileName(m_fileName.toLocal8Bit().constData());
		}
		else
		{
			if (!numberMatch.hasMatch())
			{
				reportFailure(tr("A JPEG stack filename must end in a slice number."));
				return;
			}

			const QString digitsText = numberMatch.captured(1);
			const QString namePrefix =
				baseName.left(baseName.length() - digitsText.length());
			const QString directoryPrefix =
				QFileInfo(m_fileName).absolutePath() + QStringLiteral("/");
			const QString pattern =
				QStringLiteral("%s") + namePrefix +
				QStringLiteral("%0") + QString::number(digitsText.length()) +
				QStringLiteral("d.") + suffix;

			reader->SetFilePrefix(directoryPrefix.toLocal8Bit().constData());
			reader->SetFilePattern(pattern.toLocal8Bit().constData());
			reader->SetFileNameSliceOffset(digitsText.toInt());
			reader->SetFileDimensionality(3);
			reader->SetDataExtent(
				0, qMax(0, m_width - 1),
				0, qMax(0, m_height - 1),
				0, depth - 1);
		}

		updateWithProgress(reader, 5, 99);
		output = reader->GetOutput();
		if (hasUsableImage(output))
		{
			output->SetOrigin(0.0, 0.0, 0.0);
			m_data = vtkSmartPointer<vtkImageData>::New();
			m_data->ShallowCopy(output);
		}
		break;
	}
	default:
		reportFailure(tr("Unsupported volume-data format."));
		return;
	}

	if (!hasUsableImage(m_data))
	{
		reportFailure(tr("The selected volume data could not be read: %1").arg(m_fileName));
		return;
	}

	double scalarRange[2] = { 0.0, 0.0 };
	displayScalarRange(m_data, scalarRange);
	reportProgress(100);
	// Transfer one reference across the queued Qt connection. The GUI slot
	// adopts it into a vtkSmartPointer and releases this transfer reference.
	m_data->Register(nullptr);
	emit dataLoaded(
		m_data,
		m_spacingInMillimetresMask,
		scalarRange[0],
		scalarRange[1],
		ImportSource{m_fileName, m_dataFormat, POLY_UNDEF, m_endian});
	emit finished();
}

void loading::loadPoly()
{
	m_lastProgress = -1;
	reportProgress(0);

	// Keep the reader output alive after leaving the individual switch case.
	// Each reader is local to its case and would otherwise release its output
	// before the validation and copy below.
	vtkSmartPointer<vtkPolyData> output;

	switch (m_polyFormat)
	{
	case polyType::POLY_PLY:
	{
		auto reader = vtkSmartPointer<vtkPLYReader>::New();
		reader->SetFileName(m_fileName.toLocal8Bit().constData());
		updateWithProgress(reader, 5, 99);
		output = reader->GetOutput();
		break;
	}
	case polyType::POLY_VTP:
	{
		auto reader = vtkSmartPointer<vtkXMLPolyDataReader>::New();
		reader->SetFileName(m_fileName.toLocal8Bit().constData());
		updateWithProgress(reader, 5, 99);
		output = reader->GetOutput();
		break;
	}
	case polyType::POLY_OBJ:
	{
		auto reader = vtkSmartPointer<vtkOBJReader>::New();
		reader->SetFileName(m_fileName.toLocal8Bit().constData());
		updateWithProgress(reader, 5, 99);
		output = reader->GetOutput();
		break;
	}
	case polyType::POLY_STL:
	{
		auto reader = vtkSmartPointer<vtkSTLReader>::New();
		reader->SetFileName(m_fileName.toLocal8Bit().constData());
		updateWithProgress(reader, 5, 99);
		output = reader->GetOutput();
		break;
	}
	case polyType::POLY_VTK:
	{
		legacyVtkCompatibility::PreparedInput prepared =
			legacyVtkCompatibility::preparePolyDataForVtk82(m_fileName);
		if (prepared.mode == legacyVtkCompatibility::InputMode::Error)
		{
			reportFailure(prepared.error);
			return;
		}

		auto reader = vtkSmartPointer<vtkPolyDataReader>::New();
		if (prepared.mode == legacyVtkCompatibility::InputMode::UseConvertedData)
		{
			auto inputArray = vtkSmartPointer<vtkCharArray>::New();
			inputArray->SetArray(
				prepared.data.data(),
				prepared.data.size(),
				1);
			reader->ReadFromInputStringOn();
			reader->SetInputArray(inputArray);
		}
		else
		{
			reader->SetFileName(m_fileName.toLocal8Bit().constData());
		}
		updateWithProgress(reader, 5, 99);
		output = reader->GetOutput();
		break;
	}
	case polyType::POLY_G:
	{
		auto reader = vtkSmartPointer<vtkBYUReader>::New();
		reader->SetGeometryFileName(m_fileName.toLocal8Bit().constData());
		updateWithProgress(reader, 5, 99);
		output = reader->GetOutput();
		break;
	}
	case polyType::POLY_VTR:
	{
		auto reader = vtkSmartPointer<vtkXMLRectilinearGridReader>::New();
		auto geometry = vtkSmartPointer<vtkGeometryFilter>::New();
		reader->SetFileName(m_fileName.toLocal8Bit().constData());
		geometry->SetInputConnection(reader->GetOutputPort());
		updateWithProgress(reader, 5, 75);
		updateWithProgress(geometry, 75, 99);
		output = geometry->GetOutput();
		break;
	}
	case polyType::POLY_XYZ:
	{
		auto reader = vtkSmartPointer<vtkSimplePointsReader>::New();
		auto clean = vtkSmartPointer<vtkCleanPolyData>::New();
		auto delaunay = vtkSmartPointer<vtkDelaunay3D>::New();
		auto geometry = vtkSmartPointer<vtkGeometryFilter>::New();
		reader->SetFileName(m_fileName.toLocal8Bit().constData());
		clean->SetInputConnection(reader->GetOutputPort());
		clean->SetTolerance(0.005);
		delaunay->SetInputConnection(clean->GetOutputPort());
		geometry->SetInputConnection(delaunay->GetOutputPort());
		updateWithProgress(reader, 5, 20);
		updateWithProgress(clean, 20, 35);
		updateWithProgress(delaunay, 35, 90);
		updateWithProgress(geometry, 90, 99);
		output = geometry->GetOutput();
		break;
	}
	default:
		reportFailure(tr("Unsupported polygonal-data format."));
		return;
	}

	if (!hasUsablePolyData(output))
	{
		reportFailure(tr("The selected polygonal data could not be read: %1").arg(m_fileName));
		return;
	}

	m_poly = vtkSmartPointer<vtkPolyData>::New();
	m_poly->ShallowCopy(output);

	reportProgress(100);
	m_poly->Register(nullptr);
	emit polyLoaded(m_poly, ImportSource{m_fileName, DATA_UNDEF, m_polyFormat});
	emit finished();
}

void loading::setData(OpenData* openData)
{
	m_fileName = openData->getFileName();
	m_bitsize = openData->getBitsize();
	m_endian = openData->getEndian();
	m_dataFormat = openData->getDataFormat();
	m_width = openData->getWidth();
	m_height = openData->getHeight();
	m_depth = openData->getDepth();
}

void loading::setPoly(OpenPoly* openPoly)
{
	m_fileName = openPoly->getFileName();
	m_polyFormat = openPoly->getPolyFormat();
}
