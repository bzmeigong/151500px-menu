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

    static_assert(TableGrid::index(0,8)!=TableGrid::index(1,0));
    static_assert(TableGrid::row(TableGrid::maxCells-1)==TableGrid::maxRows-1);
    static_assert(TableGrid::column(TableGrid::maxCells-1)==TableGrid::maxColumns-1);
    Grid maximum(TableGrid::maxRows,std::vector<std::string>(TableGrid::maxColumns));
    maximum.front()[8]="Beyond the old edge";
    maximum.back().back()="Last\nCell";
    assert(TableGrid::valid(maximum));
    const auto encoded=TableClipboard::encode(maximum);
    const auto full=TableClipboard::parse(encoded,TableGrid::maxRows,TableGrid::maxColumns);
    assert(full.rows==maximum && !full.clipped);
    const auto remaining=TableClipboard::parse(encoded,TableGrid::maxRows-1,TableGrid::maxColumns-1);
    assert(remaining.clipped && remaining.rows.size()==TableGrid::maxRows-1 && remaining.columns==TableGrid::maxColumns-1);
    maximum.back().push_back("overflow");
    assert(!TableGrid::valid(maximum));
}
