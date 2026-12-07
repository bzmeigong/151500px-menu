#pragma once

// Clipboard interchange preserves line breaks inside quoted cells. Parse only cells
// that fit the schema, but recognize delimiters and escaped quotes throughout.
namespace TableClipboard {
using Grid=std::vector<std::vector<std::string>>;
struct Block {
    Grid rows;
    size_t columns=0;
    bool clipped=false;
};
inline Block parse(std::string_view text,size_t maxRows,size_t maxColumns){
    Block block;
    size_t row=0,column=0,characters=0;
    bool quoted=false,atStart=true;
    std::string cell;
    const auto finishCell=[&]{
        if(row<maxRows && column<maxColumns){
            if(block.rows.size()==row)block.rows.emplace_back();
            block.rows[row].push_back(std::move(cell));
            block.columns=std::max(block.columns,column+1);
        }else block.clipped=true;
        cell.clear();characters=0;atStart=true;++column;
    };
    const char delimiter=text.find('\t')==text.npos && text.find(',')!=text.npos &&
        text.find_first_of("\r\n")!=text.npos?',':'\t';
    for(size_t i=0;i<text.size();){
        char c=text[i++];
        if(c=='"'){
            if(quoted && i<text.size() && text[i]=='"')++i;
            else if(quoted || atStart){quoted=!quoted;atStart=false;continue;}
        }else if(!quoted && c==delimiter){finishCell();continue;}
        else if(c=='\r' || c=='\n'){
            if(c=='\r' && i<text.size() && text[i]=='\n')++i;
            if(!quoted){finishCell();++row;column=0;if(i==text.size())return block;continue;}
            c='\n';
        }
        atStart=false;
        const bool starts=(static_cast<unsigned char>(c)&0xc0)!=0x80;
        if(starts)++characters;
        if(characters>128)block.clipped=true;
        else if(row<maxRows && column<maxColumns)cell+=(c!='\n' && static_cast<unsigned char>(c)<32)?' ':c;
    }
    finishCell();
    return block;
}
inline std::string encode(const Grid& grid){
    std::string result;
    for(size_t r=0;r<grid.size();++r){
        if(r)result+="\r\n";
        for(size_t c=0;c<grid[r].size();++c){
            if(c)result+='\t';
            const auto& value=grid[r][c];
            const bool quote=value.find_first_of(",\t\r\n\"")!=value.npos;
            if(quote)result+='"';
            for(char ch:value){result+=ch;if(ch=='"')result+=ch;}
            if(quote)result+='"';
        }
    }
    return result;
}
}
