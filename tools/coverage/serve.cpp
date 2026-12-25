#include "serve.h"

#include "json_report.h"

#include <istream>
#include <ostream>
#include <stdexcept>

using Json = nlohmann::ordered_json;

namespace coverage {

void serve(const tob::GameData& data, std::istream& in, std::ostream& out, const std::string& version) {
    const Json::parser_callback_t depthLimit = [](int depth, Json::parse_event_t, Json&) {
        if (depth > kMaxDepth) throw std::runtime_error("nested too deep");
        return true;
    };
    for (std::string line; out && std::getline(in, line);) {
        if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
        Json answer = {{"id", nullptr}};
        try {
            const Json request = Json::parse(line, depthLimit);
            if (request.contains("id")) answer["id"] = request["id"];
            // The build with its keys sorted, as --json reads a file.
            const nlohmann::json build = request.at("build");
            answer["result"] = buildReport(data, build, version);
        } catch (const std::exception& e) {
            answer["error"] = e.what();
        }
        out << dumpReport(answer) << std::endl;
    }
}

} // namespace coverage
