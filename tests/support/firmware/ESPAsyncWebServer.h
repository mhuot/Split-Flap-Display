#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <map>
#include <memory>
constexpr int HTTP_GET = 1, HTTP_POST = 2;
struct AsyncWebParameter
{
    String text;
    const String &value() const { return text; }
};
class AsyncWebServerRequest {
  public:
    std::map<std::string, AsyncWebParameter> params; // already decoded, as the library does
    bool hasParam(const char *name) const { return params.count(name) > 0; }
    const AsyncWebParameter *getParam(const char *name) const { return &params.at(name); }
    int verb = HTTP_POST, status = 0;
    String path, body;
    int method() const { return verb; }
    const char *methodToString() const { return verb == HTTP_POST ? "POST" : "GET"; }
    String url() const { return path; }
    void send(int code, const char * = "", String text = "") {
        status = code;
        body = text;
    }
    void redirect(const char *) { status = 302; }
    std::string login; // password the client offers
    bool authenticate(const char *user, const char *password) const {
        return std::string(user) == "admin" && login == password;
    }
    void requestAuthentication() { status = 401; }
};
struct AsyncCallbackJsonWebHandler
{
    String path;
    std::function<void(AsyncWebServerRequest *, JsonVariant &)> callback;
    AsyncCallbackJsonWebHandler(const char *p, std::function<void(AsyncWebServerRequest *, JsonVariant &)> fn)
        : path(p), callback(fn) {}
};
class AsyncWebServer {
  public:
    inline static AsyncWebServer *active = nullptr;
    explicit AsyncWebServer(int) { active = this; }
    std::vector<std::unique_ptr<AsyncCallbackJsonWebHandler>> jsonHandlers;
    std::map<std::pair<std::string, int>, std::function<void(AsyncWebServerRequest *)>> routes;
    void on(const char *path, int method, std::function<void(AsyncWebServerRequest *)> fn) {
        routes[{path, method}] = fn;
    }
    void onNotFound(std::function<void(AsyncWebServerRequest *)>) {}
    void addHandler(AsyncCallbackJsonWebHandler *handler) { jsonHandlers.emplace_back(handler); }
    template <typename... Args> void serveStatic(Args...) {}
    void begin() {}
    AsyncWebServerRequest get(const char *path, std::map<std::string, AsyncWebParameter> params) {
        AsyncWebServerRequest req;
        req.path = path;
        req.verb = HTTP_GET;
        req.params = params;
        routes.at({path, HTTP_GET})(&req);
        return req;
    }
    AsyncWebServerRequest
    request(const char *path, const char *payload, int method = HTTP_POST, const char *login = "") {
        AsyncWebServerRequest req;
        req.login = login;
        req.path = path;
        req.verb = method;
        if (routes.count({path, method})) {
            routes.at({path, method})(&req);
            return req;
        }
        JsonDocument doc;
        deserializeJson(doc, payload);
        JsonVariant json = doc.as<JsonVariant>();
        for (auto &h : jsonHandlers)
            if (h->path == String(path)) {
                h->callback(&req, json);
                return req;
            }
        req.status = 404;
        return req;
    }
};
