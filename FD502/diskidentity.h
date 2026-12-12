#pragma once
#include <Windows.h>
#include <filesystem>
#include <string>
namespace fdidentity {
inline bool valid(HANDLE h) { return h && h!=INVALID_HANDLE_VALUE; }
inline std::string normalize(const std::string& path) {
    if (path.empty() || path[0]=='*') return path;
    try {
        auto p=std::filesystem::absolute(std::filesystem::path(path)).lexically_normal();
        p.make_preferred();
        auto s=p.string();
        if (s.size()<MAX_PATH && std::filesystem::path(s).native()==p.native()) return s;
    } catch (...) {}
    return path;
}
inline bool samePath(const std::string& a,const std::string& b) {
    return !a.empty() && !b.empty() &&
        (_stricmp(a.c_str(),b.c_str())==0 || _stricmp(normalize(a).c_str(),normalize(b).c_str())==0);
}
inline HANDLE metadata(const std::string& path) {
    if (path.empty() || path[0]=='*') return INVALID_HANDLE_VALUE;
    return CreateFileA(path.c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
}
inline bool sameHandle(HANDLE a,HANDLE b) {
    BY_HANDLE_FILE_INFORMATION x{},y{};
    return valid(a) && valid(b) && GetFileInformationByHandle(a,&x) &&
        GetFileInformationByHandle(b,&y) &&
        (x.nFileIndexHigh || x.nFileIndexLow) &&
        x.dwVolumeSerialNumber==y.dwVolumeSerialNumber &&
        x.nFileIndexHigh==y.nFileIndexHigh && x.nFileIndexLow==y.nFileIndexLow;
}
inline bool mountedMatches(HANDLE mounted,const std::string& name,const std::string& path) {
    if (!valid(mounted)) return false;
    if (samePath(name,path)) return true;
    HANDLE h=metadata(path);
    const bool same=sameHandle(mounted,h);
    if (valid(h)) CloseHandle(h);
    return same;
}
inline bool sameFile(const std::string& a,const std::string& b) {
    if (samePath(a,b)) return true;
    HANDLE x=metadata(a),y=metadata(b);
    const bool same=sameHandle(x,y);
    if (valid(x)) CloseHandle(x);
    if (valid(y)) CloseHandle(y);
    return same;
}
}
