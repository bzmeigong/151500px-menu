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
    std::vector<float> advances;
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
            glyphs.push_back(run->glyphIndices[i]);advances.push_back(run->glyphAdvances[i]);width+=run->glyphAdvances[i];
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*,FLOAT,FLOAT,const DWRITE_UNDERLINE*,IUnknown*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*,FLOAT,FLOAT,const DWRITE_STRIKETHROUGH*,IUnknown*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*,FLOAT,FLOAT,IDWriteInlineObject*,BOOL,BOOL,IUnknown*) override { return E_NOTIMPL; }
};

inline json glyphOutline(IDWriteFontFace3& face,UINT16 id,const DWRITE_FONT_METRICS& metrics){
    DWRITE_GLYPH_METRICS m{};
    if(!id||FAILED(face.GetDesignGlyphMetrics(&id,1,&m,FALSE)))
        throw std::runtime_error("font has no requested glyph");
    Outline outline;
    if(FAILED(face.GetGlyphRunOutline(1000.f,&id,nullptr,nullptr,1,FALSE,FALSE,&outline)))
        throw std::runtime_error("outline unavailable");
    return {{"width",1000.*m.advanceWidth/metrics.designUnitsPerEm},{"box",outline.box},
        {"path",outline.path()+(outline.alternate?"f*\n":"f\n")}};
}

inline json unicodeRuns(const json& chunks,bool kerning,IDWriteFontFace3& face,IDWriteFactory3& factory,
                        IDWriteTextFormat& format,const DWRITE_FONT_METRICS& metrics){
    if(!chunks.is_array()||chunks.size()>1024)throw std::runtime_error("unsupported run count");
    json glyphs=json::object(),positions=json::array();
    std::map<UINT32,UINT16> ids;
    size_t length=0;
    for(const auto& chunk:chunks){
        const auto codes=chunk.get<std::vector<UINT32>>();
        length+=codes.size();
        if(codes.empty()||length>20000)throw std::runtime_error("unsupported shape extent");
        std::wstring text;
        std::vector<UINT16> expected;
        for(UINT32 c:codes){
            if(c<32||c>0xffff||(c>=0xd800&&c<=0xdfff))throw std::runtime_error("unsupported codepoint");
            auto found=ids.find(c);
            if(found==ids.end()){
                UINT16 id=0;if(FAILED(face.GetGlyphIndices(&c,1,&id)))throw std::runtime_error("unavailable glyph");
                if(ids.size()>=1024)throw std::runtime_error("too many distinct glyphs");
                glyphs[std::to_string(c)]=glyphOutline(face,id,metrics);
                found=ids.emplace(c,id).first;
            }
            text.push_back(static_cast<wchar_t>(c));expected.push_back(found->second);
        }
        ComPtr<IDWriteTextLayout> layout;
        if(FAILED(factory.CreateTextLayout(text.data(),static_cast<UINT32>(text.size()),&format,25000000.f,4000.f,layout.GetAddressOf())))
            throw std::runtime_error("layout unavailable");
        if(kerning){
            ComPtr<IDWriteTextLayout1> shaped;
            DWRITE_TEXT_RANGE range{0,static_cast<UINT32>(text.size())};
            if(FAILED(layout.As(&shaped))||FAILED(shaped->SetPairKerning(TRUE,range)))
                throw std::runtime_error("font pair kerning unavailable");
        }
        PairRun capture(face);
        if(FAILED(layout->Draw(nullptr,&capture,0,0))||capture.glyphs!=expected)
            throw std::runtime_error("substitution or complex shaping needs a different renderer");
        positions.push_back(capture.advances);
    }
    UINT32 count=0;ComPtr<IDWriteFontFile> file;
    if(FAILED(face.GetFiles(&count,nullptr))||count!=1||FAILED(face.GetFiles(&count,file.GetAddressOf())))
        throw std::runtime_error("single local font file required");
    const void* key=nullptr;UINT32 bytes=0,lengthPath=0;ComPtr<IDWriteFontFileLoader> loader;ComPtr<IDWriteLocalFontFileLoader> local;
    if(FAILED(file->GetReferenceKey(&key,&bytes))||FAILED(file->GetLoader(loader.GetAddressOf()))||
            FAILED(loader.As(&local))||FAILED(local->GetFilePathLengthFromKey(key,bytes,&lengthPath))||!lengthPath||lengthPath>32767)
        throw std::runtime_error("font identity unavailable");
    std::wstring path(lengthPath+1,L'\0');
    if(FAILED(local->GetFilePathFromKey(key,bytes,path.data(),lengthPath+1)))throw std::runtime_error("font path unavailable");
    path.resize(lengthPath);
    BOOL hasGlyf=FALSE;const void* sfnt=nullptr;UINT32 tableSize=0;void* tableContext=nullptr;
    if(FAILED(face.TryGetFontTable(DWRITE_MAKE_OPENTYPE_TAG('g','l','y','f'),&sfnt,&tableSize,&tableContext,&hasGlyf)))
        throw std::runtime_error("font outline identity unavailable");
    if(tableContext)face.ReleaseFontTable(tableContext);
    return {{"glyphs",glyphs},{"positions",positions},{"pair_kerning",kerning},{"em",metrics.designUnitsPerEm},{"ascent",metrics.ascent},
            {"descent",metrics.descent},{"file",std::filesystem::path(path).u8string()},{"face_index",face.GetIndex()},{"truetype",bool(hasGlyf)}};
}

inline json read(const json& request){
    const auto name=request.at("font").get<std::string>();
    if(name.empty()||name.size()>128)throw std::runtime_error("unsupported font identity");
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
    if(request.contains("unicode_runs")){
        auto reply=unicodeRuns(request.at("unicode_runs"),request.value("pair_kerning",false),*face.Get(),*factory.Get(),*format.Get(),metrics);
        reply["font"]=name;reply["cap_height"]=metrics.capHeight;return reply;
    }
    const auto letters=request.at("letters").get<std::string>();
    const auto pairs=request.at("pairs").get<std::vector<std::string>>();
    if(letters.size()>95||pairs.size()>2048)throw std::runtime_error("unsupported input");
    std::map<char,UINT16> ids;std::map<char,double> widths;
    json glyphs=json::object(),kerning=json::object();
    for(const unsigned char ch:letters){
        if(ch<32||ch>126)throw std::runtime_error("unsupported character");
        UINT32 value=ch;UINT16 id=0;
        if(FAILED(face->GetGlyphIndices(&value,1,&id)))throw std::runtime_error("font has no requested glyph");
        const auto glyph=glyphOutline(*face.Get(),id,metrics);
        ids[ch]=id;widths[ch]=glyph.at("width").get<double>();glyphs[std::string(1,ch)]=glyph;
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
