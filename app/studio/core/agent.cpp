#include "studio/core/agent.h"

#include "studio/core/json_edit.h"

#include <algorithm>
#include <array>
#include <exception>
#include <nlohmann/json.hpp>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

/// The versions of the protocol whose messages here are as written, newest first.
constexpr std::array<std::string_view, 4> versions{"2025-11-25", "2025-06-18", "2025-03-26",
                                                   "2024-11-05"};

/// JSON-RPC's numbers for what is wrong with a message.
constexpr int not_json = -32700, not_a_request = -32600, no_method = -32601, wrong_values = -32602;

/// A command an agent is not offered: with every change saved at once there is nothing to hold or
/// drop, and the protocol has its own list of the tools.
bool left_out(const std::string& command) {
    return command == "save" || command == "discard" || command == "describe";
}

/// A command's name as a tool's: some programs take no dot in one.
std::string tool_name(std::string command) {
    std::ranges::replace(command, '.', '_');
    return command;
}

json schema_of(const json& args) {
    json properties = json::object(), required = json::array();
    for (const auto& a : args) {
        const auto type = a.at("type").get<std::string>();
        json one{{"description", a.at("what")}};
        if (type == "text")
            one["type"] = "string";
        else if (type == "whole number")
            one["type"] = "integer";
        else if (type == "object")
            one["type"] = "object";
        else if (type == "list")
            one["type"] = "array";
        else if (type == "true or false")
            one["type"] = "boolean";
        properties[a.at("name").get<std::string>()] = std::move(one);
        if (a.at("required").get<bool>())
            required.push_back(a.at("name"));
    }
    return json{{"type", "object"},
                {"properties", std::move(properties)},
                {"required", std::move(required)},
                {"additionalProperties", false}};
}

json tools() {
    json out = json::array();
    const json all = command_list();
    for (const auto& c : all.at("commands")) {
        const auto name = c.at("command").get<std::string>();
        if (!left_out(name))
            out.push_back({{"name", tool_name(name)},
                           {"description", c.at("what")},
                           {"inputSchema", schema_of(c.at("args"))}});
    }
    return json{{"tools", std::move(out)}};
}

std::string written(const json& message) {
    return message.dump(-1, ' ', false, json::error_handler_t::replace);
}

std::string failure(const json& id, int code, const std::string& message) {
    return written(
        {{"jsonrpc", "2.0"}, {"id", id}, {"error", {{"code", code}, {"message", message}}}});
}

/// Runs the command and saves what it changed.
core::result<json> run_and_save(studio_session& on, const std::string& name, const json& args) {
    try {
        auto done = run_command(on, name, args);
        if (done && on.pack.unsaved()) {
            auto saved = run_command(on, "save", json::object());
            if (!saved)
                done = std::unexpected(saved.error());
            else
                (*done)["problems"] = (*saved)["problems"];
        }
        // (What could not be saved is not to be written by the next command.)
        if (on.pack.unsaved())
            on.pack.discard();
        return done;
    } catch (const std::exception& thrown) {
        on.pack.discard();
        return core::fail(core::errc::io,
                          "The command " + name + " failed. The system says: " + thrown.what());
    }
}

/// The result of `tools/call`: the command's answer as text, or what it refused.
std::optional<json> call(studio_session& on, const std::string& tool, const json& args) {
    const json all = command_list();
    for (const auto& c : all.at("commands")) {
        const auto name = c.at("command").get<std::string>();
        if (left_out(name) || tool_name(name) != tool)
            continue;
        const auto done = run_and_save(on, name, args);
        const std::string text = done ? written(*done) : done.error().message;
        return json{{"content", json::array({{{"type", "text"}, {"text", text}}})},
                    {"isError", !done.has_value()}};
    }
    return std::nullopt;
}

} // namespace

std::optional<std::string> agent_reply(studio_session& on, std::string_view line) {
    if (line.find_first_not_of(" \t\r") == std::string_view::npos)
        return std::nullopt;
    if (nests_too_deep(line))
        return failure(nullptr, not_a_request,
                       "The message was not read, because its lists and objects go more than 256 "
                       "deep inside each other. A message goes a few deep.");
    const json asked = json::parse(line, nullptr, false);
    if (asked.is_discarded())
        return failure(nullptr, not_json,
                       "The line is not JSON. Each message is one line of JSON.");
    if (!asked.is_object())
        return failure(nullptr, not_a_request, "A message must be one JSON object.");
    // (A notification has no id and gets no answer; neither does an answer to us.)
    if (!asked.contains("id") || !asked.contains("method"))
        return std::nullopt;
    const json id = asked["id"];
    if (!asked["method"].is_string())
        return failure(id, not_a_request, "A request's method must be text.");
    const auto method = asked["method"].get<std::string>();
    const json params = asked.value("params", json::object());
    if (!params.is_object())
        return failure(id, wrong_values, "A request's params must be a JSON object.");

    json result;
    if (method == "initialize") {
        std::string version(versions.front());
        if (params.contains("protocolVersion") && params["protocolVersion"].is_string() &&
            std::ranges::find(versions, params["protocolVersion"].get<std::string>()) !=
                versions.end())
            version = params["protocolVersion"].get<std::string>();
        result = {{"protocolVersion", version},
                  {"capabilities", {{"tools", json::object()}}},
                  {"serverInfo", {{"name", "starspeed-studio"}, {"version", "1"}}},
                  {"instructions",
                   "The tools look at and change one Starspeed pack. Every change is saved at once "
                   "and undo takes it back. Look before you change: pack_list, then scene_show, "
                   "encounter_options, talk_show, system_list, price_show, people_show, "
                   "journey_show, ship_show, craft_show, fleet_list or data_fields. After a "
                   "change, read its problems, run check, "
                   "and use render to see a moment as the game draws it. Give render's `out` as a "
                   "full path outside the pack."}};
    } else if (method == "ping") {
        result = json::object();
    } else if (method == "tools/list") {
        result = tools();
    } else if (method == "tools/call") {
        if (!params.contains("name") || !params["name"].is_string())
            return failure(id, wrong_values, "tools/call needs the tool's name, as text.");
        const auto name = params["name"].get<std::string>();
        auto done = call(on, name, params.value("arguments", json::object()));
        if (!done)
            return failure(id, wrong_values,
                           "There is no tool named '" + name + "'. tools/list lists the tools.");
        result = std::move(*done);
    } else {
        return failure(id, no_method, "The studio does not have the method '" + method + "'.");
    }
    return written({{"jsonrpc", "2.0"}, {"id", id}, {"result", std::move(result)}});
}

} // namespace starspeed::studio
