#pragma once
#include <Arduino.h>
#include <WiFiClientSecure.h>
#include "Speaker.h"
#include "esp_heap_caps.h"
#include <ArduinoJson.h>

class TTS {
public:
    TTS(const char* apiKey)
        : apiKey(apiKey), host("api.deepgram.com"), port(443) {}

    void begin(const char* host = "api.deepgram.com", int port = 443) {
        this->host = host;
        this->port = port;
    }

    // Non-blocking speak
    bool speak(const char* text) {
        if (playing) return false;
        interrupted = false;
        // textToTransmit=text;
        // Serial.printf("Text to transmit %s\n",text);
        // Create speaker here instead of constructor
        speaker = new Speaker(8000,8192*6 );

        if (!connectServer()) {
            delete speaker;
            speaker = nullptr;
            return false;
        }

        sendRequest(text);

        // Serial.printf("received text is %s %s %d,\n",body,text ,strlen(body));
        while (client.connected() || client.available()) {
            String line = readUntilByte('\n');
            line.trim();
            if (line.length() == 0) break;
        }
        
        playing = true;
        xTaskCreatePinnedToCore(
            [](void* param) {
                TTS* self = (TTS*)param;
                self->prevX=0;
                self->streamAudio();
                
                if (self->speaker) {
                    while (self->speaker->isPlaying()&&!self->interrupted) {
                        delay(10);
                    }
                    delete self->speaker;
                    self->speaker = nullptr;
                }
                self->playing = false;
                vTaskDelete(NULL);
            },
            "TTS_Stream_Task",
            8192,
            this,
            1,
            NULL,
            0
        );

        return true;
    }

    bool isPlaying() { return playing; }

    void interrupt() { interrupted = true; }

private:
    float prevX=0;
    bool playing = false;
    bool interrupted = false;
    const char* apiKey;
    const char* host;
    char* textToTransmit;
    int port;
    WiFiClientSecure client;
    Speaker* speaker = nullptr;
    static const int NET_BUFFER_SIZE = 16000;
    uint8_t netBuf[NET_BUFFER_SIZE];

    bool connectServer() {
        client.setInsecure();
        return client.connect(host, port);
    }

    void sendRequest(const char*text) {
        String path = "/v1/speak?model=aura-2-apollo-en&encoding=mulaw&sample_rate=8000&container=none";
        JsonDocument doc;  // adjust 512 if text is longer

        // Step 2: Add text
        doc["text"] = text;

        // Step 3: Serialize to char array
        char body[1024];
        size_t n = serializeJson(doc, body, sizeof(body));

        client.print(String("POST ") + path + " HTTP/1.1\r\n");
        client.print(String("Host: ") + host + "\r\n");
        client.print(String("Authorization: Token ") + apiKey + "\r\n");
        client.print("Content-Type: application/json\r\n");
        client.print(String("Content-Length: ") + strlen(body) + "\r\n");
        client.print("Connection: close\r\n\r\n");
        // client.print(body + "\r\n");
        client.write((uint8_t*)body,n);
        
    }

    void streamAudio() {
        while ((client.connected() || client.available()) && !interrupted) {
            String line = readUntilByte('\n');
            line.trim();
            int chunkSize = (int)strtol(line.c_str(), NULL, 16);
            int remaining = chunkSize;
            // Serial.printf("chunksize %d line %s\n",chunkSize,line.c_str());
            while (remaining > 0 && !interrupted) {
                int toRead = min(remaining, NET_BUFFER_SIZE);
                int bytesRead = client.read(netBuf, toRead);
                if (bytesRead > 0) {
                    mulawToLinear8(netBuf, bytesRead);
                    int written=0;
                    while(written<bytesRead&& !interrupted){
                        written+=speaker->feed(((int8_t*)netBuf+written),bytesRead-written);
                        delay(10);
                    }
                    remaining -= bytesRead;
                } else delay(1);
            }
            readUntilByte('\n');
        }
        client.stop();
    }

    inline int16_t mulawDecode16bit(uint8_t u_val) {
        u_val = ~u_val; // complement
        int16_t t = ((u_val & 0x0F) << 3) + 0x84;
        t <<= ((u_val & 0x70) >> 4); // shift by segment
        t -= 0x84; // remove bias
        return (u_val & 0x80) ? -t : t; // apply sign
    }

    float preEmphasis(float x) {
        static float prevX=0;
        float alpha = 0.80;   // 0.93 - 0.97 typical range
        float y = x - alpha * prevX;
        prevX = x;
        return y;
    }
    void mulawToLinear8(uint8_t *mulawSamples, int count) {
        for (int i = 0; i < count; ++i) {
            int16_t sample = (preEmphasis(mulawDecode16bit(mulawSamples[i]))*1.75f /256);//it was working fine at 1.50 reduce it if you see any clipping

            if (sample > 127 || sample < -127)
                Serial.println("clipping...");

            if (sample > 127) sample = 127;
            else if (sample < -127) sample = -127;

            mulawSamples[i] = (uint8_t)sample;
        }
    }


    String readUntilByte(char delimiter) {
        String result;
        int c;
        while ((client.connected()||client.available())&&!interrupted) {
            c = client.read();
            if (c == -1) { delay(1); continue; }
            if ((char)c == delimiter) break;
            result += (char)c;
        }
        return result;
    }
};
