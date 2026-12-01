#include "UdsfServer.h"

#include <string>

namespace {

std::string make_etag(int version) {
    return "\"v" + std::to_string(version) + "\"";
}

json* find_block(json& blocks, const std::string& blockId) {
    for (auto& block : blocks) {
        if (block["Content-Id"] == blockId) {
            return &block;
        }
    }
    return nullptr;
}

}  // namespace

void UdsfServer::run() {
    // Create or update record.
    server.Put(
        R"(/nudsf-dr/v1/([^/]+)/([^/]+)/records/([^/]+))",
        [this](const httplib::Request& req, httplib::Response& res) {
            std::string realmId = req.matches[1];
            std::string storageId = req.matches[2];
            std::string recordId = req.matches[3];
            std::string key = realmId + "/" + storageId + "/" + recordId;

            json body = json::parse(req.body, nullptr, false);

            if (body.is_discarded()) {
                res.status = 400;
                res.set_content(
                    "{\"error\": \"Invalid JSON\"}", "application/json");
                return;
            }

            if (!body.contains("meta")) {
                res.status = 400;
                res.set_content(
                    "{\"error\": \"Meta data is required\"}\n",
                    "application/json");
                return;
            }

            bool exists = database.contains(key);

            if (exists) {
                int current_version = database[key].version;
                std::string current_etag = make_etag(current_version);
                std::string if_match = req.get_header_value("If-Match");
                std::string if_none_match = req.get_header_value("If-None-Match");

                if (!if_match.empty() &&
                    if_match != "*" && if_match != current_etag) {
                    res.status = 412;
                    res.set_content(
                        "{\"error\": \"Version mismatch (If-Match)\"}",
                        "application/json");
                    return;
                }

                if (!if_none_match.empty() &&
                    (if_none_match == "*" || if_none_match == current_etag)) {
                    res.status = 412;
                    res.set_content(
                        "{\"error\": \"Version match (If-None-Match)\"}",
                        "application/json");
                    return;
                }
            } else {
                std::string if_match = req.get_header_value("If-Match");
                if (!if_match.empty()) {
                    res.status = 412;
                    res.set_content(
                        "{\"error\": \"Record does not exist\"}",
                        "application/json");
                    return;
                }
            }

            Record rec;
            rec.meta = body["meta"];

            if (body.contains("blocks")) {
                rec.blocks = body["blocks"];
            }

            if (exists) {
                rec.version = database[key].version + 1;
                database[key] = rec;
                res.status = 204;
            } else {
                rec.version = 1;
                database[key] = rec;
                res.status = 201;
                res.set_header(
                    "Location",
                    "/nudsf-dr/v1/" + realmId + "/" + storageId +
                        "/records/" + recordId);
            }
        });

    // Get record.
    server.Get(
        R"(/nudsf-dr/v1/([^/]+)/([^/]+)/records/([^/]+))",
        [this](const httplib::Request& req, httplib::Response& res) {
            std::string realmId = req.matches[1];
            std::string storageId = req.matches[2];
            std::string recordId = req.matches[3];
            std::string key = realmId + "/" + storageId + "/" + recordId;

            auto it = database.find(key);
            if (it == database.end()) {
                res.status = 404;
                res.set_content(
                    "{\"error\": \"Record not found\"}\n", "application/json");
                return;
            }

            const Record& rec = it->second;
            json response;
            response["meta"] = rec.meta;

            if (!rec.blocks.empty()) {
                response["blocks"] = rec.blocks;
            }

            res.status = 200;
            res.set_header("ETag", make_etag(rec.version));
            res.set_content(response.dump(), "application/json");
        });

    // Delete record.
    server.Delete(
        R"(/nudsf-dr/v1/([^/]+)/([^/]+)/records/([^/]+))",
        [this](const httplib::Request& req, httplib::Response& res) {
            std::string realmId = req.matches[1];
            std::string storageId = req.matches[2];
            std::string recordId = req.matches[3];
            std::string key = realmId + "/" + storageId + "/" + recordId;

            auto it = database.find(key);
            if (it != database.end()) {
                std::string current_etag = make_etag(it->second.version);
                std::string if_match = req.get_header_value("If-Match");
                std::string if_none_match =
                    req.get_header_value("If-None-Match");

                if (!if_match.empty() &&
                    if_match != "*" && if_match != current_etag) {
                    res.status = 412;
                    res.set_content(
                        "{\"error\": \"Version mismatch\"}", "application/json");
                    return;
                }

                if (!if_none_match.empty() &&
                    (if_none_match == "*" || if_none_match == current_etag)) {
                    res.status = 412;
                    res.set_content(
                        "{\"error\": \"Version match\"}", "application/json");
                    return;
                }

                database.erase(key);
                res.status = 204;
            } else {
                std::string if_match = req.get_header_value("If-Match");
                if (!if_match.empty()) {
                    res.status = 412;
                    res.set_content(
                        "{\"error\": \"Record does not exist\"}",
                        "application/json");
                    return;
                }

                res.status = 404;
                res.set_content(
                    "{\"error\": \"Record not found\"}", "application/json");
            }
        });

    // Get block list.
    server.Get(
        R"(/nudsf-dr/v1/([^/]+)/([^/]+)/records/([^/]+)/blocks)",
        [this](const httplib::Request& req, httplib::Response& res) {
            std::string realmId = req.matches[1];
            std::string storageId = req.matches[2];
            std::string recordId = req.matches[3];
            std::string key = realmId + "/" + storageId + "/" + recordId;

            auto it = database.find(key);
            if (it == database.end()) {
                res.status = 404;
                res.set_content(
                    "{\"error\": \"Record not found\"}", "application/json");
                return;
            }

            if (it->second.blocks.empty()) {
                res.status = 404;
                res.set_content(
                    "{\"error\": \"Blocks not found\"}", "application/json");
                return;
            }

            res.status = 200;
            res.set_header("ETag", make_etag(it->second.version));
            res.set_content(it->second.blocks.dump(), "application/json");
        });

    // Get a block.
    server.Get(
        R"(/nudsf-dr/v1/([^/]+)/([^/]+)/records/([^/]+)/blocks/([^/]+))",
        [this](const httplib::Request& req, httplib::Response& res) {
            std::string realmId = req.matches[1];
            std::string storageId = req.matches[2];
            std::string recordId = req.matches[3];
            std::string blockId = req.matches[4];
            std::string key = realmId + "/" + storageId + "/" + recordId;

            auto it = database.find(key);
            if (it == database.end()) {
                res.status = 404;
                res.set_content(
                    "{\"error\": \"Record not found\"}", "application/json");
                return;
            }

            json* block = find_block(it->second.blocks, blockId);
            if (block == nullptr) {
                res.status = 404;
                res.set_content(
                    "{\"error\": \"Block not found\"}", "application/json");
                return;
            }

            std::string content = (*block)["content"];
            std::string contentType = (*block)["Content-Type"];
            res.status = 200;
            res.set_header("ETag", make_etag(it->second.version));
            res.set_content(content, contentType);
        });

    // Create or update a block.
    server.Put(
        R"(/nudsf-dr/v1/([^/]+)/([^/]+)/records/([^/]+)/blocks/([^/]+))",
        [this](const httplib::Request& req, httplib::Response& res) {
            std::string realmId = req.matches[1];
            std::string storageId = req.matches[2];
            std::string recordId = req.matches[3];
            std::string blockId = req.matches[4];
            std::string key = realmId + "/" + storageId + "/" + recordId;

            auto it = database.find(key);
            if (it == database.end()) {
                res.status = 404;
                res.set_content(
                    "{\"error\": \"Record not found\"}", "application/json");
                return;
            }

            std::string current_etag = make_etag(it->second.version);
            std::string if_match = req.get_header_value("If-Match");
            std::string if_none_match =
                req.get_header_value("If-None-Match");

            if (!if_match.empty() &&
                if_match != "*" && if_match != current_etag) {
                res.status = 412;
                res.set_content(
                    "{\"error\": \"Version mismatch\"}", "application/json");
                return;
            }

            if (!if_none_match.empty() &&
                (if_none_match == "*" || if_none_match == current_etag)) {
                res.status = 412;
                res.set_content(
                    "{\"error\": \"Version match\"}", "application/json");
                return;
            }

            std::string contentType = req.get_header_value("Content-Type");
            if (contentType.empty()) {
                contentType = "application/octet-stream";
            }

            json* block = find_block(it->second.blocks, blockId);

            if (block != nullptr) {
                (*block)["Content-Type"] = contentType;
                (*block)["content"] = req.body;

                it->second.version += 1;
                res.status = 204;
            } else {
                json new_block = {
                    {"Content-Id", blockId},
                    {"Content-Type", contentType},
                    {"content", req.body}
                };

                it->second.blocks.push_back(new_block);
                it->second.version += 1;
                res.status = 201;
                res.set_header(
                    "Location",
                    "/nudsf-dr/v1/" + realmId + "/" + storageId +
                        "/records/" + recordId + "/blocks/" + blockId);
            }
        });

    // Delete a block.
    server.Delete(
        R"(/nudsf-dr/v1/([^/]+)/([^/]+)/records/([^/]+)/blocks/([^/]+))",
        [this](const httplib::Request& req, httplib::Response& res) {
            std::string realmId = req.matches[1];
            std::string storageId = req.matches[2];
            std::string recordId = req.matches[3];
            std::string blockId = req.matches[4];
            std::string key = realmId + "/" + storageId + "/" + recordId;

            auto it = database.find(key);
            if (it == database.end()) {
                res.status = 404;
                res.set_content(
                    "{\"error\": \"Record not found\"}", "application/json");
                return;
            }

            std::string current_etag = make_etag(it->second.version);
            std::string if_match = req.get_header_value("If-Match");
            std::string if_none_match =
                req.get_header_value("If-None-Match");

            if (!if_match.empty() &&
                if_match != "*" && if_match != current_etag) {
                res.status = 412;
                res.set_content(
                    "{\"error\": \"Version mismatch\"}", "application/json");
                return;
            }

            if (!if_none_match.empty() &&
                (if_none_match == "*" || if_none_match == current_etag)) {
                res.status = 412;
                res.set_content(
                    "{\"error\": \"Version match\"}", "application/json");
                return;
            }

            int index_to_delete = -1;
            auto& blocks = it->second.blocks;

            for (size_t i = 0; i < blocks.size(); ++i) {
                if (blocks[i]["Content-Id"] == blockId) {
                    index_to_delete = static_cast<int>(i);
                    break;
                }
            }

            if (index_to_delete == -1) {
                res.status = 404;
                res.set_content(
                    "{\"error\": \"Block not found\"}", "application/json");
                return;
            }

            blocks.erase(blocks.begin() + index_to_delete);
            it->second.version += 1;
            res.status = 204;
        });

    server.listen("127.0.0.1", 8000);
}
