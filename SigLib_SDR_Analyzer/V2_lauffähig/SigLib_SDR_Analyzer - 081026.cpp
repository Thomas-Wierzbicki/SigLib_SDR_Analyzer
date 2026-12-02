#include "SigLib_SDR_Analyzer.h"
#include <QVBoxLayout>
#include <QFont>

SigLib_SDR_Analyzer::SigLib_SDR_Analyzer(QWidget* parent)
    : QMainWindow(parent)
{
    ui.setupUi(this);

    this->resize(1024, 650);
    this->setWindowTitle("SigLib SDR Analyzer - Aaronia Engine");

    QWidget* centralWidget = new QWidget(this);
    QVBoxLayout* layout = new QVBoxLayout(centralWidget);
    layout->setContentsMargins(15, 15, 15, 15);

    // 1. Das DTMF Textfeld im Aaronia-Stil (Groß und auffällig)
    dtmfDisplay = new QLabel("ERKANNTE DTMF TASTEN: _", centralWidget);
    QFont font("Consolas", 16, QFont::Bold);
    dtmfDisplay->setFont(font);
    dtmfDisplay->setStyleSheet("color: #00FF00; background-color: #111111; padding: 8px; border: 1px solid #333333;");
    layout->addWidget(dtmfDisplay);

    // 2. Das High-End Diagramm
    customPlot = new QCustomPlot(centralWidget);
    layout->addWidget(customPlot);
    setCentralWidget(centralWidget);

    customPlot->addGraph();
    customPlot->graph(0)->setPen(QPen(QColor(0, 160, 255), 2)); // Professionelles SDR-Blau
    customPlot->setAntialiasedElements(QCP::aePlottables | QCP::aeAxes);

    // Hintergrund komplett abdunkeln wie bei echten SDRs
    customPlot->setBackground(QBrush(QColor(15, 15, 15)));
    customPlot->xAxis->setBasePen(QPen(Qt::white));
    customPlot->yAxis->setBasePen(QPen(Qt::white));
    customPlot->xAxis->setTickPen(QPen(Qt::white));
    customPlot->yAxis->setTickPen(QPen(Qt::white));
    customPlot->xAxis->setSubTickPen(QPen(Qt::white));
    customPlot->yAxis->setSubTickPen(QPen(Qt::white));
    customPlot->xAxis->setTickLabelColor(Qt::white);
    customPlot->yAxis->setTickLabelColor(Qt::white);
    customPlot->xAxis->setLabelColor(Qt::white);
    customPlot->yAxis->setLabelColor(Qt::white);

    customPlot->xAxis->setLabel("Frequenz (Hz)");
    customPlot->yAxis->setLabel("Amplitude");
    customPlot->xAxis->setRange(0, 4000);
    customPlot->yAxis->setRange(0, 1000);

    // Gitterlinien dezent im Hintergrund halten
    customPlot->xAxis->grid()->setPen(QPen(QColor(50, 50, 50), 1, Qt::DotLine));
    customPlot->yAxis->grid()->setPen(QPen(QColor(50, 50, 50), 1, Qt::DotLine));

    customPlot->replot();

    // 3. Thread initialisieren
    audioWorker = new AudioWorker(this);

    connect(audioWorker, &AudioWorker::fftDataReady, this, &SigLib_SDR_Analyzer::updateSpectrum);
    connect(audioWorker, &AudioWorker::dtmfDetected, this, &SigLib_SDR_Analyzer::displayDtmf);

    audioWorker->start();
}

SigLib_SDR_Analyzer::~SigLib_SDR_Analyzer()
{
    audioWorker->stop();
}

void SigLib_SDR_Analyzer::updateSpectrum(const QVector<double>& frequencies, const QVector<double>& amplitudes) {
    if (frequencies.isEmpty() || amplitudes.isEmpty()) return;

    // Speicher beim ersten Durchlauf initialisieren
    if (smoothedAmplitudes.size() != amplitudes.size()) {
        smoothedAmplitudes = amplitudes;
    }

    // --- DIE AARONIA-GLÄTTUNG (Exponential Moving Average) ---
    // Je kleiner Alpha (z.B. 0.10), desto ruhiger und edler gleitet die Kurve.
    // Je groesser (z.B. 0.40), desto nervoeser reagiert sie.
    double alpha = 0.15;
    for (int i = 0; i < amplitudes.size(); ++i) {
        smoothedAmplitudes[i] = (alpha * amplitudes[i]) + ((1.0 - alpha) * smoothedAmplitudes[i]);
    }

    // Die geglätteten Daten an die Grafikkarte senden
    customPlot->graph(0)->setData(frequencies, smoothedAmplitudes);

    // Dynamische Hoehen-Skalierung
    double maxAmp = 0;
    for (double amp : smoothedAmplitudes) {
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
    // Tasten im String sammeln und im gruenen Anzeigefeld einblenden
    detectedKeys.append(key);

    // Wenn die Zeile zu lang wird, kuerzen (die letzten 15 Tasten zeigen)
    if (detectedKeys.length() > 15) {
        detectedKeys = detectedKeys.right(15);
    }

    dtmfDisplay->setText("ERKANNTE DTMF TASTEN: " + detectedKeys);
}
