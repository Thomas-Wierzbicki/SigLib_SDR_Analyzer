#include "SigLib_SDR_Analyzer.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFont>

SigLib_SDR_Analyzer::SigLib_SDR_Analyzer(QWidget* parent)
    : QMainWindow(parent), isSmoothingActive(true), isSquelchActive(true), currentSquelchValue(15000)
{
    ui.setupUi(this);

    this->resize(1200, 700);
    this->setWindowTitle("SigLib SDR Analyzer - Aaronia Control Suite");

    QWidget* centralWidget = new QWidget(this);
    QVBoxLayout* mainLayout = new QVBoxLayout(centralWidget);
    mainLayout->setContentsMargins(15, 15, 15, 15);

    // --- HORIZONTALES BEDIENFELD ---
    QHBoxLayout* controlLayout = new QHBoxLayout();

    // 1. Das DTMF Textfeld
    dtmfDisplay = new QLabel("ERKANNTE DTMF TASTEN: _", centralWidget);
    QFont font("Consolas", 12, QFont::Bold);
    dtmfDisplay->setFont(font);
    dtmfDisplay->setStyleSheet("color: #00FF00; background-color: #111111; padding: 8px; border: 1px solid #333333;");
    controlLayout->addWidget(dtmfDisplay, 2);

    // 2. Drei Kaestchen fuer DSP-Funktionen
    smoothingCheckBox = new QCheckBox("Kurven-Glaettung", centralWidget);
    smoothingCheckBox->setChecked(true);
    smoothingCheckBox->setStyleSheet("color: white; font-weight: bold;");
    controlLayout->addWidget(smoothingCheckBox);

    filterCheckBox = new QCheckBox("1650Hz Tiefpass", centralWidget);
    filterCheckBox->setChecked(true);
    filterCheckBox->setStyleSheet("color: white; font-weight: bold;");
    controlLayout->addWidget(filterCheckBox);

    squelchCheckBox = new QCheckBox("Squelch (Rauschsperre)", centralWidget);
    squelchCheckBox->setChecked(true);
    squelchCheckBox->setStyleSheet("color: white; font-weight: bold;");
    controlLayout->addWidget(squelchCheckBox);

    // 3. Squelch-Schieberegler Sektion (Vertikal verpackt fuer Schalter + Text)
    QVBoxLayout* sliderLayout = new QVBoxLayout();
    squelchValueLabel = new QLabel("Pegel: 15000", centralWidget);
    squelchValueLabel->setStyleSheet("color: #00FFFF; font-weight: bold; font-size: 11px;");

    squelchSlider = new QSlider(Qt::Horizontal, centralWidget);
    squelchSlider->setRange(10, 30000);
    squelchSlider->setValue(15000);
    squelchSlider->setFixedWidth(1500); // Gibt dem Regler ein gutes Gefuehl beim Schieben

    sliderLayout->addWidget(squelchValueLabel, 0, Qt::AlignCenter);
    sliderLayout->addWidget(squelchSlider);
    controlLayout->addLayout(sliderLayout);

    mainLayout->addLayout(controlLayout);

    // --- DIAGRAMM ---
    customPlot = new QCustomPlot(centralWidget);
    mainLayout->addWidget(customPlot);
    setCentralWidget(centralWidget);

    customPlot->addGraph();
    customPlot->graph(0)->setPen(QPen(QColor(0, 160, 255), 2));
    customPlot->setAntialiasedElements(QCP::aePlottables | QCP::aeAxes);
    customPlot->setBackground(QBrush(QColor(15, 15, 15)));

    customPlot->xAxis->setBasePen(QPen(Qt::white));
    customPlot->yAxis->setBasePen(QPen(Qt::white));
    customPlot->xAxis->setTickPen(QPen(Qt::white));
    customPlot->yAxis->setTickPen(QPen(Qt::white));
    customPlot->xAxis->setTickLabelColor(Qt::white);
    customPlot->yAxis->setTickLabelColor(Qt::white);
    customPlot->xAxis->setLabelColor(Qt::white);
    customPlot->yAxis->setLabelColor(Qt::white);
    customPlot->xAxis->setLabel("Frequenz (Hz)");
    customPlot->yAxis->setLabel("Amplitude");
    customPlot->xAxis->setRange(0, 4000);
    customPlot->yAxis->setRange(0, 1000);
    customPlot->xAxis->grid()->setPen(QPen(QColor(50, 50, 50), 1, Qt::DotLine));
    customPlot->yAxis->grid()->setPen(QPen(QColor(50, 50, 50), 1, Qt::DotLine));

    customPlot->replot();

    // --- THREAD INITIALISIERUNG ---
    audioWorker = new AudioWorker(this);

    connect(audioWorker, &AudioWorker::fftDataReady, this, &SigLib_SDR_Analyzer::updateSpectrum);
    connect(audioWorker, &AudioWorker::dtmfDetected, this, &SigLib_SDR_Analyzer::displayDtmf);

    connect(smoothingCheckBox, &QCheckBox::toggled, this, &SigLib_SDR_Analyzer::onSmoothingToggled);
    connect(filterCheckBox, &QCheckBox::toggled, this, &SigLib_SDR_Analyzer::onFilterToggled);
    connect(squelchCheckBox, &QCheckBox::toggled, this, &SigLib_SDR_Analyzer::onSquelchToggled);
    connect(squelchSlider, &QSlider::valueChanged, this, &SigLib_SDR_Analyzer::onSquelchValueChanged);

    // Initiale Werte an den Thread uebergeben
    audioWorker->setProperty("isFilterActive", true);
    audioWorker->setProperty("isSquelchActive", true);
    audioWorker->setProperty("squelchThreshold", 15000);

    audioWorker->start();
}

SigLib_SDR_Analyzer::~SigLib_SDR_Analyzer() {
    audioWorker->stop();
}

void SigLib_SDR_Analyzer::onSmoothingToggled(bool checked) {
    isSmoothingActive = checked;
}

void SigLib_SDR_Analyzer::onFilterToggled(bool checked) {
    if (audioWorker) audioWorker->setProperty("isFilterActive", checked);
}

void SigLib_SDR_Analyzer::onSquelchToggled(bool checked) {
    isSquelchActive = checked;
    squelchSlider->setEnabled(checked); // Schieber deaktivieren, wenn Squelch aus ist
    if (audioWorker) audioWorker->setProperty("isSquelchActive", checked);
}

void SigLib_SDR_Analyzer::onSquelchValueChanged(int value) {
    currentSquelchValue = value;
    squelchValueLabel->setText(QString("Pegel: %1").arg(value));
    if (audioWorker) audioWorker->setProperty("squelchThreshold", value);
}

void SigLib_SDR_Analyzer::updateSpectrum(const QVector<double>& frequencies, const QVector<double>& amplitudes) {
    if (frequencies.isEmpty() || amplitudes.isEmpty()) return;

    if (isSmoothingActive) {
        if (smoothedAmplitudes.size() != amplitudes.size()) {
            smoothedAmplitudes = amplitudes;
        }
        double alpha = 0.15;
        for (int i = 0; i < amplitudes.size(); ++i) {
            smoothedAmplitudes[i] = (alpha * amplitudes[i]) + ((1.0 - alpha) * smoothedAmplitudes[i]);
        }
        customPlot->graph(0)->setData(frequencies, smoothedAmplitudes);
    }
    else {
        customPlot->graph(0)->setData(frequencies, amplitudes);
    }

    double maxAmp = 0;
    const QVector<double>& currentAmps = isSmoothingActive ? smoothedAmplitudes : amplitudes;
    for (double amp : currentAmps) {
        if (amp > maxAmp) maxAmp = amp;
    }

    if (maxAmp > 5.0) {
        customPlot->yAxis->setRange(0, maxAmp * 1.2);
    }
    else {
        customPlot->yAxis->setRange(0, 1000);
    }

    customPlot->replot();
}

void SigLib_SDR_Analyzer::displayDtmf(char key) {
    detectedKeys.append(key);
    if (detectedKeys.length() > 15) {
        detectedKeys = detectedKeys.right(15);
    }
    dtmfDisplay->setText("ERKANNTE DTMF TASTEN: " + detectedKeys);
}
