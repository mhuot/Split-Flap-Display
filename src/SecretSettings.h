#pragma once

#include <ArduinoJson.h>

// Settings that must never leave the device: not over HTTP, not in the serial log.
inline bool isSecretSetting(const char *key) {
    for (const char *secret : {"password", "mqtt_pass", "otaPass"}) {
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

// The settings page never receives the stored secrets, so it sends an empty string for
// one the user didn't retype: drop those, keeping the stored value. null clears a secret.
inline void resolveSubmittedSecrets(JsonDocument &doc) {
    for (const char *secret : {"password", "mqtt_pass", "otaPass"}) {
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
