#include <cassert>
#include <iostream>
#include <string_view>
#include "../native/TableClipboard.h"

int main(){
    using namespace TableGrid;
    Grid grid(maxRows,std::vector<std::string>(maxColumns,"保留"));
    grid[1][1]="第一行\n第二行";
    grid[1][2]="a,\"b\"";
    grid[2][1]="中文";
    grid[2][2]="";
    const auto original=grid;
    constexpr auto range=between(index(2,2),index(1,1));
    static_assert(range.valid(maxRows,maxColumns) && range.multiple());
    static_assert(range.top==1 && range.left==1 && range.bottom==3 && range.right==3);
    static_assert(!between(-1,index(0,0)).valid(maxRows,maxColumns));
    static_assert(!between(index(0,0),maxCells).valid(maxRows,maxColumns));

    const auto rows=copyRange(grid,railRange(true,0,maxRows,maxColumns));
    const auto columns=copyRange(grid,railRange(false,maxColumns-1,maxRows,maxColumns));
    assert(rows.size()==1 && rows.front().size()==maxColumns && rows.front()==original.front());
    assert(columns.size()==maxRows && columns.front()==Grid::value_type{"保留"});
    const Grid expected={{"第一行\n第二行","a,\"b\""},{"中文",""}};
    const auto block=copyRange(grid,range);
    assert(block==expected);
    const auto tsv=TableClipboard::encode(block);
    assert(tsv=="\"第一行\n第二行\"\t\"a,\"\"b\"\"\"\r\n中文\t");
    assert(TableClipboard::parse(tsv,maxRows,maxColumns).rows==expected && grid==original);

    assert(clearRange(grid,range) && !clearRange(grid,range));
    for(int row=0;row<maxRows;++row)for(int column=0;column<maxColumns;++column)
        assert(grid[row][column]==(range.containsRow(row) && range.containsColumn(column)?"":original[row][column]));
    const auto cleared=grid;
    const Range outside={0,0,maxRows+1,maxColumns};
    const Grid ragged={{"a","b"},{"c"}};
    assert(copyRange(grid,outside).empty() && !clearRange(grid,outside) && grid==cleared);
    assert(copyRange(ragged,range).empty());
    std::cout<<"Table range 24x12 bounds, axis/rectangle selection, quoted TSV, and scoped clear passed.\n";
}
