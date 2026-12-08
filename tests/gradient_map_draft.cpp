#include "../native/vendor/json/json.hpp"
using Json = nlohmann::json;
#include "../native/GradientMapDraft.h"

#include <cassert>
#include <limits>

int main() {
    const Json open{{"map_mode",true},{"map_generation",27}};
    assert(GradientMapDraft::generation(open) == 27);
    for (const auto& value : {Json(-1), Json(0), Json(9.5), Json("27"), Json(9007199254740992ULL)})
        assert(GradientMapDraft::generation({{"map_mode",true},{"map_generation",value}}) == 0);
    assert(GradientMapDraft::generation({{"map_mode",false},{"map_generation",27}}) == 0);
    assert(GradientMapDraft::generation({{"map_generation",27}}) == 0);

    const Json original = {
        {"revision","map-1"},
        {"fill",{{"kind","gradient"},{"reverse",false},
                 {"stops",Json::array({{{"location",0},{"midpoint",50},{"source","userStop"},
                                        {"rgb",Json::array({22,44,96})}},
                                       {{"location",4096},{"midpoint",50},{"source","userStop"},
                                        {"rgb",Json::array({244,216,138})}}})},
                 {"opacity_stops",Json::array()}}},
        {"stroke",{{"enabled",false}}},
    };
    assert(GradientMapDraft::valid(original));
    auto edited=original,expected=original;
    assert(GradientMapDraft::setEndpointColor(edited,0,{220,44,96}));
    expected["fill"]["stops"][0]["rgb"]={220,44,96};
    assert(edited == expected);
    assert(GradientMapDraft::setEndpointColor(edited,1,{244,192,138}));
    expected["fill"]["stops"][1]["rgb"]={244,192,138};
    assert(edited == expected);
    assert(!GradientMapDraft::setEndpointColor(edited,1,{244,192,138}));
    assert(!GradientMapDraft::setEndpointColor(edited,2,{0,0,0}));
    assert(!GradientMapDraft::setEndpointColor(edited,0,{256,0,0}));
    assert(!GradientMapDraft::setEndpointColor(edited,0,{0,std::numeric_limits<double>::quiet_NaN(),0}));
    assert(edited == expected);
    edited["fill"]["stops"][1]["location"]=4000;
    assert(!GradientMapDraft::valid(edited));
    edited=original;
    edited["fill"]["stops"][1]["midpoint"]="50";
    assert(!GradientMapDraft::valid(edited));
    edited=original;
    edited["fill"]["stops"][0]["native"]={{"model","gray"}};
    assert(!GradientMapDraft::valid(edited));
    edited=original;
    edited["fill"]["stops"].push_back(edited["fill"]["stops"][0]);
    assert(!GradientMapDraft::valid(edited));
}
