#include "studio/core/own_data.h"

#include "games/common/supply/pack_data.h"
#include "games/wide/pack/data_schema.h"
#include "studio/core/strings.h"

#include <algorithm>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
namespace gs = games::supply;
namespace gp = games::pack;

namespace {

std::string place_of(const gp::data_fault& fault) {
    return fault.at.empty() ? std::string() : " " + fault.at;
}

} // namespace

bool is_own_data_file(std::string_view path) {
    return gs::data_name(path).has_value();
}

core::result<std::shared_ptr<const json>> own_schema(const project& pack, const std::string& path) {
    const auto file = gs::data_schema_path(path);
    const auto text = pack.read(file);
    if (!text)
        return std::unexpected(text.error());
    if (!*text)
        return std::shared_ptr<const json>();
    if (auto fault = gs::data_text_fault(file, **text))
        return core::fail(core::errc::bad_format, std::move(*fault));
    auto schema = std::make_shared<const json>(json::parse(**text));
    if (const auto faults = gp::schema_faults(*schema); !faults.empty())
        return core::fail(
            core::errc::bad_format,
            tr("own_data.schema_fault", {file, place_of(faults.front()), faults.front().what}));
    return schema;
}

std::optional<std::string> own_data_fault(const project& pack, const std::string& path,
                                          const std::string& before, const std::string& after) {
    if (auto fault = gs::data_text_fault(path, after))
        return fault;
    const auto schema = own_schema(pack, path);
    if (!schema)
        return schema.error().message;
    if (!*schema)
        return std::nullopt;
    // (What was wrong before is no fault of the change.)
    std::vector<gp::data_fault> was;
    if (!gs::data_text_fault(path, before))
        was = gp::data_faults(**schema, json::parse(before));
    for (const auto& fault : gp::data_faults(**schema, json::parse(after)))
        if (std::ranges::find(was, fault) == was.end())
            return tr("own_data.not_as_schema", {path, place_of(fault), fault.what});
    return std::nullopt;
}

} // namespace starspeed::studio
