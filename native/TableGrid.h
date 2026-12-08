#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace TableGrid {
inline constexpr int maxRows=24;
inline constexpr int maxColumns=12;
inline constexpr int maxCells=maxRows*maxColumns;
using Grid=std::vector<std::vector<std::string>>;
using ColumnWeights=std::array<int,maxColumns>;
using ColumnEdges=std::array<float,maxColumns+1>;

constexpr int index(int row,int column){return row*maxColumns+column;}
constexpr int row(int cell){return cell/maxColumns;}
constexpr int column(int cell){return cell%maxColumns;}

constexpr ColumnWeights defaultColumnWeights(){
    ColumnWeights weights{};
    for(auto& weight:weights)weight=1024;
    return weights;
}

inline bool valid(const Grid& grid){
    if(grid.empty() || grid.size()>maxRows)return false;
    const auto columns=grid.front().size();
    return columns>0 && columns<=maxColumns && std::all_of(grid.begin(),grid.end(),[columns](const auto& row){
        return row.size()==columns;
    });
}
}
