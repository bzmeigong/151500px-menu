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

inline int railItem(const float* edges,int count,float coordinate){
    if(coordinate<edges[0] || !(coordinate<edges[count]))return -1;
    return int(std::upper_bound(edges,edges+count+1,coordinate)-edges)-1;
}

inline int railInsertion(const float* edges,int count,float coordinate){
    const int item=railItem(edges,count,coordinate);
    if(item<0)return -1;
    const float center=(edges[item]+edges[item+1])*.5f;
    return item+(coordinate>=center);
}

constexpr bool canReorder(int source,int destination,int count,bool pinnedHeader){
    return source>=0 && source<count && destination>=0 && destination<count && source!=destination &&
        (!pinnedHeader || (source>0 && destination>0));
}

template<class Sequence>
void moveItem(Sequence& items,int source,int destination){
    const auto first=items.begin();
    if(source<destination)std::rotate(first+source,first+source+1,first+destination+1);
    else std::rotate(first+destination,first+source,first+source+1);
}

constexpr int movedIndex(int index,int source,int destination){
    if(index==source)return destination;
    if(source<index && index<=destination)return index-1;
    if(destination<=index && index<source)return index+1;
    return index;
}

inline bool valid(const Grid& grid){
    if(grid.empty() || grid.size()>maxRows)return false;
    const auto columns=grid.front().size();
    return columns>0 && columns<=maxColumns && std::all_of(grid.begin(),grid.end(),[columns](const auto& row){
        return row.size()==columns;
    });
}
}
