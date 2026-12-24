#pragma once
#include "cJSON.h"
#include <memory>
#include <string>

namespace evener {
using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;
inline Json parse(const std::string& text) {
    const char* end = nullptr;
    Json node(cJSON_ParseWithLengthOpts(text.c_str(), text.size()+1, &end, true), cJSON_Delete);
    if (end != text.data() + text.size()) node.reset();
    return node;
}
inline cJSON* get(const cJSON* obj, const char* name) {
    return cJSON_GetObjectItemCaseSensitive(obj, name);
}
inline std::string field(const cJSON* obj, const char* name) {
    auto value = cJSON_GetStringValue(get(obj, name));
    return value ? value : "";
}
inline std::string quote(const std::string& value) {
    Json node(cJSON_CreateString(value.c_str()), cJSON_Delete);
    auto encoded = cJSON_PrintUnformatted(node.get());
    std::string result = encoded ? encoded : "";
    cJSON_free(encoded);
    return result;
}
}
