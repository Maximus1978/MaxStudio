#pragma once
#include "midi.hpp"
#include <memory>
#include <set>
#include <optional>
#include <array>
#include <functional>

namespace studio {
std::wstring uuid();
bool validId(const std::wstring& s);
std::wstring projectNameError(const std::wstring& name);
constexpr unsigned barFrames = MusicalTime{}.bar(); // Default-time fixtures.
struct Clip {
    std::wstring id, source;
    unsigned start=0, offset=0, length=0;
    // Envelope anchors are in source frames so slicing preserves the sounding envelope.
    unsigned envBegin=0, envEnd=0, fadeIn=0, fadeOut=0;
    unsigned captureSkip=0;
    std::vector<Note> notes;
    std::vector<std::wstring> origins;
    std::wstring activeVersion;
    unsigned captureLead=0; // Pre-roll used by this take, including legacy three-beat takes.
    const std::wstring& versionId() const {return activeVersion.empty()?source:activeVersion;}
    unsigned end() const { return start+length; }
};
Clip cropClip(Clip clip,Instrument kind,unsigned first,unsigned end);
enum class Effect { EQ, Compressor, Delay };
struct Slot {
    Effect type=Effect::EQ;
    bool bypass=false, bankB=false;
    std::array<int,2> amount{};
};
struct Channel {
    int db=0, pan=0;
    bool mute=false, solo=false;
    std::vector<Slot> fx;
};
struct MixUndo { std::wstring track; Channel before; };
struct Track {
    std::wstring id, name, input;
    std::vector<Clip> clips;
    Instrument kind=Instrument::Audio;
    unsigned sound=0;
    std::wstring port;
    Channel channel;
};
struct Exchange {
    std::wstring request,track,clip,source,parent;
    unsigned start=0,offset=0,length=0;
    std::wstring sourceHash,parentHash,fragmentHash;
    std::wstring result,resultHash;
};
enum class ClipCommand { Copy, Cut, Erase, Paste, Duplicate, Move, Split };
struct ClipItem { size_t lane; Instrument kind; Clip clip; };
enum class TrackEdit { Rename, Duplicate, Up, Down, Erase };
struct Arrangement {
    MusicalTime time;
    bool emptyStudio=false; // The single backing lane is available for the next Add Track.
    std::set<std::wstring> secondary;
    std::wstring noteEditId; // In-session history scope for the note editor.
    bool marked(const std::wstring& key) const {return key==clipId || secondary.count(key)!=0;}
    std::vector<Exchange> exchanges;
    std::wstring versionUndo;
    std::vector<Track> tracks;
    size_t selected=0;
    std::wstring clipId;
    unsigned cursor=0, rangeEnd=0;
    std::optional<MixUndo> mixUndo;
};
enum class Edit { Move, Left, Right, Split, FadeIn, FadeOut, Align };
struct Project : Arrangement {
    Path manifest;
    std::wstring id;
    std::shared_ptr<void> lock;
    static Project create(const Path& parent);
    static Project open(const Path& file,bool session=false);
    void beginSession(bool restoredDraft=false);
    void resumeDraft();
    void checkpoint();
    void publish();
    void discardSnapshot() const;
    Path recovery() const {auto file=manifest;file+=L".recovery";return file;}
    bool dirty() const {return changed;}
    bool restored=false, recoveryFailed=false;
    const Clip* patternConflict() const;
    void save() const;
    void saveAs(const Path& file);
    void saveNamed(const Path& parent,const std::wstring& name);
    bool draft=false;
    void stageTake(size_t index,const std::wstring& source,unsigned skip) const;
    Path finishTake(Session& session,size_t index,const std::wstring& source,unsigned skip);
    Path pending() const { auto p=manifest; p+=L".pending"; return p; }
    Path media(const std::wstring& source) const {return manifest.parent_path()/(source+L".wav");}
    void add(Instrument kind=Instrument::Audio);
    void addTrack(Track track,bool reuseEmpty);
    void editTrack(size_t lane,TrackEdit command,std::wstring name={});
    void newPattern();
    bool hasAudioClips() const;
    void setTempo(unsigned bpm);
    void setSound(unsigned index);
    void setNotes(std::vector<Note> notes);
    void importMidi(const Path& file);
    void midiTake(unsigned first,unsigned end,const std::vector<Note>& notes,bool replace);
    std::vector<int16_t> renderPattern(const Clip& clip,Instrument kind,unsigned sound) const;
    const Clip* selectedClip() const;
    void selectClip(size_t lane,const std::wstring& key,bool toggle=false);
    std::string clipError(ClipCommand command,int laneDelta=0,int64_t timeDelta=0) const;
    void arrangeClips(ClipCommand command,int laneDelta=0,int64_t timeDelta=0);
    void edit(Edit action,unsigned position);
    void importWave(const Path& file);
    void placeTake(size_t index,const std::wstring& source,unsigned skip,unsigned frames);
    void undo(bool redo=false);
    bool canUndo(bool redo=false) const;
    bool canUndoNotes(bool redo) const;
    std::vector<int16_t> mix(int exclude=-1,unsigned from=0) const;
    unsigned duration() const;
    void acceptVersion(const std::wstring& request,const std::wstring& version,const std::wstring& hash);
    void setChannel(size_t index,Channel channel);
    void setChannel(Channel channel){setChannel(selected,std::move(channel));}
    void exportMix(const Path& path) const;
private:
    // The headless tools commit synchronously. Interactive edits write a recovery copy.
    std::wstring document(bool position) const;
    void preserveRejectedSnapshot();
    void loadUndoHistory();
    std::wstring savedContent;
    bool interactive=false,changed=false;
    std::vector<ClipItem> clipboard;
    std::vector<ClipItem> markedClips() const;
    std::vector<Arrangement> past,future;
    void commit(Arrangement next,bool mixer=false,bool noteEdit=false);
};
bool recoverWave(const Path& destination);
void writeWave(const Path& path,const std::vector<int16_t>& pcm);
}
