#pragma once
#include <Windows.h>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

// Bind persistent UI preferences, never runtime pointers or connection state.
class IniSettings {
public:
    explicit IniSettings(std::wstring path):path_(std::move(path)){
        WIN32_FILE_ATTRIBUTE_DATA info{};
        missingAtOpen_=GetFileAttributesExW(path_.c_str(),GetFileExInfoStandard,&info)==0||
            (info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0||
            (info.nFileSizeHigh==0&&info.nFileSizeLow==0);
    }
    void Bind(const wchar_t* section,const wchar_t* key,bool& value){
        const auto text=Read(section,key,value?L"1":L"0");
        if(text==L"0"||text==L"1")value=text==L"1";
        Add(section,key,[&value]{return value?std::wstring(L"1"):std::wstring(L"0");});
    }
    void Bind(const wchar_t* section,const wchar_t* key,float& value,float low,float high){
        const auto text=Read(section,key,std::to_wstring(value));wchar_t* end{};
        const auto parsed=std::wcstof(text.c_str(),&end);
        if(end!=text.c_str()&&*end==0&&std::isfinite(parsed))value=std::clamp(parsed,low,high);
        Add(section,key,[&value]{return std::to_wstring(value);});
    }
    void Bind(const wchar_t* section,const wchar_t* key,unsigned& value,unsigned low,unsigned high){
        const auto text=Read(section,key,std::to_wstring(value));wchar_t* end{};
        errno=0;const auto parsed=std::wcstoul(text.c_str(),&end,10);
        if(end!=text.c_str()&&*end==0&&errno==0&&parsed<=0xffffffffUL)
            value=std::clamp(static_cast<unsigned>(parsed),low,high);
        Add(section,key,[&value]{return std::to_wstring(value);});
    }
    void Bind(const wchar_t* section,const wchar_t* key,int& value,int low,int high){
        const auto text=Read(section,key,std::to_wstring(value));wchar_t* end{};
        errno=0;const auto parsed=std::wcstol(text.c_str(),&end,10);
        if(end!=text.c_str()&&*end==0&&errno==0)
            value=std::clamp(static_cast<int>(parsed),low,high);
        Add(section,key,[&value]{return std::to_wstring(value);});
    }
    void BindText(const wchar_t* section,const wchar_t* key,char* value,size_t capacity){
        if(!capacity)return;
        const auto text=Read(section,key,Wide(value));
        const auto bytes=Utf8(text);
        size_t length=std::min(bytes.size(),capacity-1);
        while(length<bytes.size()&&length&&(static_cast<unsigned char>(bytes[length])&0xc0)==0x80)--length;
        std::copy_n(bytes.data(),length,value);value[length]=0;
        Add(section,key,[value]{return Wide(value);});
    }
    bool SaveChanged(){
        bool ok=true;
        for(auto& entry:entries_){
            const auto value=entry.get();if(value==entry.saved)continue;
            if(WritePrivateProfileStringW(entry.section.c_str(),entry.key.c_str(),value.c_str(),path_.c_str()))entry.saved=value;
            else ok=false;
        }
        return ok;
    }
    // Creates a complete default config when panel.ini was missing or empty at startup.
    bool WriteDefaultsIfMissing(){
        if(!missingAtOpen_)return true;
        bool ok=true;
        for(auto& entry:entries_){
            const auto value=entry.get();
            if(WritePrivateProfileStringW(entry.section.c_str(),entry.key.c_str(),value.c_str(),path_.c_str()))
                entry.saved=value;
            else
                ok=false;
        }
        if(ok)missingAtOpen_=false;
        return ok;
    }
    // Shutdown/disconnect can disable workers without changing his preferences.
    void AcceptCurrent(){for(auto& entry:entries_)entry.saved=entry.get();}
private:
    struct Entry {std::wstring section,key,saved;std::function<std::wstring()> get;};
    std::wstring path_;
    bool missingAtOpen_{};
    std::vector<Entry> entries_;
    void Add(const wchar_t* section,const wchar_t* key,std::function<std::wstring()> get){
        entries_.push_back({section,key,get(),std::move(get)});
    }
    std::wstring Read(const wchar_t* section,const wchar_t* key,const std::wstring& fallback)const{
        wchar_t buffer[4096]{};GetPrivateProfileStringW(section,key,fallback.c_str(),buffer,4096,path_.c_str());return buffer;
    }
    static std::wstring Wide(const char* text){
        const auto length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,nullptr,0);
        if(!length)return {};
        std::wstring value(size_t(length),L'\0');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,value.data(),length);
        value.pop_back();return value;
    }
    static std::string Utf8(const std::wstring& text){
        if(text.empty())return {};
        const auto length=WideCharToMultiByte(CP_UTF8,0,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
        std::string value(size_t(length),'\0');WideCharToMultiByte(CP_UTF8,0,text.data(),int(text.size()),value.data(),length,nullptr,nullptr);return value;
    }
};
