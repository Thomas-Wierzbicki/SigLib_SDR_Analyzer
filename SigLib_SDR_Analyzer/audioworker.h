#pragma once
#include <QThread>
#include <QVector>
#include <windows.h>
#include <mmsystem.h>
#include <siglib.h>

#define NUM_BUFFERS 3

class AudioWorker : public QThread {
    Q_OBJECT

private:
    volatile bool isRunning;
    HWAVEIN hWaveIn;
    WAVEHDR waveHeaders[NUM_BUFFERS];
    short* bufferStorage[NUM_BUFFERS];

    // SigLib Datenpuffer auf 1024 verdoppelt
    SLData_t* pInputBuffer;
    SLData_t* pRealData;
    SLData_t* pImagData;
    SLData_t* pResults;
    SLData_t* pFFTCoeffs;
    //SLArrayIndex_t pBitReverseTable[1024];
    SLArrayIndex_t* pBitReverseTable;


    SLStatus_t previousKeyCode;
    SLFixData_t keyCodeLength;
    SLFixData_t keyCodeRegistered;

    void initAudioAndSigLib();

public:
    AudioWorker(QObject* parent = nullptr);
    ~AudioWorker();
    void stop();

protected:
    void run() override;

    static void CALLBACK waveInProc(HWAVEIN hwi, UINT uMsg, DWORD_PTR dwInstance, DWORD_PTR dwParam1, DWORD_PTR dwParam2);

signals:
    // Sendet nun 512 diskrete Amplitudenlinien an das GUI-Fenster
    void fftDataReady(const QVector<double>& frequencies, const QVector<double>& amplitudes);
    void dtmfDetected(char key);
};
