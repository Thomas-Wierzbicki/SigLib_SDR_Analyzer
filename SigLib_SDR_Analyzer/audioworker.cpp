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
    
    
    //pBitReverseTable = SUF_IndexTypeArrayAllocate(1024);
    pBitReverseTable = (SLArrayIndex_t*)SUF_VectorArrayAllocate(1024);
    
    // Initialisierung mit 1024 Punkten
    //SIF_Fft(pFFTCoeffs, SIGLIB_NULL_FIX_DATA_PTR, 1024);
    SIF_Fft(pFFTCoeffs, pBitReverseTable, 1024);
    //SIF_DtmfDetect(8000.0, 1024);
    SIF_DtmfDetect(16000.0, 205);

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
    SUF_MemoryFree(pBitReverseTable);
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
    wfx.nSamplesPerSec = 16000;
    wfx.wBitsPerSample = 16;
    wfx.cbSize = 0;
    wfx.nBlockAlign = 2;
    wfx.nAvgBytesPerSec = 16000 * wfx.nBlockAlign;

    waveInOpen(&hWaveIn, WAVE_MAPPER, &wfx, (DWORD_PTR)waveInProc, (DWORD_PTR)this, CALLBACK_FUNCTION);

    // Windows liefert jetzt 1024er Blocks an die Soundkarte
    for (int i = 0; i < NUM_BUFFERS; i++) {
        bufferStorage[i] = (short*)malloc(2048 * sizeof(short));
        waveHeaders[i].lpData = (LPSTR)bufferStorage[i];
        waveHeaders[i].dwBufferLength = 2048 * sizeof(short);
        waveHeaders[i].dwBytesRecorded = 0;
        waveHeaders[i].dwUser = 0;
        waveHeaders[i].dwFlags = 0;
        waveHeaders[i].dwLoops = 0;
        waveInPrepareHeader(hWaveIn, &waveHeaders[i], sizeof(WAVEHDR));
        waveInAddBuffer(hWaveIn, &waveHeaders[i], sizeof(WAVEHDR));
    }
    waveInStart(hWaveIn);
}
/*
void CALLBACK AudioWorker::waveInProc(HWAVEIN hwi, UINT uMsg, DWORD_PTR dwInstance, DWORD_PTR dwParam1, DWORD_PTR dwParam2) {
    AudioWorker* worker = (AudioWorker*)dwInstance;
    if (!worker->isRunning || uMsg != WIM_DATA) return;

    WAVEHDR* pWaveHdr = (WAVEHDR*)dwParam1;
    if (pWaveHdr && pWaveHdr->dwBytesRecorded > 0) {
        short* pRawSamples = (short*)pWaveHdr->lpData;

        // 1. Daten normieren
        for (int i = 0; i < 1024; i++) {
            worker->pInputBuffer[i] = (SLData_t)pRawSamples[i] / 32768.0;
        }

        // 2. Grafik-FFT berechnen (Diese Kurve läuft bei Ihnen perfekt!)
        SDA_Copy(worker->pInputBuffer, worker->pRealData, 1024);
        SDA_Zeros(worker->pImagData, 1024);
        SDA_Rfft(worker->pRealData, worker->pImagData, worker->pFFTCoeffs, SIGLIB_NULL_FIX_DATA_PTR, 1024, 10);
        SDA_Magnitude(worker->pRealData, worker->pImagData, worker->pResults, 512);

        // 3. EIGENE DIREKT-ERKENNUNG AUS DER SPEKTRALKURVE
        // Wir suchen direkt nach den Peaks in den DTMF-Frequenzbändern
        // Auflösung pro Bin ist ca. 7.8125 Hz (8000 / 1024)
        //int lowIdx[] = { 89, 99, 109, 121 };  // 697Hz, 770Hz, 852Hz, 941Hz
        //int highIdx[] = { 154, 171, 189, 209 }; // 1209Hz, 1336Hz, 1477Hz, 1633Hz
        
        
        // 3. KORREKTUR: Mathematisch exakte DTMF-Indizes für 16 kHz (Frequenz / 15.625 Hz)
        int lowIdx[] = { 45, 49, 55, 60 };   // 697Hz, 770Hz, 852Hz, 941Hz
        int highIdx[] = { 77, 85, 95, 105 };  // 1209Hz, 1336Hz, 1477Hz, 1633Hz
        
        
        char dtmfMap[4][4] = {
            {'1','2','3','A'},
            {'4','5','6','B'},
            {'7','8','9','C'},
            {'*','0','#','D'}
        };

        int detectedLow = -1;
        double maxLow = 0.5; // Mindest-Schwellenwert für DTMF-Pegel
        for (int i = 0; i < 4; i++) {
            if ((double)worker->pResults[lowIdx[i]] > maxLow) {
                maxLow = (double)worker->pResults[lowIdx[i]];
                detectedLow = i;
            }
        }

        int detectedHigh = -1;
        double maxHigh = 0.5;
        for (int i = 0; i < 4; i++) {
            if ((double)worker->pResults[highIdx[i]] > maxHigh) {
                maxHigh = (double)worker->pResults[highIdx[i]];
                detectedHigh = i;
            }
        }

        // Wenn sowohl ein tiefer als auch ein hoher Ton gleichzeitig aktiv sind -> Treffer!
        if (detectedLow != -1 && detectedHigh != -1) {
            char foundKey = dtmfMap[detectedLow][detectedHigh];

            static char lastKey = ' ';
            static int debounceCounter = 0;

            if (foundKey == lastKey) {
                debounceCounter++;
                // Erst wenn das Signal 2 Blöcke lang stabil steht, feuern wir es ab
                if (debounceCounter == 2) {
                    emit worker->dtmfDetected(foundKey);
                }
            }
            else {
                lastKey = foundKey;
                debounceCounter = 0;
            }
        }
        else {
            // Bei Stille setzen wir den Entprell-Filter zurück
            static int silenceCounter = 0;
            silenceCounter++;
            if (silenceCounter > 3) {
                // Ermöglicht die Neueingabe derselben Taste
            }
        }

        // 4. Daten an die Grafik senden (Unberührt, damit die Kurve flüssig bleibt)
                // 4. Daten an die Grafik senden
        QVector<double> freqs(512), amplitudes(512);
        for (int i = 0; i < 512; i++) {
            // FIX: Zurück auf 8000.0, da die echte Bin-Auflösung 7.8125 Hz (8000 / 1024) beträgt!
            freqs[i] = i * (16000.0 / 1024);
            amplitudes[i] = (double)worker->pResults[i] * 100.0;
        }
        emit worker->fftDataReady(freqs, amplitudes);

    }

    if (worker->isRunning && worker->hWaveIn) {
        waveInUnprepareHeader(worker->hWaveIn, pWaveHdr, sizeof(WAVEHDR));
        waveInPrepareHeader(worker->hWaveIn, pWaveHdr, sizeof(WAVEHDR));
        waveInAddBuffer(worker->hWaveIn, pWaveHdr, sizeof(WAVEHDR));
    }
}
*/

void CALLBACK AudioWorker::waveInProc(HWAVEIN hwi, UINT uMsg, DWORD_PTR dwInstance, DWORD_PTR dwParam1, DWORD_PTR dwParam2) {
    AudioWorker* worker = (AudioWorker*)dwInstance;
    if (!worker->isRunning || uMsg != WIM_DATA) return;

    WAVEHDR* pWaveHdr = (WAVEHDR*)dwParam1;
    if (pWaveHdr && pWaveHdr->dwBytesRecorded > 0) {
        short* pRawSamples = (short*)pWaveHdr->lpData;

        // 1. Daten normieren
        for (int i = 0; i < 1024; i++) {
            worker->pInputBuffer[i] = (SLData_t)pRawSamples[i] / 32768.0;
        }

        // 2. Grafik-FFT berechnen
        SDA_Copy(worker->pInputBuffer, worker->pRealData, 1024);
        SDA_Zeros(worker->pImagData, 1024);

        // Nutzt die dynamische Bit-Reverse-Tabelle zur Vermeidung von Speicherabstürzen
        SDA_Rfft(worker->pRealData, worker->pImagData, worker->pFFTCoeffs, worker->pBitReverseTable, 1024, 10);
        SDA_Magnitude(worker->pRealData, worker->pImagData, worker->pResults, 512);

        // 3. INTEGRATION: OPTIMIERTE DTMF-ZUSTANDSMASCHINE
        // Mathematisch exakte Frequenz-Bins für 16000 Hz Abtastung und 1024-Punkt FFT
        int lowIdx[]  = { 45, 49, 55, 60 };   // 697Hz, 770Hz, 852Hz, 941Hz
        int highIdx[] = { 77, 85, 95, 105 };  // 1209Hz, 1336Hz, 1477Hz, 1633Hz

        char dtmfMap[4][4] = {
            {'1','2','3','A'},
            {'4','5','6','B'},
            {'7','8','9','C'},
            {'*','0','#','D'}
        };

        int detectedLow = -1;
        double maxLow = 0.5; // Schwellenwert für Signalerkennung
        for (int i = 0; i < 4; i++) {
            // Absicherung gegen Array-Überschreitung
            if (lowIdx[i] < 512 && (double)worker->pResults[lowIdx[i]] > maxLow) {
                maxLow = (double)worker->pResults[lowIdx[i]];
                detectedLow = i;
            }
        }

        int detectedHigh = -1;
        double maxHigh = 0.5;
        for (int i = 0; i < 4; i++) {
            if (highIdx[i] < 512 && (double)worker->pResults[highIdx[i]] > maxHigh) {
                maxHigh = (double)worker->pResults[highIdx[i]];
                detectedHigh = i;
            }
        }

        // Statische Variablen für die präzise Entprellung und Flankenerkennung
        static char lastKey = ' ';
        static int validBlockCounter = 0;
        static int silenceBlockCounter = 0;
        static bool keyHasFeuered = false; // Verhindert Mehrfach-Auslösung bei gedrückter Taste

        if (detectedLow != -1 && detectedHigh != -1) {
            char foundKey = dtmfMap[detectedLow][detectedHigh];
            silenceBlockCounter = 0; // Stille-Zähler zurücksetzen, da ein Signal anliegt

            if (foundKey == lastKey) {
                validBlockCounter++;
                // Wenn das Signal 2 Blöcke (~128ms) stabil anliegt und noch nicht gefeuert wurde
                if (validBlockCounter >= 2 && !keyHasFeuered) {
                    emit worker->dtmfDetected(foundKey);
                    keyHasFeuered = true; // Sperrt weiteres Feuern, solange die Taste gedrückt bleibt
                }
            } else {
                // Falls sich die Taste ohne Stille blitzschnell ändert (z.B. schneller Wechsel)
                lastKey = foundKey;
                validBlockCounter = 1;
                keyHasFeuered = false;
            }
        }
        else {
            // Sichern des Loslassens (Echte Stille-Erkennung)
            silenceBlockCounter++;
            // Erst wenn mindestens 2 Blöcke (~128ms) echte Stille herrschte,
            // geben wir das System für die nächste Taste vollständig frei!
            if (silenceBlockCounter >= 2) {
                lastKey = ' ';
                validBlockCounter = 0;
                keyHasFeuered = false;
            }
        }

        // 4. Daten an die Grafik senden
        QVector<double> freqs(512), amplitudes(512);
        for (int i = 0; i < 512; i++) {
            freqs[i] = i * (16000.0 / 1024);
            amplitudes[i] = (double)worker->pResults[i] * 100.0;
        }
        emit worker->fftDataReady(freqs, amplitudes);
    }

    if (worker->isRunning && worker->hWaveIn && pWaveHdr) {
        waveInUnprepareHeader(worker->hWaveIn, pWaveHdr, sizeof(WAVEHDR));
        waveInPrepareHeader(worker->hWaveIn, pWaveHdr, sizeof(WAVEHDR));
        waveInAddBuffer(worker->hWaveIn, pWaveHdr, sizeof(WAVEHDR));
    }
}
