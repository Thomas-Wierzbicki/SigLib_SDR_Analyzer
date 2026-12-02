#pragma once

#include <QMainWindow>
#include <QLabel>
#include <QCheckBox>
#include <QSlider>
#include "ui_SigLib_SDR_Analyzer.h"
#include "qcustomplot.h" 
#include "audioworker.h" 

class SigLib_SDR_Analyzer : public QMainWindow
{
    Q_OBJECT

public:
    SigLib_SDR_Analyzer(QWidget* parent = nullptr);
    ~SigLib_SDR_Analyzer();

private slots:
    void updateSpectrum(const QVector<double>& frequencies, const QVector<double>& amplitudes);
    void displayDtmf(char key);

    void onSmoothingToggled(bool checked);
    void onFilterToggled(bool checked);
    void onSquelchToggled(bool checked);
    void onSquelchValueChanged(int value);

private:
    Ui::SigLib_SDR_AnalyzerClass ui;

    QCustomPlot* customPlot;
    AudioWorker* audioWorker;
    QLabel* dtmfDisplay;

    QCheckBox* smoothingCheckBox;
    QCheckBox* filterCheckBox;
    QCheckBox* squelchCheckBox;
    QSlider* squelchSlider;
    QLabel* squelchValueLabel;

    // --- NEU: WASSERFALL-KOMPONENTEN ---
    QCPColorMap* waterfallMap;
    QCPColorScale* colorScale;
    int waterfallDataIndex; // Verfolgt die aktuelle Zeile im Wasserfall

    QVector<double> smoothedAmplitudes;
    QString detectedKeys;

    bool isSmoothingActive;
    bool isSquelchActive;
    int currentSquelchValue;
};
