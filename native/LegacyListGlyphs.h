#pragma once

#include "FontSampleRaster.h"
#include "vendor/json/json.hpp"
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace LegacyListGlyphs {
using nlohmann::json;
using Microsoft::WRL::ComPtr;

class Outline final : public ID2D1SimplifiedGeometrySink {
    std::ostringstream data;
    void point(D2D1_POINT_2F p) {
        if(!seen){box={p.x,p.y,p.x,p.y};seen=true;}
        box[0]=std::min(box[0],p.x);box[1]=std::min(box[1],p.y);
        box[2]=std::max(box[2],p.x);box[3]=std::max(box[3],p.y);
        data << p.x << ' ' << p.y << ' ';
    }
public:
    bool alternate=false,seen=false;
    std::array<float,4> box{};
    Outline() { data << std::fixed << std::setprecision(4); }
    std::string path() const { return data.str(); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** result) override {
        if(id==__uuidof(IUnknown)||id==__uuidof(ID2D1SimplifiedGeometrySink)){*result=this;return S_OK;}
        *result=nullptr;return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    void STDMETHODCALLTYPE SetFillMode(D2D1_FILL_MODE mode) override { alternate=mode==D2D1_FILL_MODE_ALTERNATE; }
    void STDMETHODCALLTYPE SetSegmentFlags(D2D1_PATH_SEGMENT) override {}
    void STDMETHODCALLTYPE BeginFigure(D2D1_POINT_2F p,D2D1_FIGURE_BEGIN) override { point(p);data<<"m\n"; }
    void STDMETHODCALLTYPE AddLines(const D2D1_POINT_2F* p,UINT n) override {
        for(UINT i=0;i<n;++i){point(p[i]);data<<"l\n";}
    }
    void STDMETHODCALLTYPE AddBeziers(const D2D1_BEZIER_SEGMENT* b,UINT n) override {
        for(UINT i=0;i<n;++i){point(b[i].point1);point(b[i].point2);point(b[i].point3);data<<"c\n";}
    }
    void STDMETHODCALLTYPE EndFigure(D2D1_FIGURE_END end) override {
        if(end==D2D1_FIGURE_END_CLOSED)data<<"h\n";
    }
    HRESULT STDMETHODCALLTYPE Close() override { return S_OK; }
};

class PairRun final : public IDWriteTextRenderer {
    ComPtr<IDWriteFontFaceReference> expected;
public:
    std::vector<UINT16> glyphs;
    float width=0;
    explicit PairRun(IDWriteFontFace3& face) { face.GetFontFaceReference(expected.GetAddressOf()); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** result) override {
        if(id==__uuidof(IUnknown)||id==__uuidof(IDWritePixelSnapping)||id==__uuidof(IDWriteTextRenderer)){
            *result=this;return S_OK;
        }
        *result=nullptr;return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*,BOOL* disabled) override { *disabled=TRUE;return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*,DWRITE_MATRIX* m) override { *m={1,0,0,1,0,0};return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*,FLOAT* value) override { *value=1;return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*,FLOAT,FLOAT,DWRITE_MEASURING_MODE,
        const DWRITE_GLYPH_RUN* run,const DWRITE_GLYPH_RUN_DESCRIPTION*,IUnknown*) override {
        ComPtr<IDWriteFontFace3> physical;ComPtr<IDWriteFontFaceReference> ref;
        if(!expected || FAILED(run->fontFace->QueryInterface(IID_PPV_ARGS(physical.GetAddressOf()))) ||
            FAILED(physical->GetFontFaceReference(ref.GetAddressOf())) || !expected->Equals(ref.Get()) ||
            run->isSideways||run->bidiLevel!=0||!run->glyphAdvances)return E_FAIL;
        for(UINT32 i=0;i<run->glyphCount;++i){
            if(run->glyphOffsets && (std::abs(run->glyphOffsets[i].advanceOffset)>.02f ||
                                     std::abs(run->glyphOffsets[i].ascenderOffset)>.02f))return E_FAIL;
            glyphs.push_back(run->glyphIndices[i]);width+=run->glyphAdvances[i];
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*,FLOAT,FLOAT,const DWRITE_UNDERLINE*,IUnknown*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*,FLOAT,FLOAT,const DWRITE_STRIKETHROUGH*,IUnknown*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*,FLOAT,FLOAT,IDWriteInlineObject*,BOOL,BOOL,IUnknown*) override { return E_NOTIMPL; }
};

inline json read(const json& request){
    const auto name=request.at("font").get<std::string>();
    const auto letters=request.at("letters").get<std::string>();
    const auto pairs=request.at("pairs").get<std::vector<std::string>>();
    if(name.empty()||name.size()>128||letters.size()>95||pairs.size()>2048)throw std::runtime_error("unsupported input");
    const auto directory=std::filesystem::u8path(request.at("directory").get<std::string>());
    FontSampleRaster lookup;
    ComPtr<IDWriteFontFace3> face;ComPtr<IDWriteFactory3> factory;ComPtr<IDWriteTextFormat> format;
    if(!lookup.outlineFace(std::wstring(name.begin(),name.end()),directory,face,factory,format))
        throw std::runtime_error("exact font not available");
    const void* os2=nullptr;void* context=nullptr;UINT32 bytes=0;BOOL exists=FALSE;
    if(FAILED(face->TryGetFontTable(DWRITE_MAKE_OPENTYPE_TAG('O','S','/','2'),&os2,&bytes,&context,&exists)))
        throw std::runtime_error("font embedding rights unavailable");
    const auto* table=static_cast<const unsigned char*>(os2);
    const UINT16 rights=exists&&bytes>=10?(UINT16(table[8])<<8)|table[9]:0xffff;
    if(context)face->ReleaseFontTable(context);
    if(rights&0x0302)throw std::runtime_error("font does not permit subset vector embedding");
    DWRITE_FONT_METRICS metrics{};static_cast<IDWriteFontFace*>(face.Get())->GetMetrics(&metrics);
    std::map<char,UINT16> ids;std::map<char,double> widths;
    json glyphs=json::object(),kerning=json::object();
    for(const unsigned char ch:letters){
        if(ch<32||ch>126)throw std::runtime_error("unsupported character");
        UINT32 value=ch;UINT16 id=0;DWRITE_GLYPH_METRICS m{};
        if(FAILED(face->GetGlyphIndices(&value,1,&id))||!id||FAILED(face->GetDesignGlyphMetrics(&id,1,&m,FALSE)))
            throw std::runtime_error("font has no requested glyph");
        Outline outline;
        if(FAILED(face->GetGlyphRunOutline(1000.f,&id,nullptr,nullptr,1,FALSE,FALSE,&outline)))
            throw std::runtime_error("outline unavailable");
        ids[ch]=id;widths[ch]=1000.*m.advanceWidth/metrics.designUnitsPerEm;
        glyphs[std::string(1,ch)]={{"width",widths[ch]},{"box",outline.box},{"path",outline.path()+(outline.alternate?"f*\n":"f\n")}};
    }
    for(const auto& pair:pairs){
        if(pair.size()!=2||!ids.count(pair[0])||!ids.count(pair[1]))throw std::runtime_error("invalid pair");
        std::wstring text(pair.begin(),pair.end());ComPtr<IDWriteTextLayout> layout;
        if(FAILED(factory->CreateTextLayout(text.data(),2,format.Get(),10000.f,4000.f,layout.GetAddressOf())))
            throw std::runtime_error("font layout unavailable");
        PairRun captured(*face.Get());
        if(SUCCEEDED(layout->Draw(nullptr,&captured,0,0)) && captured.glyphs==std::vector<UINT16>{ids[pair[0]],ids[pair[1]]})
            kerning[pair]=widths[pair[0]]+widths[pair[1]]-captured.width;
    }
    return {{"font",name},{"glyphs",glyphs},{"pairs",kerning}};
}

inline int run(){
    try{
        std::string input;char ch=0;
        while(input.size()<=65536 && std::cin.get(ch) && ch!='\n')input.push_back(ch);
        if(input.size()>65536)return 2;
        const auto value=read(json::parse(input));
        std::cout<<value.dump()<<std::endl;
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 3;}
}
}
