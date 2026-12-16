// Exercises the production pipeline and Qt controls, using only synthetic data.
#include "../OCTview3R/OCTview3R.h"
#include "../OCTview3R/loading.h"
#include "../OCTview3R/volumePipeline.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QGroupBox>
#include <QImage>
#include <QKeyEvent>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QTimer>
#include <QSurfaceFormat>
#include <QVTKOpenGLWidget.h>
#include <QWheelEvent>
#include <vtkColorTransferFunction.h>
#include <vtkCommand.h>
#include <vtkCubeSource.h>
#include <vtkImageAppendComponents.h>
#include <vtkImageData.h>
#include <vtkImageMapToColors.h>
#include <vtkImagePlaneWidget.h>
#include <vtkImageThreshold.h>
#include <vtkPiecewiseFunction.h>
#include <vtkOutputWindow.h>
#include <vtkObjectFactory.h>
#include <vtkPlane.h>
#include <vtkPolyDataMapper.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderer.h>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <limits>

namespace {
class TestLog : public vtkOutputWindow
{
public:
    static TestLog* New();
    vtkTypeMacro(TestLog, vtkOutputWindow);
    void DisplayText(const char* text) override { std::fputs(text, stderr); }
    void DisplayErrorText(const char* text) override { ++errors; DisplayText(text); }
    int errors = 0;
};
vtkStandardNewMacro(TestLog);

int checks = 0;
void require(bool condition, const char* label)
{
    ++checks;
    if (!condition) throw std::runtime_error(label);
}
void near(double actual, double expected, const char* label)
{
    if (std::abs(actual - expected) > 1e-6) {
        std::printf("%s: actual %.9f, expected %.9f\n", label, actual, expected);
        throw std::runtime_error(label);
    }
    ++checks;
}
vtkSmartPointer<vtkImageData> gradient(int type = VTK_UNSIGNED_CHAR, int components = 1)
{
    auto image = vtkSmartPointer<vtkImageData>::New();
    image->SetDimensions(256, 2, 2);
    image->AllocateScalars(type, components);
    for (int z = 0; z < 2; ++z)
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 256; ++x)
                for (int c = 0; c < components; ++c)
                    image->SetScalarComponentFromDouble(x, y, z, c,
                        type == VTK_UNSIGNED_SHORT ? x * 257 : x);
    return image;
}
double gray(ImageData& data, double scalar)
{
    double color[3] = {};
    data.colorFun->GetColor(scalar, color);
    return color[0];
}
void pipelineTests()
{
    DocumentModel documents;
    ImageData& data = documents.create();
    data.image = gradient();
    data.VOI[1] = 256; data.VOI[3] = 2; data.VOI[5] = 2;
    data.isVolume = data.fileLoaded = true;
    auto renderer = vtkSmartPointer<vtkRenderer>::New();
    auto window = vtkSmartPointer<vtkRenderWindow>::New();
    window->SetOffScreenRendering(1);
    window->AddRenderer(renderer);
    auto interactor = vtkSmartPointer<vtkRenderWindowInteractor>::New();
    interactor->SetRenderWindow(window);
    VolumePipeline pipeline;
    Settings settings;
    const auto update = [&] {
        data.appearanceDirty = data.dataPipelineDirty = true;
        pipeline.update(data, settings, renderer, interactor);
    };
    update();
    near(data.opacityFun->GetValue(0), 0, "source black is transparent");
    near(data.opacityFun->GetValue(1), 1, "dark voxel is solid by default");
    near(data.opacityFun->GetValue(128), 1, "default opacity is not intensity dependent");
    data.smoothOpacity = true;
    update();
    near(data.opacityFun->GetValue(128), 128.0 / 255, "opt-in soft opacity");
    near(data.opacityFun->GetValue(255), 1, "maximum opacity");

    data.currentMinThreshold = 100;
    data.currentMaxThreshold = 200;
    update();
    for (int value = 100; value <= 200; ++value) {
        near(data.opacityFun->GetValue(value), (value - 100.0) / 100, "linear soft ramp");
        near(gray(data, value), (value - 100.0) / 100, "original palette autoscale");
    }
    near(data.threshold->GetOutput()->GetScalarComponentAsDouble(99, 0, 0, 0), 0, "below Min masked");
    near(data.threshold->GetOutput()->GetScalarComponentAsDouble(150, 0, 0, 0), 150, "accepted intensity preserved");
    near(data.threshold->GetOutput()->GetScalarComponentAsDouble(201, 0, 0, 0), 0, "above Max masked");
    near(data.opacityFun->GetValue(0), 0, "threshold mask transparent");
    near(data.opacityFun->GetValue(201), 0, "above Max has zero opacity");

    data.adjustColormap = false;
    update();
    near(gray(data, 150), 150.0 / 255, "fixed palette uses source range");
    near(data.opacityFun->GetValue(150), 0.5, "palette does not affect opacity");
    data.adjustColormap = true;
    data.autoWindow = false;
    data.windowWidth = 128;
    data.windowLevel = 96;
    update();
    const double expected = (127.5 - 95.5) / 127 + 0.5;
    near(gray(data, 150), expected, "manual window works on autoscaled palette");
    near(data.opacityFun->GetValue(150), 0.5, "window does not affect opacity");
    data.adjustColormap = false;
    update();
    near(gray(data, 150), (150.0 - 95.5) / 127 + 0.5, "manual raw-intensity window without autoscale");
    near(data.opacityFun->GetValue(150), 0.5, "manual raw window preserves opacity");
    data.adjustColormap = true;
    data.currentMinThreshold = 120;
    update();
    require(data.windowWidth == 128 && data.windowLevel == 96, "threshold preserves manual window");
    near(data.opacityFun->GetValue(160), 0.5, "ramp follows changed threshold");
    data.autoWindow = true;
    update();
    near(gray(data, 160), 0.5, "auto window restores neutral mapping");

    data.colormapName = "Black Body";
    data.invertColormap = true;
    update();
    double inverted[3] = {};
    data.colorFun->GetColor(180, inverted); // palette position 0.75 -> inverted 0.25
    near(inverted[0], 1, "inverted palette red stop");
    near(inverted[1], 0, "inverted palette green stop");
    near(inverted[2], 0, "inverted palette blue stop");
    near(data.opacityFun->GetValue(160), 0.5, "palette inversion preserves opacity");
    data.colormapName = "Greyscale";
    data.invertColormap = false;
    for (int blend = 0; blend < 4; ++blend) {
        data.blendMode = blend;
        update();
        near(data.opacityFun->GetValue(160), 0.5, "soft opacity available in all blend modes");
    }
    data.objectOpacity = 0;
    update();
    near(data.opacityFun->GetValue(160), 0, "zero object opacity hides accepted values");

    data.smoothOpacity = false;
    data.objectOpacity = 0.6;
    update();
    near(data.opacityFun->GetValue(121), 0.6, "uniform mode retains hard-cutoff option");
    near(data.opacityFun->GetValue(160), 0.6, "uniform accepted opacity");
    near(data.opacityFun->GetValue(0), 0, "uniform mode keeps black transparent");

    // Use the real plane setup. Its RGBA output must not inherit volume alpha.
    data.showPlane = data.changePlaneInput = true;
    update();
    data.colorMap->SetInputConnection(data.threshold->GetOutputPort());
    data.colorMap->Update();
    near(data.colorMap->GetOutput()->GetScalarComponentAsDouble(0, 0, 0, 0), 0, "plane black color");
    near(data.colorMap->GetOutput()->GetScalarComponentAsDouble(0, 0, 0, 3), 255, "plane black remains opaque");
    data.showPlane = false;
    data.changePlaneInput = true;
    update();

    data.smoothOpacity = true;
    data.currentMinThreshold = data.currentMaxThreshold = 150;
    update();
    near(data.opacityFun->GetValue(150), 0.6, "single-value interval is usable");
    data.currentMinThreshold = data.currentMaxThreshold = 0;
    update();
    near(data.opacityFun->GetValue(0), 0, "zero-only interval stays invisible");
    data.image = gradient(VTK_UNSIGNED_SHORT);
    data.maxValue = 65535;
    data.currentMinThreshold = 10000;
    data.currentMaxThreshold = 60000;
    data.objectOpacity = 1;
    update();
    near(data.opacityFun->GetValue(35000), 0.5, "16-bit smooth ramp");
    near(gray(data, 35000), 0.5, "16-bit palette autoscale");

    data.image = gradient(VTK_UNSIGNED_CHAR, 3);
    data.maxValue = 255;
    data.currentMinThreshold = 100;
    data.currentMaxThreshold = 200;
    data.renderRgb = true;
    update();
    data.rgbaVolume->Update();
    auto* rgba = data.rgbaVolume->GetOutput();
    require(rgba->GetNumberOfScalarComponents() == 4, "RGB mapper receives RGBA");
    near(rgba->GetScalarComponentAsDouble(0, 0, 0, 3), 0, "RGB black alpha");
    near(rgba->GetScalarComponentAsDouble(99, 0, 0, 3), 0, "RGB below Min alpha");
    near(rgba->GetScalarComponentAsDouble(150, 0, 0, 3), 150, "RGB ranks accepted samples by luminance");
    near(rgba->GetScalarComponentAsDouble(201, 0, 0, 3), 0, "RGB above Max alpha");
    near(data.opacityFun->GetValue(255), 1, "RGB remains uniformly opaque");
    near(rgba->GetScalarComponentAsDouble(150, 0, 0, 0), 150, "RGB full-source window preserves channel");
    data.autoWindow = false;
    data.windowWidth = 128;
    data.windowLevel = 128;
    update();
    data.rgbaVolume->Update();
    near(data.rgbaVolume->GetOutput()->GetScalarComponentAsDouble(150, 0, 0, 3), 150, "RGB manual window preserves rank");
    near(data.rgbaVolume->GetOutput()->GetScalarComponentAsDouble(0, 0, 0, 3), 0, "RGB manual window preserves black alpha");
    data.renderRgb = false;
    update();
    near(data.opacityFun->GetValue(150), 0.5, "RGB to grayscale restores soft ramp");
    require(data.threshold->GetOutput()->GetNumberOfScalarComponents() == 1, "RGB to grayscale scalar output");

    data.image = gradient(VTK_UNSIGNED_SHORT, 3);
    for (int z = 0; z < 2; ++z)
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 256; ++x)
                for (int c = 0; c < 3; ++c)
                    data.image->SetScalarComponentFromDouble(x, y, z, c, x * (c == 0 ? 16 : c == 1 ? 8 : 0));
    data.renderRgb = data.autoWindow = true;
    data.currentMinThreshold = 0;
    data.currentMaxThreshold = data.maxValue = 4095;
    update();
    data.rgbaVolume->Update();
    auto* high = data.rgbaVolume->GetOutput();
    near(high->GetScalarComponentAsDouble(200, 0, 0, 0), 200, "shared high-bit RGB gain: red");
    near(high->GetScalarComponentAsDouble(200, 0, 0, 1), 100, "shared high-bit RGB gain: green");
}

class TestWindow : public OCTview3R {
public:
    using OCTview3R::documents;
    using OCTview3R::slotShowPlane;
    using OCTview3R::slotPolyFileDialogClosed;
    using OCTview3R::slotDataFileDialogClosed;
    using OCTview3R::slotSetImageData;
    using OCTview3R::slotSetThreshold;
};

void sendKey(QWidget* target, int key)
{
    QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
    QApplication::sendEvent(target, &event);
}

template<class Dialog> void dialogTests(Dialog& dialog)
{
    dialog.setAttribute(Qt::WA_DontShowOnScreen);
    dialog.showDialog();
    sendKey(&dialog, Qt::Key_Escape);
    require(!dialog.isVisible(), "Escape closes idle dialog");
    dialog.showDialog();
    require(dialog.isVisible(), "dialog reopens after Escape");
    dialog.setLoading(true);
    dialog.updateProgress(37);
    dialog.showDialog();
    sendKey(&dialog, Qt::Key_Escape);
    require(dialog.isVisible() && dialog.isLoading(), "Escape cannot abandon active import");
    require(!dialog.template findChild<QPushButton*>("openFileButton")->isEnabled(),
        "reopening busy dialog cannot unlock file selection");
    require(dialog.template findChild<QProgressBar*>("progressBar")->value() == 37,
        "reopening busy dialog preserves progress");
    dialog.setLoading(false);
    dialog.reject();
}

void setInput(OpenData& dialog, const QString& file)
{
    require(QMetaObject::invokeMethod(&dialog, "fileAttributes", Qt::DirectConnection,
        Q_ARG(QString, file), Q_ARG(QString, QString())) && dialog.isValidData(), "select fixture");
}

void rawTests(TestWindow& window, OpenData& dialog, const QString& output)
{
    const QString path = output + "/raw-size.raw";
    auto writeRaw = [&](int size) {
        QFile f(path);
        require(f.open(QIODevice::WriteOnly) && f.write(QByteArray(size, 'a')) == size, "write RAW fixture");
    };
    writeRaw(32);
    setInput(dialog, path);
    auto dimensions = [&](int n) {
        for (auto* name : {"spinBox_width", "spinBox_height", "spinBox_depth"})
            dialog.findChild<QSpinBox*>(name)->setValue(n);
    };
    auto expectRejected = [&] {
        loading reader(&dialog);
        int failures = 0, successes = 0, finished = 0;
        QObject::connect(&reader, &loading::failed, [&](const QString&) { ++failures; });
        QObject::connect(&reader, &loading::dataLoaded, [&](vtkImageData* image) { ++successes; image->Delete(); });
        QObject::connect(&reader, &loading::finished, [&] { ++finished; });
        reader.loadData();
        require(!successes && failures == 1 && finished == 1, "reject RAW once, without an image");
    };
    dimensions(16);
    expectRejected(); // 32 instead of 4096 bytes
    dimensions(std::numeric_limits<int>::max());
    expectRejected(); // overflow, no allocation
    dimensions(16);
    writeRaw(4097);
    expectRejected();
    writeRaw(4096);
    dialog.findChild<QComboBox*>("comboBox_bitsize")->setCurrentIndex(BIT16);
    expectRejected();
    dialog.findChild<QComboBox*>("comboBox_bitsize")->setCurrentIndex(BIT8);
    dialog.showDialog();
    const int count = window.documents().size();
    window.slotProcessDataFile();
    dialog.showDialog();
    require(dialog.isLoading(), "reopen cannot release active worker");
    window.slotProcessDataFile(); // duplicate start must not enqueue a second reader
    // Simulate a later dialog selection before delivery of the queued result.
    setInput(dialog, output + "/channels.tif");
    QElapsedTimer timer;
    timer.start();
    while (dialog.isLoading() && timer.elapsed() < 5000)
        QApplication::processEvents(QEventLoop::AllEvents, 25);
    require(!dialog.isLoading() && window.documents().size() == count + 1, "one import, one document");
    auto* data = window.documents().active();
    require(data->fileName == path && data->dataFormat == DATA_RAW && data->depth == 16,
        "queued RAW import retains original source and dimensions");
    near(data->image->GetScalarComponentAsDouble(15, 15, 15, 0), 97, "actual last RAW byte");
}

void movePlane(ImageData& data, int index)
{
    const int axis = data.planeWidget->GetPlaneOrientation();
    require(axis >= 0 && axis < 3 && data.planeWidget->GetEnabled(), "active plane widget");
    data.planeWidget->SetSliceIndex(index);
    data.planeWidget->InvokeEvent(vtkCommand::InteractionEvent);
    near(data.planeWidget->GetOrigin()[axis], index, "widget moved");
    near(data.clipPlane->GetOrigin()[axis], index, "owning volume follows widget");
}

void cropTests(TestWindow& window)
{
    auto cube = vtkSmartPointer<vtkCubeSource>::New();
    cube->SetBounds(0, 1, 0, 1, 0, 1);
    auto addCube = [&] {
        cube->Update();
        auto poly = vtkPolyData::New();
        poly->DeepCopy(cube->GetOutput());
        window.slotPolyFileDialogClosed(poly, ImportSource{"cube.vtk", DATA_UNDEF, POLY_VTK});
        return window.documents().active();
    };
    auto* data = addCube();
    auto* apply = window.findChild<QPushButton*>("pushButton_render");
    auto* reset = window.findChild<QPushButton*>("resetRangesButton");
    window.findChild<QDoubleSpinBox*>("x0DoubleSpinBox")->setValue(0.25);
    window.findChild<QDoubleSpinBox*>("x1DoubleSpinBox")->setValue(0.75);
    apply->click();
    data->polyMapper->Update();
    auto* cropped = data->polyMapper->GetInput();
    require(cropped->GetNumberOfCells() > 0, "box crossing faces with all vertices outside retains geometry");
    near(cropped->GetBounds()[0], 0.25, "clip lower plane");
    near(cropped->GetBounds()[1], 0.75, "clip upper plane");
    require(data->poly->GetNumberOfCells() == 6, "source geometry is unmodified");
    cube->SetBounds(0, 1.23454, 0, 1, 0, 1);
    data = addCube();
    window.findChild<QDoubleSpinBox*>("y0DoubleSpinBox")->setValue(0.25);
    apply->click();
    require(data->VOI[1] == data->sourceVOI[1], "unaltered mesh bound is exact");
    reset->click();
    data->polyMapper->Update();
    require(data->VOI[1] == data->sourceVOI[1], "Full range bypasses widget rounding");
    require(data->polyMapper->GetInput()->GetNumberOfCells() == 6, "Full range restores all faces");
}

void rgbTests(TestWindow& window, OpenData& dialog, const QString& output)
{
    auto* color = window.findChild<QComboBox*>("comboBox_colorMode");
    auto* width = window.findChild<QSpinBox*>("windowWidthSpinBox");
    auto* maximum = window.findChild<QSpinBox*>("maxThresholdSpinBox");
    const QString file = output + "/channels.tif";
    for (bool blueOnly : {false, true}) {
        const QColor sample = blueOnly ? QColor(0, 0, 180) : QColor(200, 100, 0);
        QImage image(16, 16, QImage::Format_RGB888);
        image.fill(sample);
        for (int y = 0; y < image.height(); ++y)
            image.setPixelColor(0, y, Qt::black);
        require(image.save(file), "write RGB TIFF with Qt");
        setInput(dialog, file);
        loading reader(&dialog);
        const int before = window.documents().size();
        QObject::connect(&reader, &loading::dataLoaded,
            [&](vtkImageData* img, unsigned mask, double lo, double hi, const ImportSource& source) {
                window.slotDataFileDialogClosed(img, mask, lo, hi, source);
            });
        reader.loadData();
        require(window.documents().size() == before + 1, "production RGB TIFF import");
        auto* data = window.documents().active();
        require(data->renderRgb && data->maxValue == (blueOnly ? 19 : 119),
            "luminance threshold accounts for every RGB component");
        require(width->value() == 256 && maximum->value() == data->maxValue, "independent window and threshold");
        data->rgbaVolume->Update();
        auto* rgba = data->rgbaVolume->GetOutput();
        const int expected[] = {sample.red(), sample.green(), sample.blue()};
        for (int c = 0; c < 3; ++c)
            near(rgba->GetScalarComponentAsDouble(1, 0, 0, c),
                expected[c], "automatic RGB preserves channel");
        near(rgba->GetScalarComponentAsDouble(0, 0, 0, 3), 0, "black is transparent");
        near(rgba->GetScalarComponentAsDouble(1, 0, 0, 3), data->maxValue, "nonblack retains its luminance rank");
        color->setCurrentIndex(0);
        require(width->value() == data->maxValue + 1, "grayscale uses luminance window");
        color->setCurrentIndex(1);
        require(width->value() == 256, "return to RGB restores neutral window");
        maximum->setValue(data->maxValue - 1);
        data->rgbaVolume->Update();
        near(data->opacityFun->GetValue(data->maxValue), 0, "composite rejects luminance via its opacity table");
    }
}

void uiTests(QApplication& app, const QString& output)
{
    TestWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1500, 1150);
    window.show();
    auto* loader = window.findChild<OpenData*>();
    require(loader != nullptr, "volume import dialog exists");
    const QString fixture = output + "/gradient.raw";
    QFile file(fixture);
    require(file.open(QIODevice::WriteOnly), "create synthetic fixture");
    file.write(QByteArray(1024, '\0'));
    file.close();
    // Select a generated fixture through the application's actual import dialog.
    // No private state or production test hooks are needed.
    QTimer::singleShot(0, [&] {
        auto* dialog = loader->findChild<QFileDialog*>();
        require(dialog != nullptr, "file selection dialog exists");
        dialog->selectFile(fixture);
        QMetaObject::invokeMethod(dialog, "accept", Qt::DirectConnection);
    });
    loader->openFile();
    require(loader->isValidData(), "synthetic selection accepted");
    auto image = gradient();
    image->Register(nullptr); // load callback consumes one reference
    const ImportSource source{fixture, DATA_RAW, POLY_UNDEF, LITTLE};
    window.slotDataFileDialogClosed(image, 0, 0, 255, source);
    auto* palette = window.findChild<QCheckBox*>("checkBox_adjustColormap");
    auto* automatic = window.findChild<QCheckBox*>("checkBox_autoWindow");
    auto* smooth = window.findChild<QCheckBox*>("checkBox_smoothOpacity");
    auto* width = window.findChild<QSpinBox*>("windowWidthSpinBox");
    auto* level = window.findChild<QSpinBox*>("windowLevelSpinBox");
    auto* minimum = window.findChild<QSpinBox*>("minThresholdSpinBox");
    auto* maximum = window.findChild<QSpinBox*>("maxThresholdSpinBox");
    auto* tabs = window.findChild<QTabWidget*>("tabWidget");
    require(palette && automatic && smooth && width && level && minimum && maximum && tabs,
        "all Designer controls exist");
    require(palette->isChecked() && automatic->isChecked() && !smooth->isChecked(), "new scalar defaults");
    auto* windowSlider = window.findChild<QSlider*>("Slider_windowWidth");
    auto* levelSlider = window.findChild<QSlider*>("Slider_windowLevel");
    windowSlider->setSliderDown(true);
    windowSlider->setSliderPosition(211);
    windowSlider->setSliderPosition(184);
    require(width->value() == 184 && window.documents().active()->windowWidth == 256,
        "Window drag updates numbers without rebuilding intermediate images");
    windowSlider->setSliderDown(false);
    require(window.documents().active()->windowWidth == 184, "Window commits on release");
    levelSlider->setSliderDown(true);
    levelSlider->setSliderPosition(121);
    require(level->value() == 121 && window.documents().active()->windowLevel == 128, "Level previews numbers");
    levelSlider->setSliderDown(false);
    require(window.documents().active()->windowLevel == 121, "Level commits on release");
    width->setValue(128);
    level->setValue(96);
    require(!automatic->isChecked() && palette->isChecked(), "manual W/L disables only Auto window");
    minimum->setValue(100);
    maximum->setValue(200);
    require(width->value() == 128 && level->value() == 96, "UI threshold preserves manual W/L");
    palette->click();
    require(width->value() == 128 && level->value() == 96, "palette toggle preserves manual W/L");
    automatic->click();
    require(width->value() == 256 && level->value() == 128, "Auto window restores source range");
    require(!palette->isChecked(), "Auto window leaves palette toggle alone");
    smooth->click();
    require(smooth->isChecked(), "smooth opacity selectable");
    auto second = gradient(VTK_UNSIGNED_SHORT);
    second->Register(nullptr);
    window.slotDataFileDialogClosed(second, 0, 0, 65535, source);
    require(palette->isChecked() && automatic->isChecked() && !smooth->isChecked(), "second dataset independent defaults");
    require(width->value() == 65536, "16-bit UI window range");
    tabs->setCurrentIndex(0);
    require(!palette->isChecked() && automatic->isChecked() && smooth->isChecked(), "dataset settings restored");
    require(minimum->value() == 100 && maximum->value() == 200, "dataset thresholds restored");
    minimum->setValue(220);
    require(minimum->value() <= maximum->value(), "spin-box interval cannot invert");
    minimum->setValue(100);
    palette->click();
    smooth->click();

    app.processEvents();
    require(window.findChild<QGroupBox*>("groupBox_colorMapping")->grab().save(output + "/color-controls.png"),
        "save actual Designer color controls");
    require(window.findChild<QGroupBox*>("groupBox_threshold")->grab().save(output + "/threshold-controls.png"),
        "save actual Designer threshold controls");

    auto rgb = gradient(VTK_UNSIGNED_CHAR, 3);
    rgb->Register(nullptr);
    window.slotDataFileDialogClosed(rgb, 0, 0, 255, source);
    require(!palette->isEnabled() && !smooth->isEnabled() && automatic->isEnabled(), "RGB controls have accurate availability");
    tabs->setCurrentIndex(0);
    require(palette->isEnabled() && smooth->isEnabled(), "grayscale controls re-enabled");
    auto* lower = window.findChild<QSlider*>("Slider_minThreshold");
    auto* upper = window.findChild<QSlider*>("Slider_maxThreshold");
    auto& a = *window.documents().at(0);
    sendKey(lower, Qt::Key_Right);
    sendKey(upper, Qt::Key_Left);
    require(minimum->value() == 101 && maximum->value() == 199, "arrow keys change both controls");
    require(a.currentMinThreshold == 101 && a.currentMaxThreshold == 199, "arrow keys commit model");
    near(a.threshold->GetOutput()->GetScalarComponentAsDouble(100, 0, 0, 0), 0, "key updates filtering");
    lower->triggerAction(QAbstractSlider::SliderPageStepAdd);
    require(a.currentMinThreshold == 101 + lower->pageStep(), "page step commits threshold");
    lower->setSliderDown(true);
    lower->setSliderPosition(125);
    require(a.currentMinThreshold != 125 && minimum->value() == 125, "drag previews only");
    lower->setSliderDown(false);
    require(a.currentMinThreshold == 125, "release commits threshold");
    QWheelEvent wheel(QPointF(1, 1), QPointF(1, 1), QPoint(), QPoint(0, 120),
        Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(lower, &wheel);
    require(a.currentMinThreshold == lower->value() && lower->value() != 125, "mouse wheel commits threshold");
    minimum->setValue(125);
    sendKey(upper, Qt::Key_Home);
    require(a.currentMaxThreshold == 125 && maximum->value() == 125, "upper endpoint cannot cross lower");
    maximum->setValue(199);
    window.slotShowPlane(true);
    movePlane(a, 3);
    tabs->setCurrentIndex(1);
    movePlane(a, 5);
    require(window.documents().activeIndex() == 1, "inactive widget does not steal tab");
    window.slotShowPlane(true);
    window.slotShowPlane(false);
    tabs->setCurrentIndex(0);
    require(minimum->value() == 125 && maximum->value() == 199, "threshold survives switching tabs");
    movePlane(a, 7);
    cropTests(window);
    movePlane(a, 8);
    tabs->setCurrentIndex(0);
    window.slotShowPlane(false);
    dialogTests(*loader);
    dialogTests(*window.findChild<OpenPoly*>());
    rgbTests(window, *loader, output);
    rawTests(window, *loader, output);
}
}

int main(int argc, char** argv)
{
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QSurfaceFormat::setDefaultFormat(QVTKOpenGLWidget::defaultFormat());
    QApplication app(argc, argv);
    const QString output = QDir::currentPath() + "/tmp/threshold-regression";
    QDir().mkpath(output);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, output);
    app.setOrganizationName("OCTview3R-regression");
    app.setApplicationName("ThresholdRegression");
    // Never block a hidden regression run with a native VTK message box.
    auto log = vtkSmartPointer<TestLog>::New();
    vtkOutputWindow::SetInstance(log);
    try {
        pipelineTests();
        uiTests(app, output);
        require(!log->errors, "no VTK errors during the viewer tests");
        std::printf("PASS: %d viewer regression checks.\n", checks);
        return 0;
    } catch (const std::exception& error) {
        std::printf("FAIL after %d checks: %s\n", checks, error.what());
        return 1;
    }
}
