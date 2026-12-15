#include "project.hpp"
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <wincrypt.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <cmath>

using namespace studio;
using namespace winrt::Windows::Data::Json;
namespace fs=std::filesystem;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
std::wstring string(const JsonObject& j,const wchar_t* key){return std::wstring(j.GetNamedString(key));}
void field(JsonObject& j,const wchar_t* key,const std::wstring& v){j.Insert(key,JsonValue::CreateStringValue(v));}
void number(JsonObject& j,const wchar_t* key,unsigned v){j.Insert(key,JsonValue::CreateNumberValue(v));}
unsigned integer(const JsonObject& j,const wchar_t* key){
    double n=j.GetNamedNumber(key);
    check(n>=0 && n<=UINT_MAX && std::floor(n)==n,"Invalid integer");
    return unsigned(n);
}
JsonObject readJson(const Path& p){
    check(fs::file_size(p)<=65536,"Manifest too large");
    std::ifstream f(p,std::ios::binary);
    std::string s{std::istreambuf_iterator<char>(f),{}};
    if(s.compare(0,3,"\xef\xbb\xbf")==0)s.erase(0,3);
    return JsonObject::Parse(winrt::to_hstring(s));
}
void writeJson(const Path& path,const JsonObject& j){
    std::ofstream f(path,std::ios::binary);
    f<<winrt::to_string(j.Stringify())<<'\n';f.close();check(f.good(),"Cannot write manifest");
}
struct Hash {
    HCRYPTPROV provider=0;HCRYPTHASH hash=0;
    ~Hash(){if(hash)CryptDestroyHash(hash);if(provider)CryptReleaseContext(provider,0);}
};
std::wstring sha256(const Path& path){
    std::ifstream f(path,std::ios::binary);check(f.good(),"Cannot open WAV for SHA-256");
    Hash h;
    check(CryptAcquireContextW(&h.provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT) &&
          CryptCreateHash(h.provider,CALG_SHA_256,0,0,&h.hash),"SHA-256 initialization failed");
    char block[65536];
    while(f){f.read(block,sizeof block);check(CryptHashData(h.hash,(BYTE*)block,DWORD(f.gcount()),0),"SHA-256 read failed");}
    check(f.eof() && !f.bad(),"WAV read failed");
    BYTE bytes[32];DWORD size=sizeof bytes;check(CryptGetHashParam(h.hash,HP_HASHVAL,bytes,&size,0),"SHA-256 failed");
    std::wostringstream s;s<<std::hex<<std::setfill(L'0');for(auto b:bytes)s<<std::setw(2)<<unsigned(b);
    return s.str();
}
struct WaveInfo {unsigned tag=0,hz=0,ch=0,bits=0,block=0;uint32_t bytes=0;};
WaveInfo waveInfo(const Path& path){
    std::ifstream f(path,std::ios::binary);auto size=fs::file_size(path);
    auto word=[&](unsigned count){uint32_t n=0;f.read(reinterpret_cast<char*>(&n),count);check(f.good(),"Truncated WAV");return n;};
    auto tag=[&](){char s[4];f.read(s,4);check(f.good(),"Missing RIFF chunk");return std::string(s,4);};
    check(tag()=="RIFF","Expected RIFF WAV");uint64_t end=uint64_t(word(4))+8;
    check(end<=size && tag()=="WAVE","Invalid RIFF length or type");
    WaveInfo info;
    while(uint64_t(f.tellg())+8<=end){
        auto key=tag();auto length=word(4);uint64_t data=uint64_t(f.tellg()),next=data+length+(length&1);
        check(next<=end,"Invalid WAV chunk length");
        if(key=="fmt "){check(length>=16 && !info.tag,"Invalid WAV format");info.tag=word(2);info.ch=word(2);info.hz=word(4);word(4);info.block=word(2);info.bits=word(2);}
        if(key=="data"){check(!info.bytes,"Multiple data chunks");info.bytes=length;}
        f.seekg(std::streamoff(next));check(f.good(),"Invalid WAV chunk");
    }
    check(info.tag && info.ch && info.hz && info.block && info.bytes,"Incomplete WAV");
    return info;
}
JsonObject format(const WaveInfo& w){
    JsonObject f;number(f,L"formatTag",w.tag);number(f,L"sampleRate",w.hz);number(f,L"channels",w.ch);number(f,L"bitsPerSample",w.bits);return f;
}
JsonObject scope(const Project& p,const Exchange& x){
    JsonObject s;field(s,L"projectId",p.id);field(s,L"trackId",x.track);field(s,L"clipId",x.clip);
    field(s,L"sourceTakeId",x.source);field(s,L"versionId",x.parent);
    number(s,L"timelineStart",x.start);number(s,L"sourceOffset",x.offset);number(s,L"duration",x.length);
    field(s,L"unit",L"frame");number(s,L"timebaseHz",rate);
    field(s,L"sourceSha256",x.sourceHash);field(s,L"versionSha256",x.parentHash);field(s,L"fragmentSha256",x.fragmentHash);return s;
}
void matchScope(const JsonObject& s,const Project& p,const Exchange& x){
    auto expected=scope(p,x);
    for(auto item:expected){
        auto value=item.Value();
        if(value.ValueType()==JsonValueType::String)
            check(s.GetNamedString(item.Key())==value.GetString(),"Response scope ID, unit or hash mismatch");
        else check(s.GetNamedNumber(item.Key())==value.GetNumber(),"Response range or timebase mismatch");
    }
}
struct Stage {
    Path dir;
    explicit Stage(const Path& parent):dir(parent/(L".exchange-"+uuid())){check(fs::create_directory(dir),"Cannot stage local files");}
    ~Stage(){std::error_code ec;fs::remove_all(dir,ec);}
};
void request(Project& p,const Path& dest,const std::wstring& instruction){
    auto* c=p.selectedClip();
    check(c && p.tracks.at(p.selected).kind==Instrument::Audio,"Select an audio clip");
    check(p.cursor>=c->start && p.rangeEnd>p.cursor && p.rangeEnd<=c->end(),"Select a nonempty range inside the clip");
    check(!instruction.empty() && instruction.size()<=4096,"Instruction must contain 1..4096 characters");
    check(!fs::exists(dest) && p.exchanges.size()<65536,"Package already exists or project exchange limit reached");
    Stage tmp(dest.parent_path());Exchange x;
    x.request=uuid();x.track=p.tracks[p.selected].id;x.clip=c->id;x.source=c->source;x.parent=c->versionId();
    x.start=p.cursor;x.offset=c->offset+(p.cursor-c->start);x.length=p.rangeEnd-p.cursor;
    auto original=p.media(x.source),active=p.media(x.parent);auto pcm=Session::readTake(active);
    check((uint64_t(x.offset)+x.length)*channels<=pcm.size(),"Fragment exceeds source");
    auto first=pcm.begin()+size_t(x.offset)*channels;
    writeWave(tmp.dir/L"source.wav",{first,first+size_t(x.length)*channels});
    x.sourceHash=sha256(original);x.parentHash=x.parent==x.source?x.sourceHash:sha256(active);
    x.fragmentHash=sha256(tmp.dir/L"source.wav");
    JsonObject j;field(j,L"schema",L"maxstudio.mia.request/1");field(j,L"requestId",x.request);j.Insert(L"scope",scope(p,x));
    field(j,L"audioFile",L"source.wav");j.Insert(L"audioFormat",format(waveInfo(tmp.dir/L"source.wav")));
    j.Insert(L"sourceFormat",format(waveInfo(original)));field(j,L"appFxMode",L"dry");field(j,L"instruction",instruction);
    number(j,L"tempoBpm",120);field(j,L"meter",L"4/4");writeJson(tmp.dir/L"request.json",j);
    // Register before publishing. A crash can leave an unused receipt, never a usable half-package.
    p.exchanges.push_back(x);p.save();
    try{fs::rename(tmp.dir,dest);}catch(...){p.exchanges.pop_back();p.save();throw;}
    std::wcout<<L"request "<<x.request<<L"\n";
}
void apply(Project& p,const Path& folder){
    auto j=readJson(folder/L"response.json");
    check(string(j,L"schema")==L"maxstudio.mia.response/1" && string(j,L"status")==L"ready","Unsupported response or status");
    auto requestId=string(j,L"requestId"),version=string(j,L"newVersionId");
    auto it=std::find_if(p.exchanges.begin(),p.exchanges.end(),[&](const Exchange& x){return x.request==requestId;});
    check(it!=p.exchanges.end(),"Unknown request ID");
    const auto x=*it;matchScope(j.GetNamedObject(L"scope"),p,x);
    check(validId(version) && version!=x.source && version!=x.parent,"Invalid new version ID");
    check(string(j,L"audioFile")==L"processed.wav","Expected processed.wav");
    Stage staging(p.manifest.parent_path());auto path=staging.dir/L"input.wav";
    fs::copy_file(folder/L"processed.wav",path);auto f=waveInfo(path);auto declared=j.GetNamedObject(L"audioFormat");
    check(f.tag==1 && f.ch==channels && f.bits==16 && f.hz==rate && f.block==channels*2 &&
          uint64_t(f.bytes)==uint64_t(x.length)*f.block && integer(declared,L"formatTag")==f.tag &&
          integer(declared,L"sampleRate")==f.hz && integer(declared,L"channels")==f.ch &&
          integer(declared,L"bitsPerSample")==f.bits,"Response format or WAV duration mismatch");
    auto digest=sha256(path);check(digest==string(j,L"audioSha256"),"Processed WAV hash mismatch");
    if(!x.result.empty()){
        check(x.result==version && x.resultHash==digest,"Conflicting response for accepted request");
        std::wcout<<L"already applied "<<version<<L"\n";return;
    }
    auto track=std::find_if(p.tracks.begin(),p.tracks.end(),[&](const Track& t){return t.id==x.track;});
    check(track!=p.tracks.end() && track->kind==Instrument::Audio,"Track no longer exists");
    auto clip=std::find_if(track->clips.begin(),track->clips.end(),[&](const Clip& c){return c.id==x.clip;});
    check(clip!=track->clips.end() && clip->source==x.source && clip->versionId()==x.parent &&
          clip->start<=x.start && x.start+x.length<=clip->end() && clip->offset+(x.start-clip->start)==x.offset,
          "Request no longer matches clip or active version");
    auto source=p.media(x.source),parent=p.media(x.parent);
    check(sha256(source)==x.sourceHash && (x.source==x.parent || sha256(parent)==x.parentHash),"Source or parent version changed");
    auto pcm=Session::readTake(parent),segment=Session::readTake(path);
    check(segment.size()==size_t(x.length)*channels && (uint64_t(x.offset)+x.length)*channels<=pcm.size(),"Invalid decoded length");
    std::copy(segment.begin(),segment.end(),pcm.begin()+size_t(x.offset)*channels);
    auto target=p.media(version);
    auto distinct=[&](const std::wstring& id){return _wcsicmp(id.c_str(),version.c_str())!=0;};
    for(const auto& rec:p.exchanges)check(distinct(rec.result) && distinct(rec.source) && distinct(rec.parent),"Version ID already in use");
    for(const auto& t:p.tracks)for(const auto& c:t.clips)
        check(distinct(c.source) && distinct(c.versionId()),"Version ID collides with existing media");
    auto candidate=staging.dir/L"version.wav";writeWave(candidate,pcm);
    // Reuse a byte-identical orphan on retry after interruption between the WAV and project commits.
    if(fs::exists(target))check(sha256(target)==sha256(candidate),"Version filename collision");
    else fs::rename(candidate,target);
    p.acceptVersion(x.request,version,digest);std::wcout<<L"applied "<<version<<L"\n";
}
unsigned frame(const wchar_t* str){
    std::wstring s=str;check(!s.empty() && s.find_first_not_of(L"0123456789")==s.npos,"Expected frame number");
    auto n=std::stoull(s);check(n<=maxFrames,"Frame exceeds timeline");return unsigned(n);
}
}
int wmain(int argc,wchar_t** argv){
    try{
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        check(argc>=3,"Usage: MaxStudioExchange select PROJECT TRACK CLIP START LENGTH | request PROJECT NEW_FOLDER INSTRUCTION | apply PROJECT RESPONSE_FOLDER | undo PROJECT | render PROJECT NEW_WAV");
        auto p=Project::open(fs::absolute(argv[2]));std::wstring cmd=argv[1];
        if(cmd==L"select" && argc==7){
            auto t=std::find_if(p.tracks.begin(),p.tracks.end(),[&](const Track& t){return t.id==argv[3];});
            check(t!=p.tracks.end() && t->kind==Instrument::Audio,"Unknown audio track");
            p.selected=size_t(t-p.tracks.begin());p.secondary.clear();p.clipId=argv[4];auto* c=p.selectedClip();
            auto start=frame(argv[5]),length=frame(argv[6]);
            check(c && length && start>=c->start && uint64_t(start)+length<=c->end(),"Range outside clip");
            p.cursor=start;p.rangeEnd=start+length;p.save();
        }else if(cmd==L"request" && argc==5)request(p,fs::absolute(argv[3]),argv[4]);
        else if(cmd==L"apply" && argc==4)apply(p,fs::absolute(argv[3]));
        else if(cmd==L"undo" && argc==3){check(!p.versionUndo.empty(),"No active version change to undo");p.undo();}
        else if(cmd==L"render" && argc==4){
            auto path=fs::absolute(argv[3]);check(!fs::exists(path),"Choose a new render filename");
            Stage tmp(path.parent_path());auto wav=tmp.dir/L"render.wav";p.exportMix(wav);fs::rename(wav,path);
        }else throw std::runtime_error("Invalid command or argument count");
        return 0;
    }catch(const winrt::hresult_error& e){std::wcerr<<e.message().c_str()<<L"\n";}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';}
    return 1;
}
