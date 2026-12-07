#include <cassert>
#include <string>
#include <string_view>
#include <vector>
#include "../native/TableClipboard.h"
#include "../native/TableCellText.h"

int main(){
    using TableClipboard::Grid;
    const Grid cells{{"\nA\n\"B\"\n", "C,D"}, {"E", "F\nG"}};
    const auto serialized=TableClipboard::encode(cells);
    const auto roundTrip=TableClipboard::parse(serialized,12,8);
    assert(roundTrip.rows==cells);
    assert(!roundTrip.clipped);
    const Grid windows={{"A\nB\nC", "X"}, {"Next", "Y"}};
    assert(TableClipboard::parse("\"A\r\nB\rC\"\tX\r\nNext\tY\r\n",12,8).rows==windows);
    const Grid csv={{"A\nB", "C"}, {"D", "E"}};
    assert(TableClipboard::parse("\"A\nB\",C\nD,E",12,8).rows==csv);
    const auto truncated=TableClipboard::parse("\""+std::string(128,'\n')+"Q\"",12,8);
    assert(truncated.clipped && truncated.rows==Grid{{std::string(128,'\n')}});
    assert(TableCellText::lines("")==1 && TableCellText::lines("\nA\n\nB\n")==5);
}
