#pragma once
#include "diskidentity.h"
#include <algorithm>
#include <vector>
#include <set>
#include <tuple>
#include <system_error>

namespace fdimport {
namespace fs=std::filesystem;
struct Result {
    std::vector<std::string> additions;
    size_t found=0,duplicates=0,overLimit=0,unsupported=0;
};
inline fs::path normalized(const fs::path& p) {
    auto out=fs::absolute(p).lexically_normal();
    out.make_preferred();
    return out;
}
using FileId=std::tuple<DWORD,DWORD,DWORD>;
inline bool identity(const std::string& path,FileId& id) {
    auto h=fdidentity::metadata(path);
    if (!fdidentity::valid(h)) return false;
    BY_HANDLE_FILE_INFORMATION info{};
    const bool ok=GetFileInformationByHandle(h,&info)!=FALSE &&
        (info.nFileIndexHigh || info.nFileIndexLow);
    CloseHandle(h);
    if (ok) id=FileId(info.dwVolumeSerialNumber,info.nFileIndexHigh,info.nFileIndexLow);
    return ok;
}
inline int comparePath(const fs::path& a,const fs::path& b) {
    return CompareStringW(LOCALE_INVARIANT,NORM_IGNORECASE,a.c_str(),-1,b.c_str(),-1);
}
// Production folder scanner returns a draft, without changing mounts or INI.
inline Result scan(const fs::path& input,bool recursive,const std::vector<std::string>& existing) {
    Result result;
    const auto folder=normalized(input);
    std::vector<fs::path> files;
    auto consider=[&](const fs::directory_entry& entry) {
        if (_wcsicmp(entry.path().extension().c_str(),L".dsk")==0 &&
            entry.is_regular_file()) files.push_back(normalized(entry.path()));
    };
    if (recursive) {
        for (fs::recursive_directory_iterator it(folder),end;it!=end;++it) {
            DWORD attrs=GetFileAttributesW(it->path().c_str());
            if (attrs==INVALID_FILE_ATTRIBUTES)
                throw fs::filesystem_error("Cannot inspect directory",it->path(),
                    std::error_code(static_cast<int>(GetLastError()),std::system_category()));
            if ((attrs&FILE_ATTRIBUTE_DIRECTORY)&&(attrs&FILE_ATTRIBUTE_REPARSE_POINT))
                it.disable_recursion_pending();
            consider(*it);
        }
    } else {
        for (const auto& entry:fs::directory_iterator(folder)) consider(entry);
    }
    std::sort(files.begin(),files.end(),[](const fs::path& a,const fs::path& b) {
        const int order=comparePath(a,b);
        return order==CSTR_LESS_THAN || ((order==CSTR_EQUAL || !order)&&a.native()<b.native());
    });
    result.found=files.size();
    std::vector<fs::path> known;
    std::set<FileId> identities;
    for (const auto& entry:existing) {
        if (entry.empty()) continue;
        try { known.push_back(normalized(fs::path(entry))); }
        catch (const fs::filesystem_error&) {}
        FileId id;
        if (identity(entry,id)) identities.insert(id);
    }
    for (const auto& disk:files) {
        std::string path;
        try {
            path=disk.string();
            if (path.size()>=MAX_PATH || fs::path(path).native()!=disk.native()) {
                ++result.unsupported; continue;
            }
        } catch (const fs::filesystem_error&) {
            ++result.unsupported; continue;
        }
        FileId id;
        const bool hasId=identity(path,id);
        if ((hasId && identities.count(id)) ||
            std::any_of(known.begin(),known.end(),[&](const fs::path& p){return comparePath(p,disk)==CSTR_EQUAL;})) {
            ++result.duplicates; continue;
        }
        if (existing.size()+result.additions.size()>=255) {
            ++result.overLimit; continue;
        }
        known.push_back(disk);
        if (hasId) identities.insert(id);
        result.additions.push_back(std::move(path));
    }
    return result;
}
}
