#pragma once

#include <cmath>
#include <cstdint>

namespace GradientMapDraft {

inline std::uint64_t generation(const Json& state) {
    constexpr std::uint64_t maxExactInteger = 9007199254740991ULL;
    if (!state.is_object() || !state.contains("map_mode") || state["map_mode"] != true ||
        !state.contains("map_generation") || !state["map_generation"].is_number_integer()) return 0;
    const auto value = state["map_generation"].get<std::uint64_t>();
    return value > 0 && value <= maxExactInteger ? value : 0;
}

inline bool validRgb(const Json& rgb) {
    if (!rgb.is_array() || rgb.size() != 3) return false;
    for (const auto& part : rgb) {
        if (!part.is_number()) return false;
        const auto value = part.get<double>();
        if (!std::isfinite(value) || value < 0 || value > 255) return false;
    }
    return true;
}

inline bool valid(const Json& draft) {
    if (!draft.is_object() || !draft.contains("fill")) return false;
    const auto& fill = draft.at("fill");
    if (!fill.is_object() || !fill.contains("kind") || fill.at("kind") != "gradient" ||
        !fill.contains("stops") || (fill.contains("reverse") && !fill.at("reverse").is_boolean())) return false;
    const auto& stops = fill.at("stops");
    if (!stops.is_array() || stops.size() != 2) return false;
    for (int i = 0; i < 2; ++i) {
        const auto& stop = stops[i];
        if (!stop.is_object() || !stop.contains("location") || !stop.at("location").is_number_integer() ||
            stop.at("location") != i * 4096 || stop.contains("native") ||
            !stop.contains("rgb") || !validRgb(stop.at("rgb")) ||
            (stop.contains("midpoint") && (!stop.at("midpoint").is_number_integer() ||
                 stop.at("midpoint") < 0 || stop.at("midpoint") > 100))) return false;
    }
    return true;
}

inline bool setEndpointColor(Json& draft, int index, const Json& rgb) {
    if (index < 0 || index > 1 || !valid(draft) || !validRgb(rgb)) return false;
    auto& previous = draft.at("fill").at("stops")[index].at("rgb");
    if (previous == rgb) return false;
    previous = rgb;
    return true;
}

} // namespace GradientMapDraft
