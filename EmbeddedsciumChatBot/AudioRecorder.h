#include <Arduino.h>
#include "driver/adc.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
portMUX_TYPE s_mux=portMUX_INITIALIZER_UNLOCKED;
const int s_buffer_size=256;
uint16_t s_buffer[s_buffer_size];
adc1_channel_t GlobalChannelForISR=ADC1_CHANNEL_4;
static volatile int s_writeIndex=0,s_readIndex=0;

void IRAM_ATTR timerISR() {
    portENTER_CRITICAL_ISR(&s_mux);
    int nextWrite = (s_writeIndex + 1) % s_buffer_size;
    if(nextWrite != s_readIndex) {
        s_buffer[s_writeIndex] = adc1_get_raw(GlobalChannelForISR); // note: use ADC1 directly
        s_writeIndex = nextWrite;
    }
    portEXIT_CRITICAL_ISR(&s_mux);
}
// Read function: lock-free, convert to signed
int readISRBuffer(int16_t *outBuffer, int maxSamples) {
    int count = 0;
    while (s_readIndex != s_writeIndex && count < maxSamples) {
        outBuffer[count++] = (int16_t)s_buffer[s_readIndex] - 2048;
        s_readIndex = (s_readIndex + 1) % s_buffer_size;
    }
    return count;           // number of samples read
}

class AudioRecorder {
private:
    // ================= Static shared resources =================
    static hw_timer_t* s_timer;
    static TaskHandle_t s_taskHandle;  // 512-sample internal buffer
    static AudioRecorder*isrOwner;
    // ================= Instance-specific =================
    uint32_t sampleRate;
    uint8_t* bufferA,* bufferB;
    size_t bufferASize,bufferBSize;
    volatile int sizeA, sizeB,readyFlag;
    float prevX;
    portMUX_TYPE m_mutex = portMUX_INITIALIZER_UNLOCKED;
    void (*onOverflowCallback)();

public:
    AudioRecorder(int sample_rate=8000,size_t bufferSize=8*1024)
        : sampleRate(sample_rate), bufferA(nullptr), bufferB(nullptr),
          bufferASize(bufferSize), bufferBSize(bufferSize*2), sizeA(0), sizeB(0),
          readyFlag(0), onOverflowCallback(nullptr) {
          }

    ~AudioRecorder() { end(); }
    bool claimISROwner() {
        bool claimed = false;
        portENTER_CRITICAL(&m_mutex);
        if(isrOwner == nullptr) {
            isrOwner = this;
            claimed = true;
        }
        portEXIT_CRITICAL(&m_mutex);
        return claimed;
    }

    void releaseISROwner() {
        portENTER_CRITICAL(&m_mutex);
        if(isrOwner == this) {
            isrOwner = nullptr;
        }
        portEXIT_CRITICAL(&m_mutex);
    }
    bool isReady() {
        bool ready;
        portENTER_CRITICAL(&m_mutex);
        ready = (readyFlag != 0);
        portEXIT_CRITICAL(&m_mutex);
        return ready;
    }

    void releaseBuffer() {
        portENTER_CRITICAL(&m_mutex);
        readyFlag = 0;
        sizeA = 0; // reset sizeA too to avoid stale data
        portEXIT_CRITICAL(&m_mutex);
    }

    size_t getBufferSize(){return sizeA;}
    const uint8_t*getBufferPtr(){return bufferA;}
    uint32_t getSampleRate() { return sampleRate; }

    void setOnOverflow(void (*callback)()) { onOverflowCallback = callback; }

    bool begin() {
        if(!claimISROwner()) {
            Serial.println("Error: AudioRecorder already in use!");
            return false;
        }
        // Allocate buffers if not already allocated
        if(!bufferA) {
            bufferA = (uint8_t*)malloc(bufferASize);
            if(!bufferA) {
                Serial.println("Error: Failed to allocate bufferA!");
                return false;
            }
        }
        if(!bufferB) {
            bufferB = (uint8_t*)malloc(bufferBSize);
            if(!bufferB) {
                Serial.println("Error: Failed to allocate bufferB!");
                free(bufferA);
                bufferA = nullptr;
                return false;
            }
        }

        // ADC config
        adc1_config_width(ADC_WIDTH_BIT_12);
        adc1_config_channel_atten(GlobalChannelForISR, ADC_ATTEN_DB_11);

        // Timer setup
        s_timer = timerBegin(1000000);
        timerAttachInterrupt(s_timer, &timerISR);
        timerAlarm(s_timer, 1000000 / sampleRate, true,0);
        // Task setup
        xTaskCreatePinnedToCore(AudioRecorder::audioTask, "AudioTask", 4096, this, 1, &s_taskHandle, 0);
        prevX=0;
        return true;
    }

    void end() {

        if(s_timer) {
            // timerAlarmDisable(s_timer);
            timerAlarm(s_timer, 0, false, 0);  // disable alarm (or set to zero)
            timerDetachInterrupt(s_timer);
            timerEnd(s_timer);
            s_timer = nullptr;
        }
        if(s_taskHandle) {
            vTaskDelete(s_taskHandle);
            s_taskHandle = nullptr;
        }

        if(bufferA) { free(bufferA); bufferA = nullptr; }
        if(bufferB) { free(bufferB); bufferB = nullptr; }

        releaseISROwner();

    }


private:
    // ================= Static ISRs =================

    // For ESP32 / C++ (runs per sample)
    float preEmphasis(float x) {
        float alpha = 0.97;   // 0.93 - 0.97 typical range
        float y = x - alpha * prevX;
        prevX = x;
        return y;
    }
        // µ-law encoding constants
    const int BIAS = 0x84;
    const int CLIP = 32635;
    const int GAIN=200;

    uint8_t linearToMuLawSample(int16_t sample) {
        int sign, exponent, mantissa;
        uint8_t muLawByte;

        sign = (sample >> 8) & 0x80;
        if (sign != 0) sample = -sample;
        if (sample > CLIP) sample = CLIP;
        sample += BIAS;

        exponent = 7;
        for (int expMask = 0x4000; (sample & expMask) == 0 && exponent > 0; exponent--, expMask >>= 1);
        mantissa = (sample >> ((exponent == 0) ? 4 : (exponent + 3))) & 0x0F;
        muLawByte = ~(sign | (exponent << 4) | mantissa);

        return muLawByte;
    }

    int16_t processSample(int16_t raw) {
        float pe =preEmphasis(raw);
        int32_t amplified = (int32_t)(pe * GAIN);
        int16_t clipped = (int16_t)max((int32_t)-32768, min((int32_t)32767, amplified));
        return linearToMuLawSample(clipped);
    }
    

    static void audioTask(void* pvParams) {
        AudioRecorder* rec = (AudioRecorder*)pvParams;
        while(true) {
            
            rec->processAudio();
            
            vTaskDelay(10);
        }
    }

    void processAudio() {
        portENTER_CRITICAL(&m_mutex);
        int16_t samples[s_buffer_size];
        int sampleCount = readISRBuffer(samples, s_buffer_size);
        

        if (readyFlag == 0 && sizeB > 0) {
            size_t copySize = (sizeB <= bufferASize) ? sizeB : bufferASize;
            memcpy(bufferA, bufferB, copySize);
            sizeA = copySize;
            sizeB -= copySize;
            if (sizeB > 0)
                memmove(bufferB, bufferB + copySize, sizeB);
        }

        for(int i=0;i<sampleCount;i++) {
            uint8_t processedSample = processSample(samples[i]);
            if (sizeA < bufferASize) 
                bufferA[sizeA++] = processedSample;
            else if (sizeB < bufferBSize)
                bufferB[sizeB++] = processedSample;
            else{ 
                Serial.printf("sampleCount=%d, sizeA=%d, sizeB=%d\n", sampleCount, sizeA, sizeB);
                if(onOverflowCallback)
                    onOverflowCallback();
                break;
            }
        }

        if (readyFlag == 0 && sizeA == bufferASize)
            readyFlag=1;
        portEXIT_CRITICAL(&m_mutex);
    }
};

// ================= Static member definitions =================
hw_timer_t* AudioRecorder::s_timer = nullptr;
TaskHandle_t AudioRecorder::s_taskHandle = nullptr;
AudioRecorder* AudioRecorder::isrOwner =nullptr;