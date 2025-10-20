#include <WebSocketsClient.h>
#include <ArduinoJson.h>
#include "AudioRecorder.h"
#include "incbin.h"
INCBIN(rootCA, "rootCA.pem");

class STT {
public:
    enum ESPState {
        IDLE,
        AUDIO_TRANSMITTING
    };

    STT(const char* ws_host,
        int ws_port,
        const char* ws_path,
        const char* api_key)
        : host(ws_host), port(ws_port), path(ws_path), apiKey(api_key),
          state(IDLE), lastPingTime(0), webSocket(nullptr), recorder(nullptr),
          bufferingCallback(nullptr), onTimeoutCallback(nullptr)
    {}

    ~STT() {
        end(); // safely cleanup if not already done
    }

    // =================== Configuration ===================
    void setOnBuffering(void (*callback)()) {
        bufferingCallback = callback;
        if (recorder) recorder->setOnOverflow(callback); // safe check
    }
    
    bool isTransmitting(){return state==AUDIO_TRANSMITTING;}

    void setOnTimeout(void (*callback)(), unsigned long timeoutMilliseconds = 5000) {
        onTimeoutCallback = callback;
        timeoutMs = timeoutMilliseconds;
    }

    // =================== Start ===================
    void begin() {
        if (!webSocket) webSocket = new WebSocketsClient();
        if (!recorder) recorder = new AudioRecorder();

        webSocket->beginSslWithBundle(host, port, path, grootCAData, grootCASize, "");
        webSocket->setExtraHeaders(("Authorization: Token " + String(apiKey)).c_str());
        webSocket->onEvent([this](WStype_t type, uint8_t* payload, size_t length) {
            this->onWebSocketEvent(type, payload, length);
        });

        if (recorder && bufferingCallback) recorder->setOnOverflow(bufferingCallback);

        state = IDLE;
        lastTranscriptTime = millis();
    }

    // =================== Main loop ===================
    void loop() {
        if (webSocket) webSocket->loop();

        if (state == AUDIO_TRANSMITTING && recorder && recorder->isReady()) {
            webSocket->sendBIN(recorder->getBufferPtr(), recorder->getBufferSize());
            recorder->releaseBuffer();
        }

        // Timeout check
        if (state == AUDIO_TRANSMITTING && millis() - lastTranscriptTime > timeoutMs &&transcript.length()) {
            if (onTimeoutCallback) onTimeoutCallback();
            lastTranscriptTime = millis();
        }

        // Keep-alive ping
        if (millis() - lastPingTime > 5000) {
            lastPingTime = millis();
            if (state == AUDIO_TRANSMITTING && webSocket) {
                const char* keepAliveMsg = "{\"type\":\"KeepAlive\"}";
                webSocket->sendTXT((uint8_t*)keepAliveMsg, strlen(keepAliveMsg));
            }
        }
    }

    // =================== Stop ===================
    void end() {
        if (state == AUDIO_TRANSMITTING && webSocket) {
            const char* closeMsg = "{\"type\":\"CloseStream\"}";
            webSocket->sendTXT((uint8_t*)closeMsg, strlen(closeMsg));
            delay(10);
        }

        if (recorder) {
            recorder->end();
            delete recorder;
            recorder = nullptr;
        }

        if (webSocket) {
            webSocket->disconnect();
            delete webSocket;
            webSocket = nullptr;
        }

        transcript = "";
        state = IDLE;
    }

    // =================== Accessors ===================
    String getTranscript() const { return transcript; }

private:
    const char* host;
    int port;
    const char* path;
    const char* apiKey;

    WebSocketsClient* webSocket;
    AudioRecorder* recorder;
    ESPState state;
    String transcript;
    int lastPingTime;
    unsigned long lastTranscriptTime = 0;
    unsigned long timeoutMs = 5000;

    void (*onTimeoutCallback)();
    void (*bufferingCallback)();

    // =================== Internal WebSocket handler ===================
    void onWebSocketEvent(WStype_t type, uint8_t* payload, size_t length) {
        switch (type) {
            case WStype_CONNECTED:
                Serial.println("[WSc] Connected ");
                state = AUDIO_TRANSMITTING;
                lastTranscriptTime = millis();
                lastPingTime = millis();
                if (recorder) recorder->begin();
                break;

            case WStype_DISCONNECTED:
                Serial.println("[WSc] Disconnected ");
                state = IDLE;
                if (recorder) recorder->end();
                if (bufferingCallback) bufferingCallback();
                break;

            case WStype_TEXT:
                handleJsonMessage(payload, length);
                break;

            default:
                Serial.println("default event happened");
                // handleJsonMessage(payload, length);
                break;
        }
    }

    // =================== JSON message parser ===================
    void handleJsonMessage(uint8_t* payload, size_t length) {
        if (!payload) return; // null-safety check
        JsonDocument doc;
        if (deserializeJson(doc, payload, length) == DeserializationError::Ok) {
            const char* type = doc["type"] | "unknown";
            if (strcmp(type, "Results") == 0) {
                const char* t = doc["channel"]["alternatives"][0]["transcript"] | "";
                bool isFinal = doc["is_final"] | false;
                if (strlen(t) > 0) {
                    if (isFinal) transcript += " " + String(t);
                    lastTranscriptTime = millis();
                }
            }
        }
    }
};
