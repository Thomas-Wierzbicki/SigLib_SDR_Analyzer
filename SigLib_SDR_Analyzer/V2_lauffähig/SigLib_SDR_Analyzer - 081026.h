#pragma once

#include <QMainWindow>
#include <QLabel>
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

private:
    Ui::SigLib_SDR_AnalyzerClass ui;

    QCustomPlot* customPlot;
    AudioWorker* audioWorker;
    QLabel* dtmfDisplay;          // Textfeld für erkannte Tasten

    QVector<double> smoothedAmplitudes; // Speicher für die Aaronia-Glättung
    QString detectedKeys;               // Speicher für den Tasten-Verlauf
};