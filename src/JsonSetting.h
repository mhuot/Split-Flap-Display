#pragma once

#include <Preferences.h>
#include <cfloat>
#include <climits>
#include <vector>

typedef enum {
    JST_STR,
    JST_INT,
    JST_FLOAT,
    JST_INT_VECTOR
} JsonSettingType;

class JsonSetting {
  public:
    JsonSetting(String strDefault) : type(JsonSettingType::JST_STR), strDefault(strDefault) {}
    JsonSetting(int intDefault, int min = INT_MIN, int max = INT_MAX)
        : type(JsonSettingType::JST_INT), intDefault(intDefault), min(min), max(max) {}
    JsonSetting(float floatDefault, float min = -FLT_MAX, float max = FLT_MAX)
        : type(JsonSettingType::JST_FLOAT), floatDefault(floatDefault), min(min), max(max) {
        strDefault = String(floatDefault);
    }
    JsonSetting(std::vector<int> intVectorDefault)
        : type(JsonSettingType::JST_INT_VECTOR), intVectorDefault(intVectorDefault) {
        strDefault = intVectorToString(intVectorDefault);
    }

    bool validate(String str);
    String getLastValidationError() { return lastValidationError; }

  private:
    JsonSettingType type;

    String strDefault;
    int intDefault;
    float floatDefault;
    double min = 0; // accepted range, for JST_INT and JST_FLOAT
    double max = 0;
    std::vector<int> intVectorDefault;

    String intVectorToString(const std::vector<int> &vec);

    String lastValidationError;
    bool validateIntVector(String str);
    bool validateNumber(String str);

    friend class JsonSettings;
};
