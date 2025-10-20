#ifndef SPEAKER_H
#define SPEAKER_H

#include <Arduino.h>
#include "driver/dac.h"
#include "esp_attr.h"         // IRAM_ATTR
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "soc/timer_group_struct.h"
#include "driver/timer.h"

// -----------------------------------------------------------------------------
// Configuration
// -----------------------------------------------------------------------------
#ifndef MAX_SPEAKER_ISR_BUFFER_SIZE
#define MAX_SPEAKER_ISR_BUFFER_SIZE 1024
#endif

#ifndef MAX_OUTPUT_SAMPLE_RATE
#define MAX_OUTPUT_SAMPLE_RATE 8000
#endif

#ifndef DEFAULT_OBJECT_BUFFER_SIZE
#define DEFAULT_OBJECT_BUFFER_SIZE 16384
#endif

// -----------------------------------------------------------------------------
// Global ISR buffer (shared single producer/consumer output buffer)
// -----------------------------------------------------------------------------
static uint8_t *SpeakerISRBuffer = nullptr;              // allocated by startSpeakerISR()
static volatile int SpeakerISRReadPtr = 0;              // next position to write (producer side)

// Synchronization primitive for buffer operations
SemaphoreHandle_t speakerSemaphore;
static portMUX_TYPE isrMux = portMUX_INITIALIZER_UNLOCKED;

// Hardware / timer handles
static hw_timer_t* speakerTimer = nullptr;
static dac_channel_t SpeakerDACChannel = DAC_CHANNEL_1; // GPIO25 by default

// Forward declarations
void startSpeakerISR();
void stopSpeakerISR();
void IRAM_ATTR speakerISR();

// -----------------------------------------------------------------------------
// Speaker class: logical audio source that feeds the ISR buffer
// -----------------------------------------------------------------------------
class Speaker {
public:
    // Create a Speaker object. First constructed instance will start the ISR engine.
    // objectBufferSize is the size of the per-instance circular buffer (signed int8 samples).
    Speaker(float sampleRate = 8000.0f, int objectBufferSize = DEFAULT_OBJECT_BUFFER_SIZE);

    // Destructor: stops ISR engine if this was the last instance and frees resources.
    ~Speaker();

    // Change the playback sample rate for this instance (in Hz).
    void setSampleRate(float rate);

    // Feed a signed sample (-127..+127) into this object's buffer; returns true if queued.
    bool feed(const int8_t sample);
    bool isPlaying();
    // Optionally allow pushing a block of samples
    int feed(const int8_t* samples, int count);

    // Returns how many free samples are available in this object's buffer
    int available();

private:
    // Static instance count: controls global ISR start/stop
    static int instanceCount;

    // Per-instance circular buffer (signed samples -127..+127)
    int8_t* objectBuffer;
    int objectBufferSize;
    volatile int objectWritePtr;
    volatile int objectReadPtr;   // read pointer used by audioTask
    volatile int objectISRBufferWritePtr;
    // Expected sample index marker so we know whether ISR has already played past a region
    // We'll use a sample-counter-based marker: the global ISR sample counter when we last wrote
    volatile uint32_t lastISRGlobalWriteCounter;
    unsigned long expectedTimeOfRead;
    // Instance sample rate (Hz)
    float objectSampleRate;

    // FreeRTOS task that consumes objectBuffer, resamples and pushes into SpeakerISRBuffer
    TaskHandle_t audioTaskHandle;
    static void audioTaskEntry(void* param);
    void audioTask();

};

// -----------------------------------------------------------------------------
// Implementation (inline in header for convenience)
// -----------------------------------------------------------------------------

// Static member init
int Speaker::instanceCount = 0;

// -----------------------------------------------------------------------------
// Constructor / Destructor
// -----------------------------------------------------------------------------
Speaker::Speaker(float sampleRate, int objBufSize)
: objectBuffer(nullptr), objectBufferSize(objBufSize), objectWritePtr(0), objectReadPtr(0),
  lastISRGlobalWriteCounter(0), objectSampleRate(sampleRate), audioTaskHandle(nullptr),objectISRBufferWritePtr(0),expectedTimeOfRead(0)
{
    // allocate object buffer
    if (objectBufferSize <= 0) objectBufferSize = DEFAULT_OBJECT_BUFFER_SIZE;
    objectBuffer = (int8_t*)malloc(objectBufferSize);
    if (objectBuffer == nullptr) {
        // allocation failed; set size to 0 to avoid further use
        objectBufferSize = 0;
    }

    // increment instance count and possibly start global ISR
    portENTER_CRITICAL(&isrMux);
    instanceCount++;
    bool needStart = (instanceCount == 1);
    portEXIT_CRITICAL(&isrMux);

    if (needStart) {
        startSpeakerISR(); // default rate
    }
    // create audio task
    xTaskCreatePinnedToCore(audioTaskEntry, "audioTask", 4096, this, 1, &audioTaskHandle, 0);
}

Speaker::~Speaker() {
    // delete audio task
    if (audioTaskHandle) {
        vTaskDelete(audioTaskHandle);
        audioTaskHandle = nullptr;
    }

    // free object buffer
    if (objectBuffer) {
        free(objectBuffer);
        objectBuffer = nullptr;
    }

    // decrement instance count and possibly stop global ISR
    portENTER_CRITICAL(&isrMux);
    instanceCount--;
    bool needStop = (instanceCount == 0);
    portEXIT_CRITICAL(&isrMux);

    if (needStop) {
        stopSpeakerISR();
    }
}

// -----------------------------------------------------------------------------
// Public API
// -----------------------------------------------------------------------------

void Speaker::setSampleRate(float rate) {
    if (rate <= 0) return;
    objectSampleRate = rate;
}

bool Speaker::feed(int8_t sample) {
    return feed(&sample,1);
}
bool Speaker::isPlaying(){
    return expectedTimeOfRead>=millis();
}
int Speaker::feed(const int8_t* samples, int count) {
    if (!samples || count <= 0 || !objectBuffer) return 0;
    int added = 0;
    for (int i = 0; i < count; ++i) {
        int nextWrite = (objectWritePtr + 1) % objectBufferSize;
        if (nextWrite == objectReadPtr) {
            // delay(10);
            // continue;
            break; // buffer full
        }
        objectBuffer[objectWritePtr] = samples[i];
        objectWritePtr = nextWrite;
        added++;
    }
    return added;
}


int Speaker::available() {
    if (!objectBuffer) return 0;
    return (objectReadPtr + objectBufferSize - objectWritePtr - 1) % objectBufferSize;
}


// -----------------------------------------------------------------------------
// Audio task implementation
// The task consumes samples from the object's buffer at objectSampleRate and
// converts them into DAC-ready bytes (0..255) to push into the global ISR buffer.
// -----------------------------------------------------------------------------

void Speaker::audioTaskEntry(void* param) {
    Speaker* self = reinterpret_cast<Speaker*>(param);
    if (self) self->audioTask();
}



void Speaker::audioTask() {
    const TickType_t sleepTicks = pdMS_TO_TICKS(1); // short sleep to keep task cooperative

    while (1) {
        if (!SpeakerISRBuffer || objectWritePtr == objectReadPtr) {
            vTaskDelay(sleepTicks * 10);
            continue;
        }

        unsigned long currentTime = millis();

        // Take semaphore (non-blocking)
        if (xSemaphoreTake(speakerSemaphore, 0) == pdTRUE) {

            // Check if code is slow
            if (currentTime > expectedTimeOfRead) {
                Serial.printf("Your code is slow expectedTimeOfRead %d, currentTime %d\n",
                              expectedTimeOfRead, currentTime);

                objectISRBufferWritePtr = (SpeakerISRReadPtr + 5) % MAX_SPEAKER_ISR_BUFFER_SIZE;
            }

            int samplesWritten = 0;
            double readPtrFloat = (double)objectReadPtr;
            double step = objectSampleRate / (double)MAX_OUTPUT_SAMPLE_RATE;

            while ((int)readPtrFloat != objectWritePtr ) {
                int idx = (int)readPtrFloat % objectBufferSize;
                int8_t s = objectBuffer[idx];

                // convert -127..127 -> 0..255 and clamp
                int v = s+ (int)SpeakerISRBuffer[objectISRBufferWritePtr];
                v = constrain(v, 0, 255);

                // write safely to ISR buffer
                SpeakerISRBuffer[objectISRBufferWritePtr] = (uint8_t)v;
                objectISRBufferWritePtr = (objectISRBufferWritePtr + 1) % MAX_SPEAKER_ISR_BUFFER_SIZE;

                samplesWritten++;
                if (objectISRBufferWritePtr == SpeakerISRReadPtr) break;

                readPtrFloat += step; // fractional increment based on sample rate
            }

            objectReadPtr = ((int)readPtrFloat) % objectBufferSize;

            // Release semaphore
            xSemaphoreGive(speakerSemaphore);

            // Update expected time
            expectedTimeOfRead = max((unsigned long)millis(), expectedTimeOfRead) +
                                 (samplesWritten * 1000) / MAX_OUTPUT_SAMPLE_RATE;
        }

        vTaskDelay(sleepTicks * 10);
    }
}


// -----------------------------------------------------------------------------
// ISR and global control
// -----------------------------------------------------------------------------

void IRAM_ATTR speakerISR() {
    // This runs at MAX_OUTPUT_SAMPLE_RATE; very lightweight: pop one byte and output
    // ISR must be as small as possible.
    portENTER_CRITICAL_ISR(&isrMux);
    if (SpeakerISRBuffer) {
        uint8_t out = SpeakerISRBuffer[SpeakerISRReadPtr];
        SpeakerISRBuffer[SpeakerISRReadPtr]=127;
        SpeakerISRReadPtr = (SpeakerISRReadPtr + 1) % MAX_SPEAKER_ISR_BUFFER_SIZE;
        portEXIT_CRITICAL_ISR(&isrMux);
        // write to DAC (non-locking)
        dac_output_voltage(SpeakerDACChannel, out);
    } else {
        portEXIT_CRITICAL_ISR(&isrMux);
    }
}

void startSpeakerISR() {

    // Allocate ISR buffer if not already done
    portENTER_CRITICAL(&isrMux);
    if (SpeakerISRBuffer == nullptr) {
        SpeakerISRBuffer = (uint8_t*)malloc(MAX_SPEAKER_ISR_BUFFER_SIZE);
        if (SpeakerISRBuffer) {
            memset(SpeakerISRBuffer, 128, MAX_SPEAKER_ISR_BUFFER_SIZE); // silence = mid 128
            SpeakerISRReadPtr = 0;
        }
    }
    portEXIT_CRITICAL(&isrMux);

    if (speakerSemaphore == nullptr) {
        speakerSemaphore = xSemaphoreCreateBinary();
        xSemaphoreGive(speakerSemaphore); // initially available
    }

    // Enable DAC
    dac_output_enable(SpeakerDACChannel);

    // Configure hardware timer if not already done
    if (speakerTimer == nullptr) {
        speakerTimer = timerBegin(1000000);//timerSpeed 1MHz
        timerAttachInterrupt(speakerTimer, &speakerISR);
        timerAlarm(speakerTimer,1000000/ MAX_OUTPUT_SAMPLE_RATE, true,0);//according to sample_rate 125microsecond 
    }
}


void stopSpeakerISR() {
    // disable timer
    if (speakerTimer) {
        timerAlarm(speakerTimer, 0, false, 0);  // disable alarm (or set to zero)
        timerDetachInterrupt(speakerTimer);
        timerEnd(speakerTimer);
        speakerTimer = nullptr;
    }

    // disable DAC
    dac_output_disable(SpeakerDACChannel);

    portENTER_CRITICAL(&isrMux);
    if (SpeakerISRBuffer) {
        free(SpeakerISRBuffer);
        SpeakerISRBuffer = nullptr;
        SpeakerISRReadPtr = 0;
    }
    portEXIT_CRITICAL(&isrMux);

    if (speakerSemaphore != nullptr) {
        vSemaphoreDelete(speakerSemaphore);
        speakerSemaphore = nullptr;
    }
}

#endif // SPEAKER_H
