#include "endpoint_commands.hpp"
#include "config_store.hpp"

#include <cstdint>
#include <iostream>

import deepsuki.qqnt.logging.console_logger;
import mcpplibs.cmdline;

namespace deepsuki::qqnt::cli::onebot {

namespace {

using mcpplibs::cmdline::ParsedArgs;

Json& ensureEndpointsArray(Json& doc) {
    if (!doc.contains("onebot") || !doc["onebot"].is_object()) {
        doc["onebot"] = Json::object();
    }
    if (!doc["onebot"].contains("endpoints") || !doc["onebot"]["endpoints"].is_array()) {
        doc["onebot"]["endpoints"] = Json::array();
    }
    return doc["onebot"]["endpoints"];
}

Json* findEndpoint(Json& endpoints, std::string_view name) {
    for (auto& ep : endpoints) {
        if (ep.is_object() && ep.contains("name") && ep["name"].is_string() &&
            ep["name"].get<std::string>() == name) {
            return &ep;
        }
    }
    return nullptr;
}

std::expected<void, std::string> applyEndpointFlags(Json& ep, const ParsedArgs& p, bool isEdit) {
    if (p.is_flag_set("enable") && p.is_flag_set("disable")) {
        return std::unexpected("cannot pass both --enable and --disable");
    }
    if (p.is_flag_set("enable-heartbeat") && p.is_flag_set("no-heartbeat")) {
        return std::unexpected("cannot pass both --enable-heartbeat and --no-heartbeat");
    }
    if (p.is_flag_set("report-self") && p.is_flag_set("no-report-self")) {
        return std::unexpected("cannot pass both --report-self and --no-report-self");
    }
    if (auto v = p.value("host")) ep["host"] = *v;
    if (auto v = p.value_as<std::uint16_t>("port")) {
        if (*v == 0) return std::unexpected("port must be between 1 and 65535");
        ep["port"] = *v;
    }
    if (auto v = p.value("url")) ep["url"] = *v;
    if (isEdit && p.is_flag_set("clear-token")) ep["access_token"] = "";
    else if (auto v = p.value("token")) ep["access_token"] = *v;
    if (isEdit && p.is_flag_set("clear-webhook-secret")) ep["webhook_secret"] = "";
    else if (auto v = p.value("webhook-secret")) ep["webhook_secret"] = *v;
    if (auto v = p.value("post-format")) ep["post_format"] = (*v == "string") ? "cq" : *v;
    if (auto v = p.value_as<std::uint32_t>("heartbeat-ms")) ep["heartbeat_ms"] = *v;
    if (auto v = p.value_as<std::uint32_t>("reconnect-ms")) ep["reconnect_ms"] = *v;
    if (p.is_flag_set("no-heartbeat")) ep["enable_heartbeats"] = false;
    if (isEdit && p.is_flag_set("enable-heartbeat")) ep["enable_heartbeats"] = true;
    if (p.is_flag_set("report-self")) ep["report_self_message"] = true;
    if (isEdit && p.is_flag_set("no-report-self")) ep["report_self_message"] = false;
    if (isEdit && p.is_flag_set("enable")) ep["enabled"] = true;
    if (isEdit && p.is_flag_set("disable")) ep["enabled"] = false;
    return {};
}

} // namespace

int cmdEndpointList(const ParsedArgs& p) {
    const std::string path = resolveConfigPath(p.value("config"));
    auto doc = loadConfigDoc(path);
    if (!doc) { logging::console().error("endpoint", doc.error()); return 1; }
    Json list = Json::array();
    if (doc->contains("onebot") && (*doc)["onebot"].is_object() &&
        (*doc)["onebot"].contains("endpoints") && (*doc)["onebot"]["endpoints"].is_array()) {
        for (const auto& ep : (*doc)["onebot"]["endpoints"]) {
            list.push_back(redactEndpointForDisplay(ep));
        }
    }
    if (p.is_flag_set("json")) {
        std::cout << list.dump(2) << '\n';
        return 0;
    }
    if (list.empty()) {
        std::cout << "(no endpoints configured in " << path << ")\n";
        return 0;
    }
    for (const auto& ep : list) {
        const std::string name = ep.value("name", "<unnamed>");
        const std::string type = ep.value("type", "?");
        const bool enabled = ep.value("enabled", true);
        std::string target;
        if (ep.contains("url") && ep["url"].is_string()) {
            target = ep["url"].get<std::string>();
        } else if (ep.contains("host") || ep.contains("port")) {
            target = ep.value("host", std::string("127.0.0.1")) + ":" +
                     std::to_string(ep.value("port", type == "ws" ? 6700 : 5700));
        }
        const bool tokenSet = ep.value("access_token_set", false);
        std::cout << name << "  " << type << "  " << (enabled ? "enabled" : "disabled")
                  << "  " << target << "  token=" << (tokenSet ? "set" : "empty") << '\n';
    }
    return 0;
}

int cmdEndpointAdd(const ParsedArgs& p) {
    const std::string path = resolveConfigPath(p.value("config"));
    auto doc = loadConfigDoc(path);
    if (!doc) { logging::console().error("endpoint", doc.error()); return 1; }
    auto& endpoints = ensureEndpointsArray(*doc);
    const std::string name = p.positional(0);
    if (findEndpoint(endpoints, name)) {
        logging::console().error("endpoint", "endpoint already exists: " + name);
        return 2;
    }
    const auto type = p.value("type");
    if (!type || type->empty()) {
        logging::console().error("endpoint", "--type is required");
        return 2;
    }
    Json ep{{"name", name}, {"type", *type}, {"enabled", !p.is_flag_set("disabled")}};
    if (*type == "http" || *type == "ws" || *type == "http_ws") {
        ep["host"] = "127.0.0.1";
        ep["port"] = (*type == "ws") ? 6700 : 5700;
    }
    ep["access_token"] = "";
    ep["post_format"] = "array";
    ep["report_self_message"] = false;
    if (auto ok = applyEndpointFlags(ep, p, false); !ok) {
        logging::console().error("endpoint", ok.error());
        return 2;
    }
    endpoints.push_back(std::move(ep));
    if (auto ok = validateEndpointsDoc((*doc)["onebot"]); !ok) {
        logging::console().error("endpoint", ok.error());
        return 2;
    }
    if (auto written = writeConfigDocAtomic(path, *doc); !written) {
        logging::console().error("endpoint", written.error());
        return 1;
    }
    logging::console().success("endpoint", "added endpoint: " + name);
    return 0;
}

int cmdEndpointSet(const ParsedArgs& p) {
    const std::string path = resolveConfigPath(p.value("config"));
    auto doc = loadConfigDoc(path);
    if (!doc) { logging::console().error("endpoint", doc.error()); return 1; }
    auto& endpoints = ensureEndpointsArray(*doc);
    const std::string name = p.positional(0);
    Json* ep = findEndpoint(endpoints, name);
    if (!ep) {
        logging::console().error("endpoint", "endpoint not found: " + name);
        return 1;
    }
    if (auto ok = applyEndpointFlags(*ep, p, true); !ok) {
        logging::console().error("endpoint", ok.error());
        return 2;
    }
    if (auto ok = validateEndpointsDoc((*doc)["onebot"]); !ok) {
        logging::console().error("endpoint", ok.error());
        return 2;
    }
    if (auto written = writeConfigDocAtomic(path, *doc); !written) {
        logging::console().error("endpoint", written.error());
        return 1;
    }
    logging::console().success("endpoint", "updated endpoint: " + name);
    return 0;
}

int cmdEndpointToggle(const ParsedArgs& p, bool enabled) {
    const std::string path = resolveConfigPath(p.value("config"));
    auto doc = loadConfigDoc(path);
    if (!doc) { logging::console().error("endpoint", doc.error()); return 1; }
    auto& endpoints = ensureEndpointsArray(*doc);
    const std::string name = p.positional(0);
    Json* ep = findEndpoint(endpoints, name);
    if (!ep) {
        logging::console().error("endpoint", "endpoint not found: " + name);
        return 1;
    }
    (*ep)["enabled"] = enabled;
    if (auto ok = validateEndpointsDoc((*doc)["onebot"]); !ok) {
        logging::console().error("endpoint", ok.error());
        return 2;
    }
    if (auto written = writeConfigDocAtomic(path, *doc); !written) {
        logging::console().error("endpoint", written.error());
        return 1;
    }
    logging::console().success("endpoint", std::string(enabled ? "enabled" : "disabled") + " endpoint: " + name);
    return 0;
}

int cmdEndpointRemove(const ParsedArgs& p) {
    const std::string path = resolveConfigPath(p.value("config"));
    auto doc = loadConfigDoc(path);
    if (!doc) { logging::console().error("endpoint", doc.error()); return 1; }
    auto& endpoints = ensureEndpointsArray(*doc);
    const std::string name = p.positional(0);
    Json next = Json::array();
    bool removed = false;
    for (auto& ep : endpoints) {
        if (ep.is_object() && ep.value("name", std::string{}) == name) {
            removed = true;
            continue;
        }
        next.push_back(std::move(ep));
    }
    if (!removed) {
        logging::console().error("endpoint", "endpoint not found: " + name);
        return 1;
    }
    (*doc)["onebot"]["endpoints"] = std::move(next);
    if (auto written = writeConfigDocAtomic(path, *doc); !written) {
        logging::console().error("endpoint", written.error());
        return 1;
    }
    logging::console().success("endpoint", "removed endpoint: " + name);
    return 0;
}

} // namespace deepsuki::qqnt::cli::onebot
