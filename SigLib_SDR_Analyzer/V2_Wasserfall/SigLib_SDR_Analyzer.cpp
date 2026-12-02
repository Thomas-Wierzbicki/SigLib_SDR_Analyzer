#include "SigLib_SDR_Analyzer.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFont>

SigLib_SDR_Analyzer::SigLib_SDR_Analyzer(QWidget* parent)
    : QMainWindow(parent), isSmoothingActive(true), isSquelchActive(true), currentSquelchValue(20), waterfallDataIndex(0)
{
    ui.setupUi(this);

    this->resize(1200, 850);
    this->setWindowTitle("SigLib SDR Analyzer - Aaronia Waterfall Suite");

    QWidget* centralWidget = new QWidget(this);
    QVBoxLayout* mainLayout = new QVBoxLayout(centralWidget);
    mainLayout->setContentsMargins(15, 15, 15, 15);

    // --- HORIZONTALES BEDIENFELD ---
    QHBoxLayout* controlLayout = new QHBoxLayout();

    dtmfDisplay = new QLabel("ERKANNTE DTMF TASTEN: _", centralWidget);
    QFont font("Consolas", 12, QFont::Bold);
    dtmfDisplay->setFont(font);
    dtmfDisplay->setStyleSheet("color: #00FF00; background-color: #111111; padding: 8px; border: 1px solid #333333;");
    controlLayout->addWidget(dtmfDisplay, 2);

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

    QVBoxLayout* sliderLayout = new QVBoxLayout();
    squelchValueLabel = new QLabel("Pegel: 20", centralWidget);
    squelchValueLabel->setStyleSheet("color: #00FFFF; font-weight: bold; font-size: 11px;");

    squelchSlider = new QSlider(Qt::Horizontal, centralWidget);
    squelchSlider->setRange(0, 100);
    squelchSlider->setValue(20);
    squelchSlider->setFixedWidth(200);

    sliderLayout->addWidget(squelchValueLabel, 0, Qt::AlignCenter);
    sliderLayout->addWidget(squelchSlider);
    controlLayout->addLayout(sliderLayout);

    mainLayout->addLayout(controlLayout);

    // --- QCUSTOMPLOT MULTI-PANEL LAYOUT ---
    customPlot = new QCustomPlot(centralWidget);
    mainLayout->addWidget(customPlot);
    setCentralWidget(centralWidget);

    customPlot->setBackground(QBrush(QColor(15, 15, 15)));

    QCPAxisRect* spectrumRect = customPlot->axisRect(0);
    spectrumRect->setBackground(QBrush(QColor(20, 20, 20)));

    QCPAxis* specXAxis = spectrumRect->axis(QCPAxis::atBottom);
    QCPAxis* specYAxis = spectrumRect->axis(QCPAxis::atLeft);

    customPlot->addGraph(specXAxis, specYAxis);
    customPlot->graph(0)->setPen(QPen(QColor(0, 160, 255), 2));

    specXAxis->setLabel("Frequenz (Hz)");
    specYAxis->setLabel("Amplitude");
    specXAxis->setRange(0, 4000);
    specYAxis->setRange(0, 200);
    specXAxis->grid()->setPen(QPen(QColor(60, 60, 60), 1, Qt::DotLine));
    specYAxis->grid()->setPen(QPen(QColor(60, 60, 60), 1, Qt::DotLine));
    specXAxis->setTickLabelColor(Qt::white);
    specYAxis->setTickLabelColor(Qt::white);
    specXAxis->setLabelColor(Qt::white);
    specYAxis->setLabelColor(Qt::white);

    // --- UNTERES DIAGRAMM: Wasserfall ---
    QCPAxisRect* waterfallRect = new QCPAxisRect(customPlot);
    waterfallRect->setBackground(QBrush(QColor(20, 20, 20)));
    customPlot->plotLayout()->addElement(1, 0, waterfallRect);

    QCPAxis* wfXAxis = waterfallRect->axis(QCPAxis::atBottom);
    QCPAxis* wfYAxis = waterfallRect->axis(QCPAxis::atLeft);

    wfXAxis->setLabel("Frequenz (Hz)");
    wfYAxis->setLabel("Zeit-Verlauf (Historie)");
    wfXAxis->setRange(0, 4000);
    wfYAxis->setRange(0, 300);
    wfXAxis->setTickLabelColor(Qt::white);
    wfYAxis->setTickLabelColor(Qt::white);
    wfXAxis->setLabelColor(Qt::white);
    wfYAxis->setLabelColor(Qt::white);

    colorScale = new QCPColorScale(customPlot);
    customPlot->plotLayout()->addElement(1, 1, colorScale);
    colorScale->setType(QCPAxis::atRight);

    // FIX: Beschriftung und Farben ueber das interne Achsen-Objekt steuern
    colorScale->axis()->setLabel("PegelStaerke");
    colorScale->axis()->setLabelColor(Qt::white);
    colorScale->axis()->setTickLabelColor(Qt::white);

    waterfallMap = new QCPColorMap(wfXAxis, wfYAxis);
    waterfallMap->data()->setSize(512, 300);
    waterfallMap->data()->setRange(QCPRange(0, 4000), QCPRange(0, 300));
    waterfallMap->setColorScale(colorScale);

    QCPColorGradient gradient;
    gradient.clearColorStops();
    gradient.setColorStopAt(0.0, QColor(0, 0, 0));
    gradient.setColorStopAt(0.2, QColor(0, 0, 150));
    gradient.setColorStopAt(0.5, QColor(0, 200, 0));
    gradient.setColorStopAt(0.8, QColor(250, 250, 0));
    gradient.setColorStopAt(1.0, QColor(255, 0, 0));
    waterfallMap->setGradient(gradient);
    waterfallMap->setDataRange(QCPRange(0, 80));

    customPlot->connect(specXAxis, SIGNAL(rangeChanged(QCPRange)), wfXAxis, SLOT(setRange(QCPRange)));
    customPlot->connect(wfXAxis, SIGNAL(rangeChanged(QCPRange)), specXAxis, SLOT(setRange(QCPRange)));

    customPlot->setAntialiasedElements(QCP::aePlottables);
    customPlot->replot();

    // --- AUDIO THREAD ---
    audioWorker = new AudioWorker(this);

    connect(audioWorker, &AudioWorker::fftDataReady, this, &SigLib_SDR_Analyzer::updateSpectrum);
    connect(audioWorker, &AudioWorker::dtmfDetected, this, &SigLib_SDR_Analyzer::displayDtmf);

    connect(smoothingCheckBox, &QCheckBox::toggled, this, &SigLib_SDR_Analyzer::onSmoothingToggled);
    connect(filterCheckBox, &QCheckBox::toggled, this, &SigLib_SDR_Analyzer::onFilterToggled);
    connect(squelchCheckBox, &QCheckBox::toggled, this, &SigLib_SDR_Analyzer::onSquelchToggled);
    connect(squelchSlider, &QSlider::valueChanged, this, &SigLib_SDR_Analyzer::onSquelchValueChanged);

    audioWorker->setProperty("isFilterActive", true);
    audioWorker->setProperty("isSquelchActive", true);
    audioWorker->setProperty("squelchThreshold", 20);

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
    squelchSlider->setEnabled(checked);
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
        customPlot->axisRect(0)->axis(QCPAxis::atLeft)->setRange(0, maxAmp * 1.2);
    }
    else {
        customPlot->axisRect(0)->axis(QCPAxis::atLeft)->setRange(0, 200);
    }

    for (int x = 0; x < amplitudes.size(); ++x) {
        double val = currentAmps[x];
        waterfallMap->data()->setCell(x, waterfallDataIndex, val);
    }

    waterfallDataIndex = (waterfallDataIndex + 1) % 300;
    customPlot->replot();
}

void SigLib_SDR_Analyzer::displayDtmf(char key) {
    detectedKeys.append(key);
    if (detectedKeys.length() > 15) {
        detectedKeys = detectedKeys.right(15);
    }
    dtmfDisplay->setText("ERKANNTE DTMF TASTEN: " + detectedKeys);
}
