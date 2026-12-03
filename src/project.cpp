#include "project.hpp"
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <set>

namespace studio {
std::wstring uuid() {
    GUID guid{};
    if (FAILED(CoCreateGuid(&guid))) throw std::runtime_error("Cannot create UUID");
    wchar_t text[40]{};
    StringFromGUID2(guid,text,40);
    return std::wstring(text+1,36);
}
static void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
static bool validId(const std::wstring& s) {
    GUID g{};
    return s.size()==36 && SUCCEEDED(CLSIDFromString((L"{"+s+L"}").c_str(),&g));
}
static void lockProject(Project& p) {
    auto file = p.manifest;
    file += L".lock";
    HANDLE h = CreateFileW(file.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    require(h!=INVALID_HANDLE_VALUE,"Project is busy or read-only");
    p.lock = std::shared_ptr<void>(h,CloseHandle);
}
void Project::add() {
    require(tracks.size()<2,"Two tracks per project");
    tracks.push_back({uuid(),tracks.empty()?L"Ритм":L"Соло",L"",L"",0});
}
Project Project::create(const Path& parent) {
    Project p;
    p.id=uuid();
    p.manifest=parent/p.id/L"Studio.maxstudio";
    std::filesystem::create_directories(p.manifest.parent_path());
    lockProject(p);
    p.add();
    p.save();
    return p;
}
void Project::save() const {
    // UTF-8 quoted strings preserve device IDs, names and relative media identities.
    std::wostringstream text;
    text << L"MAXSTUDIO 1 " << id << L" " << tracks.size() << L"\n";
    for (const auto& t:tracks)
        text << t.id << L" " << std::quoted(t.name) << L" " << std::quoted(t.input)
             << L" " << std::quoted(t.source) << L" " << t.skip << L"\n";
    auto value=text.str();
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
    require(n>0,"Invalid project text");
    std::string bytes(n,0);
    WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),bytes.data(),n,nullptr,nullptr);
    Path temp=manifest; temp+=L".tmp";
    std::ofstream f(temp,std::ios::binary|std::ios::trunc);
    f.write(bytes.data(),bytes.size()); f.close();
    require(f.good() && MoveFileExW(temp.c_str(),manifest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH),"Cannot commit project manifest");
}
void Project::stageTake(size_t index,const std::wstring& source,unsigned skip) const {
    Project next=*this;
    next.tracks.at(index).source=source;
    next.tracks.at(index).skip=skip;
    next.manifest=pending();
    next.save();
}
Path Project::finishTake(Session& session,size_t index,const std::wstring& source,unsigned skip) {
    auto wav=session.stopRecording();
    if ((std::filesystem::file_size(wav)-44)/4<=skip) {
        std::filesystem::remove(pending());
        throw std::runtime_error("Stopped during count-in; raw WAV kept, previous take retained");
    }
    auto& t=tracks.at(index);
    t.source=source;
    t.skip=skip;
    commitTake();
    return wav;
}
void Project::commitTake() {
    save();
    std::filesystem::remove(pending());
}
void Project::saveAs(const Path& file) {
    if (file==manifest || (std::filesystem::exists(file) && std::filesystem::equivalent(file,manifest))) { save(); return; }
    require(!std::filesystem::exists(file),"Choose a new project filename");
    Project next=*this;
    next.manifest=file;
    lockProject(next);
    for (auto& t:tracks) {
        if(t.source.empty()) continue;
        auto name=t.source+L".wav";
        auto src=manifest.parent_path()/name, dst=file.parent_path()/name;
        if (src!=dst) std::filesystem::copy_file(src,dst);
    }
    next.save();
    *this=std::move(next);
}
static Project readManifest(const Path& file,bool recovery) {
    Project p;
    p.manifest=file;
    require(std::filesystem::file_size(file)<65536,"Invalid manifest size");
    std::ifstream f(file,std::ios::binary);
    std::string bytes{std::istreambuf_iterator<char>(f),{}};
    std::wistringstream in(wide(bytes.c_str()));
    std::wstring magic;
    int version=0,count=0;
    in >> magic >> version >> p.id >> count;
    require(magic==L"MAXSTUDIO" && version==1 && validId(p.id) && count>=1 && count<=2,"Invalid project header");
    std::set<std::wstring> ids;
    for (int i=0;i<count;++i) {
        Track t;
        in >> t.id >> std::quoted(t.name) >> std::quoted(t.input) >> std::quoted(t.source) >> t.skip;
        require(in.good() && validId(t.id) && ids.insert(t.id).second && t.skip<=rate*3 &&
                (t.source.empty() || validId(t.source)), "Invalid track");
        if (!t.source.empty()) {
            auto wav=file.parent_path()/(t.source+L".wav");
            if(recovery && !std::filesystem::exists(wav) && !recoverWave(wav)) return {};
            require(std::filesystem::is_regular_file(wav),"Missing source WAV; restore project folder");
        }
        p.tracks.push_back(std::move(t));
    }
    return p;
}
Project Project::open(const Path& file) {
    Project p;
    p.manifest=file; lockProject(p);
    auto original=readManifest(file,false);
    if(std::filesystem::exists(p.pending())) {
        auto recovered=readManifest(p.pending(),true);
        if (!recovered.id.empty()) {
            require(recovered.id==original.id,"Recovery project ID mismatch");
            original=std::move(recovered);
        }
        original.manifest=file;
        original.commitTake();
    }
    original.lock=std::move(p.lock);
    return original;
}
std::vector<int16_t> Project::mix(int exclude) const {
    std::vector<int16_t> result;
    for (size_t i=0;i<tracks.size();++i) {
        const auto& t=tracks[i];
        if (static_cast<int>(i)==exclude || t.source.empty()) continue;
        auto pcm=Session::readTake(manifest.parent_path()/(t.source+L".wav"));
        size_t begin=std::min(pcm.size(),size_t(t.skip)*channels);
        auto length=pcm.size()-begin;
        result.resize(std::max(result.size(),length));
        for (size_t j=0;j<length;++j)
            result[j]=static_cast<int16_t>(std::clamp(int(result[j])+int(pcm[begin+j]),-32768,32767));
    }
    return result;
}
void Project::exportMix(const Path& path) const {
    for (const auto& entry:std::filesystem::directory_iterator(manifest.parent_path())) {
        if (entry.path().extension()==L".wav" && validId(entry.path().stem().wstring()) &&
            std::filesystem::exists(path) && std::filesystem::equivalent(path,entry.path()))
            throw std::runtime_error("Choose a new file; original source is protected");
    }
    require(path.extension()==L".wav","Choose a .wav export file");
    auto pcm=mix();
    require(!pcm.empty(),"Empty project");
    Path temp=path.parent_path()/(uuid()+L".tmp");
    writeWave(temp,pcm);
    require(MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH),"Cannot commit exported WAV");
}
}
