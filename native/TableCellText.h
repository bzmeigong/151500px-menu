#pragma once
#include <algorithm>
#include <string_view>

namespace TableCellText {
inline int lines(std::string_view text){return 1+int(std::count(text.begin(),text.end(),'\n'));}
// These line boxes also determine the vector PDF baseline grid.
inline constexpr float lineHeight=1.2f;
inline float blockHeight(int count,float em){return count*em*lineHeight;}
}
