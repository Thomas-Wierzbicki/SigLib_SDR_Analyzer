#include "audioworker.h"
#include <QDebug>

AudioWorker::AudioWorker(QObject* parent)
    : QThread(parent), isRunning(true), hWaveIn(nullptr) {

    // SigLib Speicher für 512-Punkt FFT allokieren
    pInputBuffer = SUF_VectorArrayAllocate(512);
    pRealData = SUF_VectorArrayAllocate(512);
    pImagData = SUF_VectorArrayAllocate(512);
    pResults = SUF_VectorArrayAllocate(256); // Halbe FFT-Länge
    pFFTCoeffs = SUF_VectorArrayAllocate(512);

    // SigLib-Engines initialisieren
    SIF_Fft(pFFTCoeffs, SIGLIB_NULL_FIX_DATA_PTR, 512);
    SIF_DtmfDetect(8000.0, 512);

    previousKeyCode = SIGLIB_NO_DTMF_SIGNAL;
    keyCodeLength = 0;
    keyCodeRegistered = SIGLIB_FALSE;
}

AudioWorker::~AudioWorker() {
    stop();
    // SigLib Speicher sauber freigeben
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
            waveInReset(hWaveIn); // Holt alle Puffer unblockiert zurück
            for (int i = 0; i < NUM_BUFFERS; i++) {
                waveInUnprepareHeader(hWaveIn, &waveHeaders[i], sizeof(WAVEHDR));
                free(bufferStorage[i]);
            }
            waveInClose(hWaveIn);
            hWaveIn = nullptr;
        }
        quit();
        wait(); // Wartet geordnet, bis der Thread beendet ist
    }
}

void AudioWorker::run() {
    initAudioAndSigLib();
    while (isRunning) {
        msleep(10); // Hält den Thread aktiv, während Windows-Callbacks feuern
    }
}

void AudioWorker::initAudioAndSigLib() {
    WAVEFORMATEX wfx;
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 1;
    wfx.nSamplesPerSec = 8000; // 8 kHz für Telefonie/DTMF
    wfx.wBitsPerSample = 16;
    wfx.cbSize = 0;
    wfx.nBlockAlign = 2;
    wfx.nAvgBytesPerSec = 16000;

    waveInOpen(&hWaveIn, WAVE_MAPPER, &wfx, (DWORD_PTR)waveInProc, (DWORD_PTR)this, CALLBACK_FUNCTION);

    // Ringpuffer für unterbrechungsfreie Hardware-Zuweisung vorbereiten
    for (int i = 0; i < NUM_BUFFERS; i++) {
        bufferStorage[i] = (short*)malloc(512 * sizeof(short));
        waveHeaders[i].lpData = (LPSTR)bufferStorage[i];
        waveHeaders[i].dwBufferLength = 512 * sizeof(short);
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

    WAVEHDR* pWaveHdr = (WAVEHDR*)dwParam1;
    if (pWaveHdr->dwBytesRecorded == 512 * sizeof(short)) {
        short* pRawSamples = (short*)pWaveHdr->lpData;

        // Rohdaten in das SigLib-Format kopieren
        for (int i = 0; i < 512; i++) {
            worker->pInputBuffer[i] = (SLData_t)pRawSamples[i];
        }

        // --- SCHRITT 1: DTMF-ERKENNUNG ÜBER SIGLIB ---
        SLStatus_t KeyCode = SDA_DtmfDetectAndValidate(
            worker->pInputBuffer, 10.0, &worker->previousKeyCode,
            &worker->keyCodeLength, &worker->keyCodeRegistered, 512
        );

        if (KeyCode != SIGLIB_NO_SIGNAL_PRESENT && KeyCode != SIGLIB_NO_DTMF_SIGNAL && KeyCode != SIGLIB_DTMF_CONTINUATION) {
            char asciiChar = (char)SUF_KeyCodeToAscii(KeyCode);
            emit worker->dtmfDetected(asciiChar); // Signal ans GUI senden
        }

        // --- SCHRITT 2: FFT-MATHEMATIK ÜBER SIGLIB ---
        SDA_Copy(worker->pInputBuffer, worker->pRealData, 512);
        SDA_Zeros(worker->pImagData, 512);
        SDA_Rfft(worker->pRealData, worker->pImagData, worker->pFFTCoeffs, SIGLIB_NULL_FIX_DATA_PTR, 512, 9);
        SDA_Magnitude(worker->pRealData, worker->pImagData, worker->pResults, 256);

        // Datenstrukturen für Qt vorbereiten
        QVector<double> freqs(256), amplitudes(256);
        for (int i = 0; i < 256; i++) {
            freqs[i] = i * (8000.0 / 512); // Frequenzachse von 0 bis 4000 Hz
            amplitudes[i] = worker->pResults[i];
        }
        emit worker->fftDataReady(freqs, amplitudes); // Daten-Arrays ans GUI senden
    }

    // Puffer wieder an Windows übergeben
    if (worker->isRunning && worker->hWaveIn) {
        waveInUnprepareHeader(worker->hWaveIn, pWaveHdr, sizeof(WAVEHDR));
        waveInPrepareHeader(worker->hWaveIn, pWaveHdr, sizeof(WAVEHDR));
        waveInAddBuffer(worker->hWaveIn, pWaveHdr, sizeof(WAVEHDR));
    }
}
