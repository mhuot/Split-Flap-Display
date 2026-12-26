#pragma once

#include "JsonSettings.h"
#include "Version.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include <ESPAsyncWebServer.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <time.h>

class SplitFlapWebServer {
  public:
    SplitFlapWebServer(JsonSettings &settings);
    void init();
    void setTimezone();
    void checkRebootRequired();

    // Wifi Connectivity
    bool hasWiFiCredentials();
    bool loadWiFiCredentials();
    bool connectToWifi();
    bool getAttemptReconnect() const { return attemptReconnect; }
    void setAttemptReconnect(bool input) { attemptReconnect = input; }
    void startWebServer();
    void endMDNS();
    void startMDNS();
    void enableOta();
    void handleOta();
    void startAccessPoint();
    void checkWiFi();
    unsigned long getLastCheckWifiTime() { return lastCheckWifiTime; }
    void setLastCheckWifiTime(unsigned long input) { lastCheckWifiTime = input; }
    int getWifiCheckInterval() { return wifiCheckInterval; }

    // Mode
    int getMode();

    // Mode 0 - Single String
    String getInputString() const { return inputString; }
    String getWrittenString() const { return writtenString; }
    void setWrittenString(String input) { writtenString = input; }

    // Mode 1, Multi Input
    String getMultiInputString() const { return multiInputString; }
    int getMultiWordDelay() const { return multiWordDelay; }
    unsigned long getLastSwitchMultiTime() { return lastSwitchMultiTime; }
    void setLastSwitchMultiTime(unsigned long input) { lastSwitchMultiTime = input; }
    int getMultiWordCurrentIndex() { return multiWordCurrentIndex; }
    void setMultiWordCurrentIndex(int input) { multiWordCurrentIndex = input; }
    int getNumMultiWords() const { return numMultiWords; }

    // Mode 2, Date
    // Function to get current minute as a string
    String getCurrentMinute();
    String getCurrentHour();
    String getDayPrefix(int n);
    String getMonthPrefix(int n);
    String getCurrentDay();
    unsigned long getLastCheckDateTime() { return lastCheckDateTime; }
    void setLastCheckDateTime(unsigned long input) { lastCheckDateTime = input; }
    int getDateCheckInterval() { return checkDateInterval; }

    // Mode 7, Dual Single / Mode 8, Dual Multi
    String getDualRow1String() const { return dualRow1String; }
    String getDualRow2String() const { return dualRow2String; }

    // Mode 9, Accuracy Test
    int getAccuracyCharIndex() const { return accuracyCharIndex; }
    void setAccuracyCharIndex(int v) { accuracyCharIndex = v; }
    int getAccuracyDelay() const { return accuracyDelay; }
    int getAccuracyStepSize() const { return accuracyStepSize; }
    unsigned long getLastAccuracyStepTime() const { return lastAccuracyStepTime; }
    void setLastAccuracyStepTime(unsigned long v) { lastAccuracyStepTime = v; }

    int getCentering() { return centering; }

    // Message sent with a /show link. It covers the current mode without changing it, and is not
    // kept across a restart.
    bool hasLinkMessage() const { return linkActive; }
    bool isLinkMessageExpired() const {
        return linkActive && linkDuration > 0 && static_cast<uint32_t>(millis() - linkStartTime) >= linkDuration;
    }
    bool takeLinkMessageChanged(); // true once for each new message
    String getLinkMessage() const { return linkMessage; }
    bool getLinkCentering() const { return linkCentering; }
    void clearLinkMessage();

  private:
    JsonSettings &settings;

    String decodeURIComponent(String encodedString);
    void setInputString(String input) { inputString = input; }
    void setMultiInputString(String input) { multiInputString = input; }

    bool allowSettingsChange(AsyncWebServerRequest *request);
    void handleShowLink(AsyncWebServerRequest *request);
    size_t countModules();
    void setMode(int targetMode);
    void setMultiDelay(int input) { multiWordDelay = input; }

    unsigned long lastCheckDateTime;
    int checkDateInterval;

    int connectionMode; // 0 is AP mode, 1 is Internet Mode
    int centering;      // whether to center text from custom imput

    int numMultiWords;
    unsigned long lastSwitchMultiTime;
    int multiWordDelay;
    int multiWordCurrentIndex;
    String multiInputString; // latest multi input from user

    String inputString;      // latest single input from user
    String writtenString;    // string for whatever is currently written to the display
    String dualRow1String;   // row 1 text for dual single/multi modes
    String dualRow2String;   // row 2 text for dual single/multi modes

    String linkMessage;
    bool linkActive = false;
    bool linkChanged = false;
    bool linkCentering = true;
    uint32_t linkStartTime = 0;
    uint32_t linkDuration = 0; // 0 stays until something else is chosen

    int accuracyCharIndex;
    int accuracyDelay;
    int accuracyStepSize;
    unsigned long lastAccuracyStepTime;

    bool rebootRequired;
    bool attemptReconnect;
    unsigned long lastCheckWifiTime;
    unsigned long lastWifiRetry = 0;
    bool wifiLost = false;
    int wifiCheckInterval;
    AsyncWebServer server; // Declare server as a class member
};
