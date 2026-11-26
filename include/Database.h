#pragma once

#include <map>
#include <string>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

struct Record {
    json meta;
    json blocks = json::array();
    int version = 1;
};

using Database = std::map<std::string, Record>;
