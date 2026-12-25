#pragma once

#include <ArduinoJson.h>

inline constexpr const char *secretSettings[] = {"password", "mqtt_pass", "otaPass", "webPass"};

// Settings that must never leave the device: not over HTTP, not in the serial log.
inline bool isSecretSetting(const char *key) {
    for (const char *secret : secretSettings) {
        if (strcmp(key, secret) == 0) return true;
    }
    return false;
}

// Replaces every secret in the document, for a copy that is sent or logged.
inline void maskSecrets(JsonDocument &doc, const char *mask) {
    for (JsonPair kv : doc.as<JsonObject>()) {
        if (isSecretSetting(kv.key().c_str())) kv.value().set(mask);
    }
}

// Which secrets have a value, so the settings page can say so without seeing them.
inline void addSecretStatus(JsonDocument &doc) {
    for (const char *secret : secretSettings) {
        doc["secretsSaved"][secret] = ! doc[secret].as<String>().isEmpty();
    }
}

// The settings page never receives the stored secrets, so it sends an empty string for
// one the user didn't retype: drop those, keeping the stored value. null clears a secret.
inline void resolveSubmittedSecrets(JsonDocument &doc) {
    for (const char *secret : secretSettings) {
        bool keep = false, clear = false;
        for (JsonPair kv : doc.as<JsonObject>()) {
            if (strcmp(kv.key().c_str(), secret) != 0) continue;
            clear = kv.value().isNull();
            keep = ! clear && kv.value().as<String>().isEmpty();
        }
        if (keep) doc.remove(secret);
        if (clear) doc[secret] = "";
    }
}
