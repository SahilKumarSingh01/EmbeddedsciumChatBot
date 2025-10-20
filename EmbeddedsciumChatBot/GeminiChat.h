#include <Arduino.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

class GeminiChat {
private:
    String systemInstruction;
    String contentsJson; // store chat history
    int maxHistory;
    String apiKey;
    String lastResult;

    // Internal: append a message to history
    void appendMessage(const String &role, const String &msg) {
        JsonDocument doc;
        deserializeJson(doc, contentsJson);
        JsonArray arr;
        if (doc.is<JsonArray>()) arr = doc.as<JsonArray>();
        else arr = doc.to<JsonArray>();

        JsonObject newMsg = arr.createNestedObject();
        newMsg["role"] = role;
        JsonArray parts = newMsg.createNestedArray("parts");
        JsonObject part = parts.createNestedObject();
        part["text"] = msg;

        while (arr.size() > maxHistory) arr.remove(0);

        String out;
        serializeJson(arr, out);
        contentsJson = out;
    }

    // Internal: build JSON payload
    String getPayload(const String &userMsg) {
        appendMessage("user", userMsg); // add user message first

        String payload = "{";
        payload += "\"system_instruction\":" + systemInstruction + ",";
        payload += "\"contents\":" + contentsJson + ",";
        payload += "\"generationConfig\":{\"thinkingConfig\":{\"thinkingBudget\":0}}";
        payload += "}";

        return payload;
    }

public:
    // ---- Constructor ----
    GeminiChat(const String &systemCmd, const String &key, int maxChats = 50)
        : systemInstruction("{\"parts\":[{\"text\":\"" + systemCmd + "\"}]}"),
          maxHistory(maxChats), apiKey(key) {
        contentsJson = "[]";
    }

    // ---- Public: send user message and get assistant response ----
    const char* queryGeminiDirect(const String &userMsg) {
        String payload = getPayload(userMsg);

        HTTPClient https;
        String endpoint = "https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent?key=" + apiKey;

        if (!https.begin(endpoint)) {
            return ""; // silently fail on connection error
        }

        https.addHeader("Content-Type", "application/json");
        int httpCode = https.POST(payload);

        String response = "";
        if (httpCode == HTTP_CODE_OK) {
            response = https.getString();
        }  else {
            Serial.printf("[Gemini] POST failed, error: %s\n", https.errorToString(httpCode).c_str());
            response = https.getString();
            Serial.println(response);
        }

        https.end();

        // Parse Gemini response
        StaticJsonDocument<2048> doc;
        DeserializationError err = deserializeJson(doc, response);
        if (err) {
            Serial.println("[Gemini] Failed to parse JSON");
            return "";
        }

        const char* t = doc["candidates"][0]["content"]["parts"][0]["text"];
        lastResult=String(t);
        appendMessage("model", lastResult); // add assistant response internally
        return lastResult.c_str();
    }
};


