#include "Configuration.h"

#include <SplitFlapWebServer.h>
#include <gtest/gtest.h>
#include <memory>
class WebCommandTest : public testing::Test {
  protected:
    JsonSettings settings = configuration("config");
    std::unique_ptr<SplitFlapWebServer> web;
    void SetUp() override {
        Preferences::storage.clear();
        Preferences::openSessions = 0;
        fakeMillis = 0;
        WiFi = WiFiFake{};
        LittleFS = LittleFSFake{};
        ArduinoOTA = OTAFake{};
        ESP = EspFake{};
        configuredTimezone = "";
        web = std::make_unique<SplitFlapWebServer>(settings);
        web->startWebServer();
    }
    AsyncWebServerRequest request(const char *path, const char *json, int method = HTTP_POST, const char *login = "") {
        return AsyncWebServer::active->request(path, json, method, login);
    }
};
TEST_F(WebCommandTest, SingleAndMultipleCommandsUpdateRealApplicationState) {
    auto one = request("/text", R"({"mode":"single","words":["HELLO%20WORLD"],"center":true})");
    ASSERT_EQ(one.status, 200);
    EXPECT_EQ(web->getMode(), 0);
    EXPECT_STREQ(web->getInputString().c_str(), "HELLO WORLD");
    EXPECT_TRUE(web->getCentering());
    auto many = request("/text", R"({"mode":"multiple","words":["ONE","TWO"],"delay":2})");
    ASSERT_EQ(many.status, 200);
    EXPECT_EQ(web->getMode(), 1);
    EXPECT_EQ(web->getNumMultiWords(), 2);
    EXPECT_EQ(web->getMultiWordDelay(), 2000);
    EXPECT_STREQ(web->getMultiInputString().c_str(), "ONE,TWO");
}
TEST_F(WebCommandTest, InvalidModesWordsAndShortDelaysAreRejected) {
    for (const char *json :
         {R"({})",
          R"({"mode":"bogus"})",
          R"({"mode":"single","words":"A"})",
          R"({"mode":"multiple","words":["A"],"delay":0})",
          R"({"mode":"dual-single","row1":"TOP"})"}) {
        auto response = request("/text", json);
        EXPECT_EQ(response.status, 400) << json;
    }
}
TEST_F(WebCommandTest, CommonUppercaseEscapesAreDecoded) {
    ASSERT_EQ(request("/text", R"({"mode":"single","words":["A%2FB%20%26%21"]})").status, 200);
    EXPECT_STREQ(web->getInputString().c_str(), "A/B &!");
}
TEST_F(WebCommandTest, SettingsOnlyTriggerRequiredLifecycleChanges) {
    EXPECT_EQ(request("/settings", R"({"name":"New"})").status, 200);
    EXPECT_FALSE(web->getAttemptReconnect());
    EXPECT_EQ(request("/settings", R"({"mqtt_server":"broker.test"})").status, 200);
    EXPECT_TRUE(web->getAttemptReconnect());
    web->setAttemptReconnect(false);
    EXPECT_EQ(request("/settings", R"({"sdaPin":9,"sclPin":9})").status, 400);
    EXPECT_FALSE(web->getAttemptReconnect());
    EXPECT_EQ(settings.getInt("sdaPin"), 8);
    EXPECT_EQ(request("/settings", R"({"otaPass":"secret"})").status, 200);
    web->checkRebootRequired();
    EXPECT_EQ(ESP.restarts, 1);
}
TEST_F(WebCommandTest, StoredSecretsAreNeverSentToTheBrowser) {
    settings.putString("ssid", "network");
    for (const char *key : {"password", "mqtt_pass", "otaPass"}) settings.putString(key, "hunter2");
    auto response = request("/settings", "", HTTP_GET);
    EXPECT_EQ(response.status, 200);
    EXPECT_EQ(std::string(response.body.c_str()).find("hunter2"), std::string::npos);
    EXPECT_NE(std::string(response.body.c_str()).find("network"), std::string::npos);
    EXPECT_STREQ(settings.getString("password").c_str(), "hunter2");
}
TEST_F(WebCommandTest, SavingThePageAsLoadedKeepsSecretsAndDoesNotReconnect) {
    for (const char *key : {"password", "mqtt_pass", "otaPass"}) settings.putString(key, "hunter2");
    auto page = request("/settings", "", HTTP_GET);
    EXPECT_EQ(request("/settings", page.body.c_str()).status, 200);
    for (const char *key : {"password", "mqtt_pass", "otaPass"}) {
        EXPECT_STREQ(settings.getString(key).c_str(), "hunter2") << key;
    }
    EXPECT_FALSE(web->getAttemptReconnect());
    web->checkRebootRequired();
    EXPECT_EQ(ESP.restarts, 0);
}
TEST_F(WebCommandTest, SecretsCanBeReplacedOrClearedWithNull) {
    settings.putString("password", "old");
    settings.putString("mqtt_pass", "old");
    EXPECT_EQ(request("/settings", R"({"password":"new","mqtt_pass":null})").status, 200);
    EXPECT_STREQ(settings.getString("password").c_str(), "new");
    EXPECT_STREQ(settings.getString("mqtt_pass").c_str(), "");
    EXPECT_TRUE(web->getAttemptReconnect());
}
TEST_F(WebCommandTest, MotionSettingsRestartOnlyWhenTheyChange) {
    EXPECT_EQ(request("/settings", R"({"charset":37,"stepsPerRot":"96","maxVel":15})").status, 200);
    web->checkRebootRequired();
    EXPECT_EQ(ESP.restarts, 0);
    for (const char *json :
         {R"({"charset":48})",
          R"({"stepsPerRot":"2038"})",
          R"({"maxVel":"12.5"})",
          R"({"magnetPosition":10})",
          R"({"displayOffset":-3})"}) {
        ESP.restarts = 0;
        EXPECT_EQ(request("/settings", json).status, 200) << json;
        web->checkRebootRequired();
        EXPECT_EQ(ESP.restarts, 1) << json;
    }
}
TEST_F(WebCommandTest, SettingsPasswordProtectsChangesButNotEverydayUse) {
    settings.putString("webPass", "door");
    EXPECT_EQ(request("/settings", R"({"otaPass":"evil"})").status, 401);
    EXPECT_EQ(request("/settings", R"({"mode":3,"otaPass":"evil"})").status, 401);
    EXPECT_EQ(request("/settings", R"({"webPass":null})").status, 401);
    EXPECT_EQ(request("/settings/reset", "{}").status, 401);
    EXPECT_EQ(request("/settings", R"({"name":"x"})", HTTP_POST, "wrong").status, 401);
    EXPECT_STREQ(settings.getString("otaPass").c_str(), "");
    EXPECT_STREQ(settings.getString("webPass").c_str(), "door");
    EXPECT_EQ(request("/settings", R"({"mode":3})").status, 200);
    EXPECT_EQ(web->getMode(), 3);
    EXPECT_EQ(request("/text", R"({"mode":"single","words":["HI"]})").status, 200);
    EXPECT_EQ(request("/settings", "", HTTP_GET).status, 200);
    EXPECT_EQ(request("/settings", R"({"name":"Hall"})", HTTP_POST, "door").status, 200);
    EXPECT_STREQ(settings.getString("name").c_str(), "Hall");
}
TEST_F(WebCommandTest, PageLearnsWhichSecretsAreSaved) {
    settings.putString("mqtt_pass", "hunter2");
    auto response = request("/settings", "", HTTP_GET);
    JsonDocument doc;
    ASSERT_FALSE(deserializeJson(doc, response.body.c_str()));
    EXPECT_TRUE(doc["secretsSaved"]["mqtt_pass"].as<bool>());
    EXPECT_FALSE(doc["secretsSaved"]["otaPass"].as<bool>());
}
TEST_F(WebCommandTest, SavedMqttPasswordIsNotSentToANewServer) {
    settings.putString("mqtt_server", "home");
    settings.putString("mqtt_pass", "hunter2");
    EXPECT_EQ(request("/settings", R"({"mqtt_server":"home","mqtt_pass":""})").status, 200);
    EXPECT_STREQ(settings.getString("mqtt_pass").c_str(), "hunter2");
    EXPECT_EQ(request("/settings", R"({"mqtt_server":"evil","mqtt_pass":""})").status, 200);
    EXPECT_STREQ(settings.getString("mqtt_pass").c_str(), "");
    EXPECT_EQ(request("/settings", R"({"mqtt_server":"home","mqtt_pass":"new"})").status, 200);
    EXPECT_STREQ(settings.getString("mqtt_pass").c_str(), "new");
}
TEST_F(WebCommandTest, IncorrectHttpMethodIsRejected) {
    EXPECT_EQ(request("/text", R"({"mode":"single","words":["A"]})", HTTP_GET).status, 405);
}

TEST_F(WebCommandTest, ResetEndpointRestoresDefaultsAndRequestsReconnect) {
    settings.putString("name", "Changed");
    EXPECT_EQ(request("/settings/reset", "{}").status, 200);
    EXPECT_STREQ(settings.getString("name").c_str(), "Default");
    EXPECT_TRUE(web->getAttemptReconnect());
}

TEST_F(WebCommandTest, MissingCredentialsFallBackWithoutWaitingForTimeout) {
    EXPECT_FALSE(web->connectToWifi());
    EXPECT_EQ(WiFi.beginCalls, 0);
    EXPECT_EQ(fakeMillis, 0u);
    web->startAccessPoint();
    EXPECT_TRUE(WiFi.ap);
}

TEST_F(WebCommandTest, WifiTimeoutAndReconnectUseRealNetworkLogic) {
    settings.putString("ssid", "network");
    settings.putString("password", "pass");
    WiFi.online = false;
    WiFi.statusTick = 1000;
    EXPECT_FALSE(web->connectToWifi());
    EXPECT_GE(fakeMillis, 20000u);
    WiFi.online = true;
    EXPECT_TRUE(web->connectToWifi());
    EXPECT_TRUE(WiFi.autoReconnect);
    WiFi.online = false;
    web->checkWiFi();
    EXPECT_EQ(WiFi.reconnects, 1);
}
TEST_F(WebCommandTest, HotspotModeReturnsToTheSavedNetworkWhenItComesBack) {
    settings.putString("ssid", "network");
    settings.putString("password", "pass");
    WiFi.online = false;
    web->startAccessPoint();
    web->checkWiFi();
    EXPECT_EQ(WiFi.reconnects, 0);
    fakeMillis += 60000;
    WiFi.hotspotClients = 1;
    web->checkWiFi();
    EXPECT_EQ(WiFi.reconnects, 0); // someone is using the hotspot
    WiFi.hotspotClients = 0;
    web->checkWiFi();
    web->checkWiFi();
    EXPECT_EQ(WiFi.reconnects, 1);
    EXPECT_FALSE(web->getAttemptReconnect());
    WiFi.online = true;
    web->checkWiFi();
    EXPECT_TRUE(web->getAttemptReconnect());
}
TEST_F(WebCommandTest, FirstSetupHotspotDoesNotSearchForANetwork) {
    WiFi.online = false;
    web->startAccessPoint();
    fakeMillis += 120000;
    web->checkWiFi();
    EXPECT_EQ(WiFi.reconnects, 0);
    EXPECT_FALSE(web->getAttemptReconnect());
}
TEST_F(WebCommandTest, LostWifiReconnectsAreSpacedOut) {
    settings.putString("ssid", "network");
    settings.putString("password", "pass");
    ASSERT_TRUE(web->connectToWifi());
    WiFi.online = false;
    for (int second = 0; second < 31; ++second) {
        web->checkWiFi();
        fakeMillis += 1000;
    }
    EXPECT_EQ(WiFi.reconnects, 3);
}
TEST_F(WebCommandTest, FailedMdnsDoesNotStopStartup) {
    MDNS.succeeds = false;
    web->startMDNS();
    MDNS.succeeds = true;
    EXPECT_EQ(fakeMillis, 0u);
}
TEST_F(WebCommandTest, MissingTimezoneFileFallsBackToUtc) {
    settings.putString("timezone", "Local");
    web->setTimezone();
    EXPECT_EQ(configuredTimezone, "UTC0");
}
TEST_F(WebCommandTest, OtaRequiresAPasswordAndIsServicedWhenEnabled) {
    web->enableOta();
    EXPECT_FALSE(ArduinoOTA.begun);
    settings.putString("otaPass", "secret");
    web->enableOta();
    EXPECT_TRUE(ArduinoOTA.begun);
    web->handleOta();
    EXPECT_EQ(ArduinoOTA.handles, 1);
}
TEST_F(WebCommandTest, DualRowCommandPreservesEachRow) {
    ASSERT_EQ(request("/text", R"({"mode":"dual-single","row1":"TOP","row2":"BOTTOM"})").status, 200);
    EXPECT_EQ(web->getMode(), 7);
    EXPECT_STREQ(web->getDualRow1String().c_str(), "TOP");
    EXPECT_STREQ(web->getDualRow2String().c_str(), "BOTTOM");
}
TEST_F(WebCommandTest, ShowLinkCoversTheModeForTheChosenMinutes) {
    settings.putInt("mode", 3);
    web->setWrittenString("12:01");
    auto response = AsyncWebServer::active->get("/show", {{"text", {"FOOD"}}, {"minutes", {"10"}}, {"center", {"0"}}});
    ASSERT_EQ(response.status, 200);
    EXPECT_TRUE(web->hasLinkMessage());
    EXPECT_STREQ(web->getLinkMessage().c_str(), "FOOD");
    EXPECT_FALSE(web->getLinkCentering());
    EXPECT_TRUE(web->takeLinkMessageChanged());
    EXPECT_FALSE(web->takeLinkMessageChanged());
    EXPECT_EQ(web->getMode(), 3); // the saved mode is untouched, so a restart returns to it
    fakeMillis += 599999;
    EXPECT_FALSE(web->isLinkMessageExpired());
    ++fakeMillis;
    EXPECT_TRUE(web->isLinkMessageExpired());
    web->clearLinkMessage();
    EXPECT_FALSE(web->hasLinkMessage());
    EXPECT_STREQ(web->getWrittenString().c_str(), ""); // the clock draws itself again
}
TEST_F(WebCommandTest, ShowLinkWithoutMinutesStaysAndIsCentered) {
    ASSERT_EQ(AsyncWebServer::active->get("/show", {{"text", {"HI"}}}).status, 200);
    fakeMillis += 7 * 86400000UL;
    EXPECT_FALSE(web->isLinkMessageExpired());
    EXPECT_TRUE(web->getLinkCentering());
}
TEST_F(WebCommandTest, ShowLinkTimerSurvivesTheClockWrappingAround) {
    fakeMillis = static_cast<decltype(fakeMillis)>(0) - 1000;
    ASSERT_EQ(AsyncWebServer::active->get("/show", {{"text", {"HI"}}, {"minutes", {"1"}}}).status, 200);
    fakeMillis += 59999;
    EXPECT_FALSE(web->isLinkMessageExpired());
    ++fakeMillis;
    EXPECT_TRUE(web->isLinkMessageExpired());
}
TEST_F(WebCommandTest, BadShowLinksAreRejectedAndChangeNothing) {
    EXPECT_EQ(AsyncWebServer::active->get("/show", {}).status, 400);
    EXPECT_EQ(AsyncWebServer::active->get("/show", {{"text", {""}}}).status, 400);
    EXPECT_EQ(AsyncWebServer::active->get("/show", {{"text", {"THIS MESSAGE IS FAR TOO LONG"}}}).status, 400);
    for (const char *minutes : {"", "0", "-5", "1.5", "ten", "1441", "99999999999"}) {
        EXPECT_EQ(AsyncWebServer::active->get("/show", {{"text", {"HI"}}, {"minutes", {minutes}}}).status, 400)
            << minutes;
    }
    EXPECT_FALSE(web->hasLinkMessage());
}
TEST_F(WebCommandTest, NewTextOrModeReplacesALinkMessage) {
    AsyncWebServer::active->get("/show", {{"text", {"HI"}}});
    ASSERT_EQ(request("/settings", R"({"name":"Hall"})").status, 200);
    EXPECT_TRUE(web->hasLinkMessage());
    ASSERT_EQ(request("/settings", R"({"mode":3})").status, 200);
    EXPECT_FALSE(web->hasLinkMessage());
    AsyncWebServer::active->get("/show", {{"text", {"HI"}}});
    ASSERT_EQ(request("/text", R"({"mode":"bogus"})").status, 400);
    EXPECT_TRUE(web->hasLinkMessage());
    ASSERT_EQ(request("/text", R"({"mode":"single","words":["NEW"]})").status, 200);
    EXPECT_FALSE(web->hasLinkMessage());
}
