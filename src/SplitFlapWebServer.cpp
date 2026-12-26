#include "SplitFlapWebServer.h"

#include "BackgroundTick.h"
#include "SecretSettings.h"

#include <ArduinoJson.h>
#include <AsyncJson.h>

#define AP_SSID "Split Flap Display"

#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif

#ifndef WIFI_PASS
#define WIFI_PASS ""
#endif

SplitFlapWebServer::SplitFlapWebServer(JsonSettings &settings)
    : settings(settings), server(80), multiWordDelay(1000), rebootRequired(false), attemptReconnect(false),
      multiWordCurrentIndex(0), numMultiWords(0), wifiCheckInterval(1000), connectionMode(0), checkDateInterval(250),
      centering(1), accuracyCharIndex(0), accuracyDelay(5000), accuracyStepSize(1), lastAccuracyStepTime(0) {
    lastSwitchMultiTime = millis();
}

void SplitFlapWebServer::init() {
    if (! LittleFS.begin()) {
        Serial.println("An Error has occurred while mounting LittleFS");
        return;
    }

    setTimezone();
}

void SplitFlapWebServer::setTimezone() {
    const char *sntpServer = "pool.ntp.org";
    const char *defaultTz = "UTC0";
    String timezoneSetting = settings.getString("timezone");
    String posixTimezone = defaultTz;

    File file = LittleFS.open("/timezones.json", "r");
    if (! file) {
        Serial.println("Failed to open timezones.json; defaulting to UTC");
        configTzTime(defaultTz, sntpServer);
        return;
    }

    size_t size = file.size();
    std::unique_ptr<char[]> buffer(new char[size]);
    file.readBytes(buffer.get(), size);
    file.close();

    JsonDocument timezones;
    DeserializationError error = deserializeJson(timezones, buffer.get());

    if (error) {
        Serial.println("Failed to parse timezones.json: " + String(error.c_str()));
        configTzTime(defaultTz, sntpServer);
        return;
    }

    for (JsonPair kv : timezones.as<JsonObject>()) {
        String keyStr = kv.key().c_str();
        String valueStr = kv.value().as<String>();

        if (keyStr == timezoneSetting) {
            posixTimezone = valueStr;
            break;
        }
    }

    Serial.println("POSIX Timezone set to: " + posixTimezone);
    configTzTime(posixTimezone.c_str(), sntpServer);
}

// Totally didn't use AI to make these functions
//  Function to get current minute as a string
String SplitFlapWebServer::getCurrentMinute() {
    struct tm timeinfo;
    if (! getLocalTime(&timeinfo)) {
        return "";
    }
    char minuteStr[3];                           // Max "59" + null terminator
    sprintf(minuteStr, "%02d", timeinfo.tm_min); // Format as two-digit string
    return String(minuteStr);
}

// Function to get current hour as a string
String SplitFlapWebServer::getCurrentHour() {
    struct tm timeinfo;
    if (! getLocalTime(&timeinfo)) {
        return "";
    }
    char hourStr[3];                            // Max "59" + null terminator
    sprintf(hourStr, "%02d", timeinfo.tm_hour); // Format as two-digit string
    return String(hourStr);
}

// Function to get the first n characters of the day
String SplitFlapWebServer::getDayPrefix(int n) {
    struct tm timeinfo;
    if (! getLocalTime(&timeinfo)) {
        return "Err"; // Return error if time not available
    }

    // Get full weekday name
    char fullDay[10]; // Buffer for full day name
    strftime(fullDay, sizeof(fullDay), "%A", &timeinfo);

    // Extract first n characters
    char dayPrefix[n + 1];
    strncpy(dayPrefix, fullDay, n);
    dayPrefix[n] = '\0'; // Null-terminate the string

    return String(dayPrefix);
}

// Function to get the first n characters of the month
String SplitFlapWebServer::getMonthPrefix(int n) {
    struct tm timeinfo;
    if (! getLocalTime(&timeinfo)) {
        return "Err"; // Return error if time not available
    }

    // Get full month name
    char fullMonth[10]; // Buffer for full month name
    strftime(fullMonth, sizeof(fullMonth), "%B", &timeinfo);

    // Extract first n characters
    char monthPrefix[n + 1];
    strncpy(monthPrefix, fullMonth, n);
    monthPrefix[n] = '\0'; // Null-terminate the string

    return String(monthPrefix);
}

String SplitFlapWebServer::getCurrentDay() {
    struct tm timeinfo;
    if (! getLocalTime(&timeinfo)) {
        return "Err";                          // Return error if time is not available
    }

    char dayStr[3];                            // Buffer for the day number (max "31" + null terminator)
    sprintf(dayStr, "%02d", timeinfo.tm_mday); // Format as two-digit string

    return String(dayStr);
}

void SplitFlapWebServer::setMode(int targetMode) {
    settings.putInt("mode", targetMode);
}

int SplitFlapWebServer::getMode() {
    return settings.getInt("mode");
}

void SplitFlapWebServer::checkWiFi() {
    const bool connected = WiFi.status() == WL_CONNECTED;
    const unsigned long sinceRetry = millis() - lastWifiRetry;

    if (connectionMode == 1) {
        if (connected) {
            wifiLost = false;
            return;
        }
        // Each forced reconnect abandons the attempt in progress, so leave it time to finish.
        if (wifiLost && sinceRetry < 15000) return;
        Serial.println("Wi-Fi lost! Forcing reconnect...");
        wifiLost = true;
        lastWifiRetry = millis();
        WiFi.disconnect();
        WiFi.reconnect();
        return;
    }

    // Hotspot mode with a saved network: the network was not up in time at startup (after a
    // power cut the router often starts slower). Go back to it when it appears.
    if (! hasWiFiCredentials()) return;
    if (connected) {
        Serial.println("Saved Wi-Fi network is back, leaving hotspot mode");
        attemptReconnect = true;
    } else if (sinceRetry >= 60000 && WiFi.softAPgetStationNum() == 0) {
        // Searching interrupts the hotspot, so not while someone is using it.
        lastWifiRetry = millis();
        WiFi.reconnect();
    }
}

bool SplitFlapWebServer::hasWiFiCredentials() {
    return ! (String(WIFI_SSID).isEmpty() && settings.getString("ssid").isEmpty()) &&
        ! (String(WIFI_PASS).isEmpty() && settings.getString("password").isEmpty());
}

bool SplitFlapWebServer::loadWiFiCredentials() {
    // Allow WIFI_SSID and WIFI_PASS to be overridden by compile-time definitions
    String ssid = String(WIFI_SSID).isEmpty() ? settings.getString("ssid") : String(WIFI_SSID);
    String password = String(WIFI_PASS).isEmpty() ? settings.getString("password") : String(WIFI_PASS);

    if (ssid != "" && password != "") {
        Serial.println("Wi-Fi credentials loaded successfully.");
        Serial.print("Connecting to Network: ");
        Serial.println(ssid);
        WiFi.mode(WIFI_STA);
#ifdef WIFI_TX_POWER
        delay(100);
        WiFi.setTxPower((wifi_power_t) WIFI_TX_POWER);
#endif
        WiFi.begin(ssid.c_str(), password.c_str());
        return true; // Return true if credentials exist
    }
    return false;    // Return false if no credentials were found
}

void SplitFlapWebServer::checkRebootRequired() {
    if (rebootRequired) {
        Serial.println("Reboot required. Restarting...");
        delay(1000);
        ESP.restart();
    }
}

void SplitFlapWebServer::handleOta() {
    ArduinoOTA.handle();
}
void SplitFlapWebServer::enableOta() {
    // Skip OTA initialisation if no password is set
    if (settings.getString("otaPass") == "") {
        return;
    }

    ArduinoOTA.setHostname(settings.getString("mdns").c_str()); // otherwise mdns name gets overwritten with default
    ArduinoOTA.setPassword(settings.getString("otaPass").c_str());

    ArduinoOTA
        .onStart([]() {
        String type;
        if (ArduinoOTA.getCommand() == U_FLASH) {
            type = "sketch";
        } else {            // U_LITTLEFS
            type = "filesystem";
            LittleFS.end(); // Unmount the filesystem before update
        }
        Serial.println("Start updating " + type);
    })
        .onEnd([]() {
        Serial.println("\nEnd");
        LittleFS.begin(); // Remount filesystem
    })
        .onProgress([](unsigned int progress, unsigned int total) {
        Serial.printf("Progress: %u%%\r", (progress / (total / 100)));
    }).onError([](ota_error_t error) {
        Serial.printf("Error[%u]: ", error);
        LittleFS.begin(); // Remount filesystem
        if (error == OTA_AUTH_ERROR) {
            Serial.println("Auth Failed");
        } else if (error == OTA_BEGIN_ERROR) {
            Serial.println("Begin Failed");
        } else if (error == OTA_CONNECT_ERROR) {
            Serial.println("Connect Failed");
        } else if (error == OTA_RECEIVE_ERROR) {
            Serial.println("Receive Failed");
        } else if (error == OTA_END_ERROR) {
            Serial.println("End Failed");
        }
    });

    ArduinoOTA.begin();
    Serial.println("OTA Initialized");
}

bool SplitFlapWebServer::connectToWifi() {
    if (loadWiFiCredentials()) {
        unsigned long startAttemptTime = millis();
        const unsigned long timeout = 20000; // 20 seconds
        unsigned long lastPrintTime = startAttemptTime;

        while (WiFi.status() != WL_CONNECTED) {
            backgroundTick();
            if (millis() - startAttemptTime >= timeout) {
                Serial.println("_");
                Serial.println("Wi-Fi connection failed! Timeout reached.");
                return false; // Return false if unable to connect within the timeout
            }
            if ((millis() - lastPrintTime) > 1000) {
                Serial.print(".");
                lastPrintTime = millis();
            }
            yield();
        }

        // connected succesfully
        connectionMode = 1;
        wifiLost = false;
        WiFi.softAPdisconnect(); // Turns off SoftAP mode only after connected to
        // actual network
        WiFi.setAutoReconnect(true);
        WiFi.persistent(true); // Saves Wi-Fi settings to flash memory
        WiFi.setSleep(false);
        Serial.println("Connected to Wi-Fi!");
        Serial.println("IP Address: http://" + WiFi.localIP().toString());
        return true;
    }
    return false;
}

void SplitFlapWebServer::startAccessPoint() {
    connectionMode = 0;
    lastWifiRetry = millis();
    const char *apSSID = AP_SSID;
    WiFi.softAP(apSSID);
#ifdef WIFI_TX_POWER
    delay(100);
    WiFi.setTxPower((wifi_power_t) WIFI_TX_POWER);
#endif
    Serial.println("AP Mode Started!");
    Serial.println("Connect to: " + String(apSSID));
    Serial.println("AP IP Address: http://" + WiFi.softAPIP().toString());
}

// Changing settings needs the settings password, if one is set. The user name is "admin".
bool SplitFlapWebServer::allowSettingsChange(AsyncWebServerRequest *request) {
    const String password = settings.getString("webPass");
    if (password.isEmpty() || request->authenticate("admin", password.c_str())) return true;
    request->requestAuthentication();
    return false;
}

size_t SplitFlapWebServer::countModules() {
    size_t count = settings.getIntVector("wireAddresses").size();
#ifdef ENABLE_DUAL_I2C
    count += settings.getIntVector("wire1Addresses").size();
#endif
    return count;
}

bool SplitFlapWebServer::takeLinkMessageChanged() {
    const bool changed = linkChanged;
    linkChanged = false;
    return changed;
}

void SplitFlapWebServer::clearLinkMessage() {
    if (! linkActive) return;
    linkActive = false;
    linkChanged = false;
    writtenString = ""; // so the mode underneath draws itself again
}

// GET /show?text=DINNER&minutes=10&center=1, for bookmarks, NFC tags and QR codes
void SplitFlapWebServer::handleShowLink(AsyncWebServerRequest *request) {
    const unsigned long maxMinutes = 1440;

    const String text = request->hasParam("text") ? request->getParam("text")->value() : String("");
    if (text.length() == 0) {
        return request->send(400, "text/plain", "Add the message to the link, for example /show?text=HELLO");
    }

    const size_t modules = countModules();
    if (text.length() > modules) {
        return request->send(
            400, "text/plain", "Message is too long: this display has " + String((int) modules) + " characters"
        );
    }

    unsigned long minutes = 0;
    if (request->hasParam("minutes")) {
        const String value = request->getParam("minutes")->value();
        bool valid = value.length() > 0 && value.length() <= 4;
        for (size_t i = 0; valid && i < value.length(); i++) {
            valid = value[i] >= '0' && value[i] <= '9';
            minutes = minutes * 10 + (value[i] - '0');
        }
        if (! valid || minutes < 1 || minutes > maxMinutes) {
            return request->send(400, "text/plain", "minutes must be a whole number from 1 to 1440");
        }
    }

    linkActive = false; // the display loop must not read a half-updated message
    linkMessage = text;
    linkCentering = ! request->hasParam("center") || request->getParam("center")->value() != "0";
    linkDuration = minutes * 60000UL;
    linkStartTime = millis();
    linkChanged = true;
    linkActive = true;

    request->send(200, "text/plain", "Message sent to the display");
}

void fourOhFour(AsyncWebServerRequest *request) {
    Serial.println("Request: " + request->url());
    Serial.println("Method: " + String(request->methodToString()));
    request->send(404);
}

void SplitFlapWebServer::endMDNS() {
    MDNS.end();
    Serial.println("mDNS responder stopped");
}

void SplitFlapWebServer::startMDNS() {
    if (! MDNS.begin(settings.getString("mdns").c_str())) {
        // Carry on: the display still works, and its web page is reachable by IP address.
        Serial.println("Error setting up MDNS responder!");
        return;
    }

    Serial.println("mDNS: http://" + settings.getString("mdns") + ".local");
}

void SplitFlapWebServer::startWebServer() {
    server.on("/", HTTP_GET, [this](AsyncWebServerRequest *request) { request->redirect("/index.html"); });

    File root = LittleFS.open("/");
    if (! root || ! root.isDirectory()) {
        Serial.println("Failed to open directory or not a directory");
        return;
    }

    File file = root.openNextFile();
    while (file) {
        if (String(file.name()).endsWith(".gz")) {
            const char *filename = file.name();
            String tempFilename = (String("/") + String(filename));
            tempFilename.replace(".gz", "");
            filename = tempFilename.c_str();

            server.serveStatic(filename, LittleFS, filename, "max-age=600");
        }
        file = root.openNextFile();
    }

    server.on("/settings", HTTP_GET, [this](AsyncWebServerRequest *request) {
        JsonDocument visible = settings.toJson();
        addSecretStatus(visible);
        maskSecrets(visible, "");
        request->send(200, "application/json", visible.as<String>());
    });

    server.on("/version", HTTP_GET, [](AsyncWebServerRequest *request) {
        JsonDocument response;
        response["version"] = FIRMWARE_VERSION;
        String output;
        serializeJson(response, output);
        request->send(200, "application/json", output);
    });

    server.on("/show", HTTP_GET, [this](AsyncWebServerRequest *request) { handleShowLink(request); });

    server.on("/settings/reset", HTTP_POST, [this](AsyncWebServerRequest *request) {
        if (! allowSettingsChange(request)) return;
        settings.reset();

        JsonDocument response;
        response["message"] = "Settings reset successfully! Reconnect to the " + String(AP_SSID) + " network";
        response["persistent"] = true;

        request->send(200, "application/json", response.as<String>());

        this->attemptReconnect = true;
    });

    server.addHandler(
        new AsyncCallbackJsonWebHandler("/settings", [this](AsyncWebServerRequest *request, JsonVariant &body) {
        if (request->method() != HTTP_POST) {
            return request->send(405, "application/json", "{\"error\":\"Method Not Allowed\"}");
        }

        JsonDocument json;
        json.set(body);

        // The control page switches modes with {"mode": n}; like sending text, that stays open
        const bool modeOnly = json.size() == 1 && ! json["mode"].isNull();
        if (! modeOnly && ! allowSettingsChange(request)) return;

        Serial.println("Received settings update request");
        JsonDocument logged = json;
        maskSecrets(logged, "***");
        Serial.println(logged.as<String>());

        resolveSubmittedSecrets(json);

        bool rebootRequired = false;
        bool reconnect = false;
        JsonDocument response;
        response["message"] = "Settings saved successfully!";

        // The page sends edited number fields as text, so compare by value, not by JSON type
        const JsonDocument stored = settings.toJson();
        auto numberChanged = [&json, &stored](const char *key) {
            return ! json[key].isNull() && json[key].as<float>() != stored[key].as<float>();
        };

        // TODO Refactor this it's gross
        if ((json["ssid"].is<String>() && json["ssid"].as<String>() != settings.getString("ssid")) ||
            (json["password"].is<String>() && json["password"].as<String>() != settings.getString("password"))) {
            reconnect = true;
            response["message"] = "Settings updated successfully, Network " "settings have changed, reconnect to the " +
                json["ssid"].as<String>() + " network";
        }

        if (json["otaPass"].is<String>() && json["otaPass"].as<String>() != settings.getString("otaPass")) {
            rebootRequired = true;
            response["message"] = "Settings updated successfully, OTA Password has changed. Rebooting...";
        }

        if ((json["wireAddresses"].is<String>() &&
             json["wireAddresses"].as<String>() != settings.getString("wireAddresses")) ||
            (json["wireOffsets"].is<String>() &&
             json["wireOffsets"].as<String>() != settings.getString("wireOffsets")) ||
            (json["wire1Addresses"].is<String>() &&
             json["wire1Addresses"].as<String>() != settings.getString("wire1Addresses")) ||
            (json["wire1Offsets"].is<String>() &&
             json["wire1Offsets"].as<String>() != settings.getString("wire1Offsets")) ||
            numberChanged("sdaPin") || numberChanged("sclPin") || numberChanged("sda2Pin") ||
            numberChanged("scl2Pin") || numberChanged("magnetPosition") || numberChanged("displayOffset") ||
            numberChanged("charset") || numberChanged("stepsPerRot") || numberChanged("maxVel")) {
            rebootRequired = true;
            response["message"] = "Hardware settings changed. Rebooting to apply...";
        }

        if (json["mdns"].is<String>() && json["mdns"].as<String>() != settings.getString("mdns")) {
            reconnect = true;
            response["message"] =
                "Settings updated successfully, mDNS name has changed, " "automatically redirecting to http://" +
                json["mdns"].as<String>() + ".local...";
            response["redirect"] = "http://" + json["mdns"].as<String>() + ".local/settings.html";
        }

        if ((json["mqtt_server"].is<String>() &&
             json["mqtt_server"].as<String>() != settings.getString("mqtt_server")) ||
            numberChanged("mqtt_port") ||
            (json["mqtt_user"].is<String>() && json["mqtt_user"].as<String>() != settings.getString("mqtt_user")) ||
            (json["mqtt_pass"].is<String>() && json["mqtt_pass"].as<String>() != settings.getString("mqtt_pass"))) {
            response["message"] = "Mqtt settings have changed, reconnecting...";
            reconnect = true;
        }

        // Never hand the saved MQTT password to a different server: it has to be entered again
        const bool brokerChanged = (json["mqtt_server"].is<String>() &&
                                    json["mqtt_server"].as<String>() != settings.getString("mqtt_server")) ||
            numberChanged("mqtt_port");
        if (brokerChanged && json["mqtt_pass"].isNull() && ! settings.getString("mqtt_pass").isEmpty()) {
            json["mqtt_pass"] = "";
            response["message"] = "MQTT server changed: enter the MQTT password again";
        }

        if (! settings.fromJson(json)) {
            response["message"] = settings.getLastValidationError();
            response["type"] = "error";
            response["errors"]["key"] = settings.getLastValidationKey();
            response["errors"]["message"] = settings.getLastValidationError();
            return request->send(400, "application/json", response.as<String>());
        }

        if (modeOnly) clearLinkMessage(); // choosing a mode replaces a message sent by link

        response["type"] = "success";
        response["persistent"] = reconnect;

        request->send(200, "application/json", response.as<String>());

        this->rebootRequired = rebootRequired;
        this->attemptReconnect = reconnect;
    })
    );

    server.addHandler(
        new AsyncCallbackJsonWebHandler("/text", [this](AsyncWebServerRequest *request, JsonVariant &json) {
        if (request->method() != HTTP_POST) {
            return request->send(405, "application/json", "{\"error\":\"Method Not Allowed\"}");
        }

        Serial.println("Received text update request");
        Serial.println(json.as<String>());

        JsonDocument response;

        if (! json["mode"].is<String>()) {
            response["message"] = "Invalid mode";
            response["type"] = "error";
            return request->send(400, "application/json", response.as<String>());
        }

        String mode = json["mode"].as<String>();
        centering = json["center"].is<bool>() ? (json["center"].as<bool>() ? 1 : 0) : 0;

        auto buildCsv = [this](JsonArray arr) -> String {
            String csv = "";
            for (JsonVariant v : arr) {
                csv += decodeURIComponent(v.as<String>()) + ",";
            }
            if (csv.length() > 0) csv.remove(csv.length() - 1);
            return csv;
        };

        if (mode == "single") {
            if (! json["words"].is<JsonArray>()) {
                response["message"] = "Invalid words array";
                response["type"] = "error";
                return request->send(400, "application/json", response.as<String>());
            }
            this->setInputString(decodeURIComponent(json["words"][0].as<String>()));
            this->setMode(0);
            this->writtenString = "";

        } else if (mode == "multiple") {
            if (! json["words"].is<JsonArray>()) {
                response["message"] = "Invalid words array";
                response["type"] = "error";
                return request->send(400, "application/json", response.as<String>());
            }
            float delay = json["delay"].as<float>();
            if (delay < 1) {
                response["message"] = "Delay must be at least 1 second";
                response["type"] = "error";
                return request->send(400, "application/json", response.as<String>());
            }
            this->setMultiDelay(delay * 1000);
            JsonArray arr = json["words"].as<JsonArray>();
            this->setMultiInputString(buildCsv(arr));
            this->numMultiWords = arr.size();
            this->inputString = "";
            this->setMode(1);
            this->writtenString = "";

        } else if (mode == "dual-single") {
            if (! json["row1"].is<String>() || ! json["row2"].is<String>()) {
                response["message"] = "Invalid row1 or row2";
                response["type"] = "error";
                return request->send(400, "application/json", response.as<String>());
            }
            this->dualRow1String = decodeURIComponent(json["row1"].as<String>());
            this->dualRow2String = decodeURIComponent(json["row2"].as<String>());
            this->inputString = "";
            this->setMode(7);
            this->writtenString = "";

        } else if (mode == "dual-multiple") {
            if (! json["words"].is<JsonArray>()) {
                response["message"] = "Invalid words array";
                response["type"] = "error";
                return request->send(400, "application/json", response.as<String>());
            }
            float delay = json["delay"].as<float>();
            if (delay < 1) {
                response["message"] = "Delay must be at least 1 second";
                response["type"] = "error";
                return request->send(400, "application/json", response.as<String>());
            }
            this->setMultiDelay(delay * 1000);
            JsonArray arr = json["words"].as<JsonArray>();
            this->setMultiInputString(buildCsv(arr));
            this->numMultiWords = arr.size();
            this->multiWordCurrentIndex = 0;
            this->inputString = "";
            this->setMode(8);
            this->writtenString = "";

        } else if (mode == "accuracy") {
            float delay = json["delay"].as<float>();
            if (delay < 1) {
                response["message"] = "Delay must be at least 1 second";
                response["type"] = "error";
                return request->send(400, "application/json", response.as<String>());
            }
            int stepSize = json["stepSize"].as<int>();
            if (stepSize < 1) stepSize = 1;
            this->accuracyCharIndex = 0;
            this->accuracyDelay = (int) (delay * 1000);
            this->accuracyStepSize = stepSize;
            this->lastAccuracyStepTime = 0;
            this->inputString = "";
            this->setMode(9);
            this->writtenString = "";

        } else {
            response["message"] = "Unknown mode: " + mode;
            response["type"] = "error";
            return request->send(400, "application/json", response.as<String>());
        }
        clearLinkMessage();
        response["message"] = "Text updated successfully!";
        response["type"] = "success";
        request->send(200, "application/json", response.as<String>());
    })
    );

    server.onNotFound(fourOhFour);

    server.begin();
}

String SplitFlapWebServer::decodeURIComponent(String encodedString) {
    String decodedString = encodedString;
    // Replace common URL-encoded characters with their actual symbols
    decodedString.replace("%20", " ");  // space
    decodedString.replace("%21", "!");  // exclamation mark
    decodedString.replace("%22", "\""); // double quote
    decodedString.replace("%23", "#");  // hash
    decodedString.replace("%24", "$");  // dollar sign
    decodedString.replace("%25", "%");  // percent
    decodedString.replace("%26", "&");  // ampersand
    decodedString.replace("%27", "'");  // single quote
    decodedString.replace("%28", "(");  // left parenthesis
    decodedString.replace("%29", ")");  // right parenthesis
    decodedString.replace("%2A", "*");  // asterisk
    decodedString.replace("%2B", "+");  // plus
    decodedString.replace("%2C", ",");  // comma
    decodedString.replace("%2D", "-");  // hyphen
    decodedString.replace("%2E", ".");  // period
    decodedString.replace("%2F", "/");  // forward slash
    decodedString.replace("%3A", ":");  // colon
    decodedString.replace("%3B", ";");  // semicolon
    decodedString.replace("%3C", "<");  // less than
    decodedString.replace("%3D", "=");  // equal sign
    decodedString.replace("%3E", ">");  // greater than
    decodedString.replace("%3F", "?");  // question mark
    decodedString.replace("%40", "@");  // at symbol
    decodedString.replace("%5B", "[");  // left bracket
    decodedString.replace("%5C", "\\"); // backslash
    decodedString.replace("%5D", "]");  // right bracket
    decodedString.replace("%5E", "^");  // caret
    decodedString.replace("%5F", "_");  // underscore
    decodedString.replace("%60", "`");  // grave accent
    decodedString.replace("%7B", "{");  // left brace
    decodedString.replace("%7C", "|");  // vertical bar
    decodedString.replace("%7D", "}");  // right brace
    decodedString.replace("%7E", "~");  // tilde

    return decodedString;
}
