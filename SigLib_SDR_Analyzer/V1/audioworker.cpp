#include "audioworker.h"
#include <QDebug>
#include <QVariant> // Sichert die Schieberegler-Auslesung ab

AudioWorker::AudioWorker(QObject* parent)
    : QThread(parent), isRunning(true), hWaveIn(nullptr) {

    // Speicher fuer die 1024-Punkt FFT allokieren
    pInputBuffer = SUF_VectorArrayAllocate(1024);
    pRealData = SUF_VectorArrayAllocate(1024);
    pImagData = SUF_VectorArrayAllocate(1024);
    pResults = SUF_VectorArrayAllocate(512); // Halbe FFT-Laenge fuer Amplituden
    pFFTCoeffs = SUF_VectorArrayAllocate(1024);

    // Initialisierung mit 1024 Punkten
    SIF_Fft(pFFTCoeffs, SIGLIB_NULL_FIX_DATA_PTR, 1024);
    SIF_DtmfDetect(8000.0, 1024);

    previousKeyCode = SIGLIB_NO_DTMF_SIGNAL;
    keyCodeLength = 0;
    keyCodeRegistered = SIGLIB_FALSE;
}

AudioWorker::~AudioWorker() {
    stop();
    SUF_MemoryFree(pInputBuffer);
    SUF_MemoryFree(pRealData);
    SUF_MemoryFree(pImagData);
    SUF_MemoryFree(pResults);
    SUF_MemoryFree(pFFTCoeffs);
}

void AudioWorker::stop() {
    if (isRunning) {
        isRunning = false;
        if (hWaveIn) {
            waveInStop(hWaveIn);
            waveInReset(hWaveIn);
            for (int i = 0; i < NUM_BUFFERS; i++) {
                waveInUnprepareHeader(hWaveIn, &waveHeaders[i], sizeof(WAVEHDR));
                free(bufferStorage[i]);
            }
            waveInClose(hWaveIn);
            hWaveIn = nullptr;
        }
        quit();
        wait();
    }
}

void AudioWorker::run() {
    initAudioAndSigLib();
    while (isRunning) {
        msleep(10);
    }
}

void AudioWorker::initAudioAndSigLib() {
    WAVEFORMATEX wfx;
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 1;
    wfx.nSamplesPerSec = 8000;
    wfx.wBitsPerSample = 16;
    wfx.cbSize = 0;
    wfx.nBlockAlign = 2;
    wfx.nAvgBytesPerSec = 16000;

    waveInOpen(&hWaveIn, WAVE_MAPPER, &wfx, (DWORD_PTR)waveInProc, (DWORD_PTR)this, CALLBACK_FUNCTION);

    // Windows liefert jetzt 1024er Blocks an die Soundkarte
    for (int i = 0; i < NUM_BUFFERS; i++) {
        bufferStorage[i] = (short*)malloc(1024 * sizeof(short));
        waveHeaders[i].lpData = (LPSTR)bufferStorage[i];
        waveHeaders[i].dwBufferLength = 1024 * sizeof(short);
        waveHeaders[i].dwBytesRecorded = 0;
        waveHeaders[i].dwUser = 0;
        waveHeaders[i].dwFlags = 0;
        waveHeaders[i].dwLoops = 0;
        waveInPrepareHeader(hWaveIn, &waveHeaders[i], sizeof(WAVEHDR));
        waveInAddBuffer(hWaveIn, &waveHeaders[i], sizeof(WAVEHDR));
    }
    waveInStart(hWaveIn);
}

void CALLBACK AudioWorker::waveInProc(HWAVEIN hwi, UINT uMsg, DWORD_PTR dwInstance, DWORD_PTR dwParam1, DWORD_PTR dwParam2) {
    AudioWorker* worker = (AudioWorker*)dwInstance;
    if (!worker->isRunning || uMsg != WIM_DATA) return;

    bool isFilterActive = worker->property("isFilterActive").toBool();
    if (!worker->property("isFilterActive").isValid()) isFilterActive = true;

    bool isSquelchActive = worker->property("isSquelchActive").toBool();
    if (!worker->property("isSquelchActive").isValid()) isSquelchActive = true;

    int squelchThreshold = worker->property("squelchThreshold").toInt();
    if (!worker->property("squelchThreshold").isValid()) squelchThreshold = 200;

    WAVEHDR* pWaveHdr = (WAVEHDR*)dwParam1;
    if (pWaveHdr->dwBytesRecorded == 1024 * sizeof(short)) {
        short* pRawSamples = (short*)pWaveHdr->lpData;

        for (int i = 0; i < 1024; i++) {
            worker->pInputBuffer[i] = (SLData_t)pRawSamples[i];
        }

        // --- SCHRITT 1: GRAFIK- & MESS-FFT BERECHNEN ---
        SDA_Copy(worker->pInputBuffer, worker->pRealData, 1024);
        SDA_Zeros(worker->pImagData, 1024);
        SDA_Rfft(worker->pRealData, worker->pImagData, worker->pFFTCoeffs, SIGLIB_NULL_FIX_DATA_PTR, 1024, 10);
        SDA_Magnitude(worker->pRealData, worker->pImagData, worker->pResults, 512);

        // --- SCHRITT 2: SAUBERE C++ ENERGIE-MESSUNG (Ersetzt das fehlerhafte SDA_Energy) ---
        double roomEnergy = 0.0;
        for (int i = 0; i < 512; i++) {
            roomEnergy += worker->pResults[i];
        }
        // Durchschnittliche Energie pro Frequenz-Bin berechnen
        roomEnergy /= 512.0;

        // --- SCHRITT 3: FILTER-PUFFER FÜR DTMF BAUEN ---
        SLData_t* pDtmfBuffer = SUF_VectorArrayAllocate(1024);
        SDA_Copy(worker->pInputBuffer, pDtmfBuffer, 1024);

        if (isFilterActive) {
            SLData_t* pTmpReal = SUF_VectorArrayAllocate(1024);
            SLData_t* pTmpImag = SUF_VectorArrayAllocate(1024);
            SDA_Copy(pDtmfBuffer, pTmpReal, 1024);
            SDA_Zeros(pTmpImag, 1024);
            SDA_Rfft(pTmpReal, pTmpImag, worker->pFFTCoeffs, SIGLIB_NULL_FIX_DATA_PTR, 1024, 10);

            // Alles ueber 1650 Hz kappen (Index 212 bei 1024er FFT)
            for (int i = 212; i < 512; i++) {
                pTmpReal[i] = 0.0; pTmpImag[i] = 0.0;
            }

            SDA_Cifft(pTmpReal, pTmpImag, worker->pFFTCoeffs, SIGLIB_NULL_FIX_DATA_PTR, 1024, 10);
            SDA_Copy(pTmpReal, pDtmfBuffer, 1024);

            SUF_MemoryFree(pTmpReal); SUF_MemoryFree(pTmpImag);
        }

        // --- SCHRITT 4: SQUELCH-ENTSCHEIDUNG ---
        if (isSquelchActive && (roomEnergy < (double)squelchThreshold)) {
            SDA_Zeros(pDtmfBuffer, 1024);
        }

        // --- SCHRITT 5: DTMF DETEKTOR FEUERT ---
        SLStatus_t KeyCode = SDA_DtmfDetectAndValidate(
            pDtmfBuffer, 20.0, &worker->previousKeyCode,
            &worker->keyCodeLength, &worker->keyCodeRegistered, 1024
        );
        SUF_MemoryFree(pDtmfBuffer);

        if (KeyCode != SIGLIB_NO_SIGNAL_PRESENT && KeyCode != SIGLIB_NO_DTMF_SIGNAL && KeyCode != SIGLIB_DTMF_CONTINUATION) {
            char asciiChar = (char)SUF_KeyCodeToAscii(KeyCode);
            emit worker->dtmfDetected(asciiChar);
        }

        // --- SCHRITT 6: DATEN ANS GUI SENDEN ---
        QVector<double> freqs(512), amplitudes(512);
        for (int i = 0; i < 512; i++) {
            freqs[i] = i * (8000.0 / 1024);
            amplitudes[i] = worker->pResults[i];
        }
        emit worker->fftDataReady(freqs, amplitudes);
    }

    if (worker->isRunning && worker->hWaveIn) {
        waveInUnprepareHeader(worker->hWaveIn, pWaveHdr, sizeof(WAVEHDR));
        waveInPrepareHeader(worker->hWaveIn, pWaveHdr, sizeof(WAVEHDR));
        waveInAddBuffer(worker->hWaveIn, pWaveHdr, sizeof(WAVEHDR));
    }
}
