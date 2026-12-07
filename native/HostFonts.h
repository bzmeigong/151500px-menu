#pragma once

// Keep glyph ranges alive through ImGui shutdown: the atlas holds their pointers.
class HostFontAtlas {
    ImGuiIO& io;
    std::string font;
    ImVector<ImWchar> glyphs, supplementaryGlyphs;
    std::filesystem::path fontFolder, extensionFont, extensionGFont;

    static std::string utf8(const std::filesystem::path& path) {
        return path.u8string();
    }

public:
    explicit HostFontAtlas(ImGuiIO& io) : io(io) {
        wchar_t windowsPath[MAX_PATH];
        GetWindowsDirectoryW(windowsPath,MAX_PATH);
        const auto fontPath=std::wstring(windowsPath)+L"/Fonts/msyh.ttc";
        const int size=WideCharToMultiByte(CP_UTF8,0,fontPath.c_str(),-1,nullptr,0,nullptr,nullptr);
        font.resize(size);
        WideCharToMultiByte(CP_UTF8,0,fontPath.c_str(),-1,font.data(),size,nullptr,nullptr);
        requiredGlyphs.AddRanges(io.Fonts->GetGlyphRangesDefault());
        for (ImWchar c:menuStaticGlyphs) requiredGlyphs.AddChar(c);
        wchar_t executable[MAX_PATH]{};
        GetModuleFileNameW(nullptr,executable,MAX_PATH);
        fontFolder=std::filesystem::path(executable).parent_path()/L"fonts";
        const auto windowsFonts=std::filesystem::path(windowsPath)/L"Fonts";
        extensionFont=windowsFonts/L"simsunb.ttf";
        extensionGFont=windowsFonts/L"SimsunExtG.ttf";
    }

    void load() {
        const ULONGLONG fontStart=GetTickCount64();
        io.FontDefault=nullptr;
        io.Fonts->Clear();
        glyphs.clear();requiredGlyphs.BuildRanges(&glyphs);
        supplementaryGlyphs.clear();
        for(const ImWchar* range=glyphs.Data;range[0];range+=2){
            if(range[1]<=0xffff)continue;
            supplementaryGlyphs.push_back(std::max<ImWchar>(range[0],0x10000));
            supplementaryGlyphs.push_back(range[1]);
        }
        if(!supplementaryGlyphs.empty())supplementaryGlyphs.push_back(0);
        auto inter=utf8(fontFolder/L"Inter.ttf"),cjk=utf8(fontFolder/L"NotoSansCJK.otf");
        for (int index=0;index<int(std::size(menuFontEms));++index) {
            const float em=menuFontEms[index];
            if (std::filesystem::exists(fontFolder/L"Inter.ttf") && std::filesystem::exists(fontFolder/L"NotoSansCJK.otf")) {
                // stb_truetype sizes by ascent-descent; Blender/FreeType sizes by
                // em. Convert hhea metrics; apply monitor DPI exactly once.
                menuFonts[index]=io.Fonts->AddFontFromFileTTF(inter.c_str(),std::floor(em*scale*(2478.f/2048.f)));
                ImFontConfig merge;merge.MergeMode=true;
                io.Fonts->AddFontFromFileTTF(cjk.c_str(),std::floor(em*scale*1.448f),&merge,glyphs.Data);
            } else {
                menuFonts[index]=io.Fonts->AddFontFromFileTTF(font.c_str(),std::floor(em*scale),nullptr,glyphs.Data);
                if (!menuFonts[index]) menuFonts[index]=io.Fonts->AddFontDefault();
            }
            if(!supplementaryGlyphs.empty()){
                ImFontConfig merge;merge.MergeMode=true;
                for(const auto& fallback:{extensionFont,extensionGFont}){
                    if(std::filesystem::exists(fallback))
                        io.Fonts->AddFontFromFileTTF(utf8(fallback).c_str(),std::floor(em*scale),&merge,supplementaryGlyphs.Data);
                }
            }
        }
        // Preload the same bounded glyph set before opening, including all PS sizes.
        for(auto* cached:menuFonts) {
            auto* baked=cached->GetFontBaked(cached->LegacySize);
            for(const ImWchar* range=glyphs.Data;range[0];range+=2)
                for(unsigned c=range[0];c<=range[1];++c)baked->FindGlyph(static_cast<ImWchar>(c));
        }
        // Build CPU glyph data explicitly. GPU creation can fail before its
        // implicit font build (e.g. a removed device); NewFrame must never
        // receive the cleared, unbuilt atlas in that case.
        if (!io.Fonts->Build() || !io.Fonts->IsBuilt())
            throw std::runtime_error("Unable to build menu font atlas");
        fontDirty=false;
        ++fontBuilds;io.FontDefault=menuFont(MenuTextRole::Body);
        std::cerr<<"Font atlas prepared: semantic cached sizes, "<<(GetTickCount64()-fontStart)<<" ms, "
                 <<io.Fonts->TexData->Width<<"x"<<io.Fonts->TexData->Height<<", builds="<<fontBuilds<<"\n";
    }
};
