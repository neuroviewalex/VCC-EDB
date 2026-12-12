#include "../FD502/playlistimport.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace fs=std::filesystem;
void check(bool ok,const char* message) {
    if (!ok) throw std::runtime_error(message);
}
int main(int argc,char** argv) {
    if (argc!=2) return 2;
    const fs::path root=argv[1];
    fs::create_directories(root/"nested"/"deep");
    auto make=[](const fs::path& p) { std::ofstream out(p,std::ios::binary); out<<"fixture"; if (!out) throw std::runtime_error("fixture"); };
    make(root/"z.dsk");
    make(root/"nested"/"a.DSK");
    make(root/"nested"/"deep"/"intro.dsk");
    make(root/"ignored.txt");
    fs::create_directory(root/"directory.dsk");
    check(CreateHardLinkW((root/"nested"/"alias.dsk").c_str(),(root/"z.dsk").c_str(),nullptr)!=FALSE,"hard link fixture");
    const std::vector<std::string> existing{fdimport::normalized(root/"z.dsk").string()};
    const auto flat=fdimport::scan(root,false,{});
    check(flat.found==1 && flat.additions.size()==1,"nonrecursive");
    const auto deep=fdimport::scan(root,true,existing);
    check(deep.found==4 && deep.duplicates==2 && deep.additions.size()==2,"recursive, hardlink dedup");
    check(fs::path(deep.additions[0]).filename()=="a.DSK" &&
          fs::path(deep.additions[1]).filename()=="intro.dsk","deterministic nested sort");
    const auto repeat=fdimport::scan(root,true,existing);
    check(repeat.additions==deep.additions,"repeat ordering");
    std::vector<std::string> almostFull(254);
    almostFull[0]=existing[0];
    const auto capped=fdimport::scan(root,true,almostFull);
    check(capped.additions.size()==1 && capped.overLimit==1 && capped.duplicates==2,"255 slots");
    check(almostFull.size()==254 && almostFull[1].empty(),"draft unchanged");
    bool rejected=false;
    try { (void)fdimport::scan(root/"absent",true,existing); }
    catch (const fs::filesystem_error&) { rejected=true; }
    check(rejected,"missing directory");
    std::cout<<"PASS production recursive import scanner: nesting, case, hardlink identity, deterministic ordering, capacity and failure isolation\n";
}
