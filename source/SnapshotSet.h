#pragma once
#include "PresetValidation.h"
#include <algorithm>
#include <array>
#include <vector>

namespace SuzEQ
{
// Processor-owned. ValueTree payloads stay private and are replaced, never
// edited in place. Host state and UI commands are serialized outside the DSP.
class SnapshotSet
{
    using Tree = juce::ValueTree;
    using Text = juce::String;
public:
    struct Pair { Text key, label; char heard; };
    enum class Tag { none, coral, gold, mint, blue, violet };
    enum class Group { duplicate, lock, unlock, remove };
private:
    struct Slot
    {
        char id;
        Text name, origin;
        Tree sound;
        bool locked = false, modified = false;
        Tag tag = Tag::none;
    };
    struct State
    {
        std::vector<Slot> slots;
        char active = 'A';
        Text comparison = "AB";
        std::vector<Pair> pairs;
        std::array<Text,3> toolbar;
    };

    SnapshotSet(juce::AudioProcessorValueTreeState& parameters, const State& view)
        : layout(parameters), current(view) {}

public:
    explicit SnapshotSet(juce::AudioProcessorValueTreeState& parameters)
        : layout(parameters)
    {
        const auto initial = clean(parameters.copyState());
        jassert(initial.isValid());
        reset(initial);
    }

    int size() const { return int(current.slots.size()); }
    // A view for painting or saving never needs the edit history.
    SnapshotSet view() const { return SnapshotSet(layout,current); }
    char active() const { return current.active; }
    Text comparison() const { return current.comparison; }
    char side(int i) const { return char(current.comparison[i]); }
    const auto& pairs() const { return current.pairs; }
    const auto& toolbar() const { return current.toolbar; }
    const Pair* saved(const Text& key) const
    {
        for (auto& pair : pairs()) if (pair.key == key) return &pair;
        return nullptr;
    }
    Text title(char id) const
    {
        auto text = name(id);
        if (text.isEmpty()) text = origin(id);
        return text.isEmpty() ? "Snapshot " + letter(id) : text;
    }
    Text pairTitle(const Text& key) const
    {
        auto* p = saved(key);
        if (p && p->label.isNotEmpty()) return p->label;
        return key.length()==2 ? title(char(key[0]))+" / "+title(char(key[1])) : Text();
    }
    bool assign(int i, char id)
    {
        if ((i!=0 && i!=1) || !contains(id) || id==side(1-i)) return false;
        current.comparison = current.comparison.replaceSection(i,1,letter(id));
        return select(id);
    }
    bool recallPair(const Text& key)
    {
        auto* p = saved(key);
        if (!p) return false;
        current.comparison = key;
        return select(p->heard);
    }
    bool savePair()
    {
        if (saved(comparison())) return false;
        checkpoint("Save pair "+comparison());
        current.pairs.insert(current.pairs.begin(), Pair{comparison(),{},active()});
        return true;
    }
    bool renamePair(const Text& key, const Text& label)
    {
        if (!validLabel(label)) return false;
        for (auto& p : current.pairs)
            if (p.key == key)
            {
                if (p.label != label) { checkpoint("Rename pair "+key+"   "+label); p.label=label; }
                return true;
            }
        return false;
    }
    bool removePair(const Text& key)
    {
        if (!saved(key)) return false;
        checkpoint("Remove pair "+key);
        for (auto& k : current.toolbar) if (k==key) k.clear();
        auto& v=current.pairs;
        v.erase(std::find_if(v.begin(),v.end(),[&](auto& p){return p.key==key;}));
        return true;
    }
    bool pinPair(const Text& key, int index)
    {
        if (index < 0 || index >= 3 || (!key.isEmpty() && !saved(key))) return false;
        auto& t = current.toolbar;
        if (t[size_t(index)]==key || (key.isNotEmpty() && std::find(t.begin(),t.end(),key)!=t.end())) return false;
        checkpoint(key.isEmpty()?"Unpin pair":"Pin pair "+key);
        t[size_t(index)]=key;
        return true;
    }
    bool movePin(int from,int to)
    {
        if (from<0 || from>2 || to<0 || to>2 || from==to || toolbar()[size_t(from)].isEmpty()) return false;
        checkpoint("Move shortcut");
        auto& t=current.toolbar;
        for (int step=to>from?1:-1;from!=to;from+=step)
            std::swap(t[size_t(from)],t[size_t(from+step)]);
        return true;
    }
    bool contains(char id) const { return find(id) != nullptr; }
    Text name(char id) const { auto* s = find(id); return s ? s->name : Text(); }
    Text origin(char id) const { auto* s = find(id); return s ? s->origin : Text(); }
    bool locked(char id) const { auto* s = find(id); return s && s->locked; }
    Tag tag(char id) const { auto* s = find(id); return s ? s->tag : Tag::none; }

    // Order and colour belong to the letter, including when its sound is locked.
    bool moveSlot(char id, int direction)
    {
        if (direction!=-1 && direction!=1) return false;
        for (int i=0;i<size();++i)
            if (idAt(i)==id)
            {
                if (i+direction<0 || i+direction>=size()) return false;
                checkpoint("Move "+letter(id),false,true);
                std::swap(current.slots[size_t(i)],current.slots[size_t(i+direction)]);
                return true;
            }
        return false;
    }

    bool setTag(const Text& ids, Tag value)
    {
        if (value<Tag::none || value>Tag::violet || ids.length()>size()
            || !ids.containsOnly("ABCDEFGHIJKLMNOPQRSTUVWXYZ")) return false;
        bool changed=false;
        for (auto c : ids)
        {
            if (!contains(char(c))) return false;
            changed |= tag(char(c))!=value;
        }
        if (!changed) return false;
        checkpoint("Color "+ids,false,true);
        for (auto c : ids) at(char(c)).tag=value;
        return true;
    }

    bool modified(char id) const { auto* s = find(id); return s && s->modified; }
    char idAt(int index) const { return current.slots.at(size_t(index)).id; }
    char nextFree() const
    {
        for (char c = 'A'; c <= 'Z'; ++c) if (!contains(c)) return c;
        return 0;
    }
    bool markSaved(char id, const Text& preset)
    {
        if (!contains(id) || !validLabel(preset)) return false;
        at(id).origin = preset;
        at(id).modified = false;
        return true;
    }

    // Only the sound can become a preset or be applied to the live APVTS.
    Tree sound(char id) const
    {
        if (auto* s = find(id)) return s->sound.createCopy();
        return {};
    }

    bool select(char id)
    {
        if (!contains(id)) return false;
        if (id!=side(0) && id!=side(1)) return assign(active()==side(0)?1:0,id);
        current.active = id;
        for (auto& p : current.pairs) if (p.key==current.comparison) p.heard=id;
        return true;
    }

    // Synchronise a completed user edit before switching. Automation playback
    // must not be interpreted as a user edit by the caller.
    bool capture(const Tree& edited, bool remember = true)
    {
        auto& slot = at(active());
        if (slot.locked) return false;
        auto next = clean(edited);
        if (!next.isValid()) return false;
        if (slot.sound.isEquivalentTo(next)) return true;
        const bool changed = differs(slot.sound, next, &layout);
        if (remember && changed) checkpoint(parameterLabel(slot.sound,next),true);
        slot.modified |= changed;
        slot.sound = next;
        return true;
    }

    bool duplicate(char source)
    {
        auto* s = find(source);
        return s && append(s->sound, s->origin, s->modified);
    }

    // Validate the entire selection before publishing any change. Never delete
    // a listening slot, saved pair or shortcut as a side effect of a group edit.
    Text removalBlock(char id) const
    {
        if (!contains(id)) return "Missing snapshot";
        if (locked(id)) return letter(id)+" is locked";
        if (comparison().containsChar(id)) return letter(id)+" is in comparison";
        for (auto& pair:pairs())
            if (pair.key.containsChar(id)) return letter(id)+" is in a saved pair";
        return {};
    }

    bool editGroup(const Text& ids, Group op)
    {
        const int n=ids.length();
        if (!n || n>size() || !ids.containsOnly("ABCDEFGHIJKLMNOPQRSTUVWXYZ")
            || (op==Group::duplicate && n>26-size())) return false;
        int selected=0, unlocked=0;
        for (auto& slot:current.slots)
            if (ids.containsChar(slot.id))
            {
                if (op==Group::remove && removalBlock(slot.id).isNotEmpty()) return false;
                ++selected;
                if (!slot.locked) ++unlocked;
            }
        if (selected!=n || (op==Group::lock && !unlocked) || (op==Group::unlock && unlocked)) return false;
        auto next=current.slots;
        if (op==Group::duplicate)
        {
            char freeId='A';
            for (auto slot:current.slots)
                if (ids.containsChar(slot.id))
                {
                    while (contains(freeId)) ++freeId;
                    slot.id=freeId++;
                    slot.locked=false;
                    next.push_back(std::move(slot));
                }
        }
        else if (op==Group::remove)
            next.erase(std::remove_if(next.begin(),next.end(),[&](const Slot& s)
                {return ids.containsChar(s.id);}),next.end());
        else if (op==Group::lock || op==Group::unlock)
        {
            for (auto& slot:next) if (ids.containsChar(slot.id)) slot.locked=op==Group::lock;
        }
        else return false;
        checkpoint((op==Group::duplicate ? "Duplicate " : op==Group::remove ? "Remove " :
                    op==Group::lock ? "Lock " : "Unlock ")+ids);
        history.back().group=true;
        current.slots.swap(next);
        return true;
    }

    bool addPreset(const Tree& state, const Text& preset)
    {
        return append(clean(state), preset);
    }

    bool replace(char target, const Tree& state, const Text& preset)
    {
        return replaceSound(target, state, preset, false);
    }

    bool copyTo(char source, char target)
    {
        if (source == target || !contains(source)) return false;
        const auto& from = at(source);
        return replaceSound(target, from.sound, from.origin, from.modified);
    }

    bool flat(char id, const Tree& defaults)
    {
        if (!contains(id) || locked(id)) return false;
        auto next = clean(defaults);
        if (!next.isValid()) return false;
        const auto& original = at(id).sound;
        next.removeProperty("dspRevision", nullptr);
        next.removeProperty("directStart", nullptr);
        next.removeProperty("cleanStart", nullptr);
        if (original.hasProperty("cleanStart"))
            next.setProperty("cleanStart",original["cleanStart"],nullptr);
        next.removeProperty("satBlend", nullptr);
        if (original.hasProperty("satBlend"))
            next.setProperty("satBlend", 1, nullptr);
        if (original.hasProperty("directStart"))
            next.setProperty("directStart", original["directStart"], nullptr);
        if (original.hasProperty("dspRevision"))
            next.setProperty("dspRevision", original["dspRevision"], nullptr);
        return replace(id, next, "Flat");
    }

    bool rename(char id, const Text& label)
    {
        if (!contains(id) || locked(id) || !validLabel(label)) return false;
        if (at(id).name == label) return true;
        checkpoint("Rename "+letter(id)+"   "+label);
        at(id).name = label;
        return true;
    }

    bool lock(char id, bool enabled)
    {
        if (!contains(id) || locked(id) == enabled) return false;
        checkpoint((enabled?"Lock ":"Unlock ")+letter(id));
        at(id).locked = enabled;
        return true;
    }

    bool remove(char id)
    {
        if (size() <= 2 || locked(id) || !contains(id)) return false;
        checkpoint("Remove "+letter(id));
        auto& slots = current.slots;
        auto it = std::find_if(slots.begin(), slots.end(), [id](auto& s) { return s.id == id; });
        it = slots.erase(it);
        if (id == active()) current.active = (it == slots.end() ? slots.back() : *it).id;
        auto& v=current.pairs;
        v.erase(std::remove_if(v.begin(),v.end(),[id](auto& p){return p.key.containsChar(id);}),v.end());
        for (auto& k : current.toolbar) if (k.containsChar(id)) k.clear();
        if (current.comparison.containsChar(id))
        {
            const int index=side(0)==id?0:1;
            char replacement=active();
            if (side(1-index)==replacement)
                replacement=idAt(idAt(0)==active()?1:0);
            current.comparison=current.comparison.replaceSection(index,1,letter(replacement));
            select(active());
        }
        return true;
    }

    struct History
    {
        int position=0, total=0;
        unsigned version=0;
        Text undo,redo;
        juce::StringArray labels;
    };
    History timeline(bool list=false) const
    {
        History h;
        h.position=cursor;
        h.total=int(history.size());
        h.version=version;
        if (cursor) h.undo=history[size_t(cursor-1)].label;
        if (cursor<h.total) h.redo=history[size_t(cursor)].label;
        if (list)
        {
            h.labels.add(trimmed?"Earlier settings":"Initial settings");
            for (const auto& step:history) h.labels.add(step.label);
        }
        return h;
    }
    bool nextUndoIsParameter() const { return cursor && history[size_t(cursor-1)].parameter; }
    bool undo(bool snapshotOnly=false)
    {
        return !(snapshotOnly && nextUndoIsParameter()) && jump(cursor-1,version);
    }
    bool redo() { return jump(cursor+1,version); }

    // Each entry holds the opposite side of the edit. Move the cursor in
    // memory, then let editSnapshots publish only the final sound.
    bool jump(int target,unsigned expected,bool* reload=nullptr)
    {
        if (target<0 || target>int(history.size()) || target==cursor || expected!=version) return false;
        while (cursor!=target)
        {
            auto& step=history[size_t(cursor<target ? cursor++ : --cursor)];
            const char previous=active();
            if (step.presentation || step.group)
            {
                auto next=step.state.slots;
                for (auto& s:next)
                    if (auto* now=find(s.id))
                    {
                        const auto tag=s.tag;
                        const bool lock=s.locked;
                        s=*now;
                        if (step.presentation) s.tag=tag;
                        if (step.group) s.locked=lock;
                    }
                auto pair=current.comparison;
                auto heard=active();
                current.slots.swap(next);
                step.state.slots.swap(next);
                if (!contains(side(0)) || !contains(side(1)))
                {
                    current.comparison=step.state.comparison;
                    select(contains(active()) && comparison().containsChar(active()) ? active() : step.state.active);
                }
                step.state.comparison=pair;
                step.state.active=heard;
            }
            else std::swap(current,step.state);
            if (reload && (previous!=active() || (!step.parameter && !step.presentation && !step.group)))
                *reload=true;
        }
        ++version;
        return true;
    }

    static bool differs(const Tree& a, const Tree& b,
                        juce::AudioProcessorValueTreeState* recalledLayout = nullptr)
    {
        if (a["bandChannels"]!=b["bandChannels"] || int(a["dspRevision"]) != int(b["dspRevision"]) ||
            int(a["satBlend"]) != int(b["satBlend"]) ||
            int(a["cleanStart"]) != int(b["cleanStart"]) ||
            int(a["directStart"]) != int(b["directStart"]) ||
            a.getNumChildren() != b.getNumChildren()) return true;
        for (int i=0; i<a.getNumChildren(); ++i)
        {
            auto x=a.getChild(i), y=b.getChild(i);
            if (x["id"] != y["id"]) return true;
            const auto stored = float(x["value"]), live = float(y["value"]);
            if (juce::approximatelyEqual(stored, live)) continue;
            // A decimal in a preset may come back slightly different after
            // JUCE maps it through the parameter's normalised range. Accept
            // only that exact round trip, never an extra tolerance in dB.
            auto* p = recalledLayout ? recalledLayout->getParameter(x["id"].toString()) : nullptr;
            if (!p || live != p->convertFrom0to1(p->convertTo0to1(stored))) return true;
        }
        return false;
    }

    // Project representation. The root is authoritative for the active
    // sound. Do not duplicate it inside the collection or put the collection in presets.
    Tree project() const
    {
        auto root = sound(active());
        Tree list("Snapshots");
        list.setProperty("version", 1, nullptr);
        list.setProperty("active", letter(active()), nullptr);
        // Optional attributes keep the v1 slot structure readable by older versions.
        list.setProperty("compare", comparison(), nullptr);
        Text keys;
        for (const auto& pair : pairs())
        {
            keys += pair.key + letter(pair.heard);
            if (pair.label.isNotEmpty()) list.setProperty(juce::Identifier("name"+pair.key),pair.label,nullptr);
        }
        if (keys.isNotEmpty()) list.setProperty("pairs",keys,nullptr);
        for (int i=0;i<3;++i)
            if (toolbar()[size_t(i)].isNotEmpty())
                list.setProperty(juce::Identifier("pin"+Text(i)),toolbar()[size_t(i)],nullptr);
        for (const auto& slot : current.slots)
        {
            Tree item("Slot");
            item.setProperty("id", letter(slot.id), nullptr);
            item.setProperty("name", slot.name, nullptr);
            item.setProperty("origin", slot.origin, nullptr);
            item.setProperty("locked", slot.locked ? 1 : 0, nullptr);
            if (slot.modified) item.setProperty("modified", 1, nullptr);
            if (slot.tag!=Tag::none) item.setProperty("color", int(slot.tag), nullptr);
            if (slot.id != active()) item.addChild(slot.sound.createCopy(), -1, nullptr);
            list.addChild(item, -1, nullptr);
        }
        root.addChild(list, -1, nullptr);
        return root;
    }

    // An old project seeds A and B. A malformed collection cannot partially
    // replace the previous one. The caller handles routing and oversampling.
    bool restore(const Tree& projectState, bool* repairedLinks = nullptr)
    {
        if (repairedLinks) *repairedLinks=false;
        auto root = projectState.createCopy();
        auto list = root.getChildWithName("Snapshots");
        if (list.isValid()) root.removeChild(list, nullptr);
        auto loaded = clean(root);
        if (!loaded.isValid()) return false;
        if (!list.isValid()) { reset(loaded); return true; }
        if (list["version"].toString() != "1" || list.getNumChildren() < 2
            || list.getNumChildren() > 26) return false;
        State candidate;
        candidate.active = parseLetter(list["active"].toString());
        bool haveActive = false;
        for (auto item : list)
        {
            const char id = parseLetter(item["id"].toString());
            const bool isActive = id == candidate.active;
            auto label = item["name"].toString();
            auto preset = item["origin"].toString();
            auto flag = item["locked"].toString();
            auto dirty = item.getProperty("modified", 0).toString();
            if (dirty != "0" && dirty != "1") return false;
            if (!item.hasType("Slot") || !id || !validLabel(label) || !validLabel(preset)
                || (flag != "1" && flag != "0") || item.getNumChildren() != (isActive ? 0 : 1)
                || std::any_of(candidate.slots.begin(), candidate.slots.end(),
                               [id](auto& x){ return x.id == id; })) return false;
            auto payload = isActive ? loaded : clean(item.getChild(0));
            if (!payload.isValid()) return false;
            candidate.slots.push_back({id, label, preset, payload, flag == "1", dirty == "1"});
            const auto color=item["color"].toString();
            if (color.length()==1 && color[0]>='1' && color[0]<='0'+int(Tag::violet))
                candidate.slots.back().tag=Tag(int(color[0])-'0');
            haveActive |= isActive;
        }
        if (!haveActive) return false;
        current = std::move(candidate);
        const bool intact = restorePairs(list);
        if (repairedLinks) *repairedLinks = !intact;
        clearHistory();
        return true;
    }

private:
    bool restorePairs(const Tree& list)
    {
        auto valid=[&](const Text& key)
        {
            return key.length()==2 && key[0]!=key[1] && key.containsOnly("ABCDEFGHIJKLMNOPQRSTUVWXYZ")
                && contains(char(key[0])) && contains(char(key[1]));
        };
        auto key=list["compare"].toString();
        current.comparison=valid(key) && key.containsChar(active()) ? key
            : letter(active())+letter(idAt(idAt(0)==active()?1:0));
        bool intact = !list.hasProperty("compare") || current.comparison==key;
        const auto keys=list["pairs"].toString();
        const int n=keys.length();
        if (n>26*25*3 || n%3!=0 || !keys.containsOnly("ABCDEFGHIJKLMNOPQRSTUVWXYZ")) return false;
        for (int i=0;i<n;i+=3)
        {
            key=keys.substring(i,i+2);
            const auto heard=char(keys[i+2]);
            if (!valid(key) || !key.containsChar(heard) || saved(key)) { intact=false; continue; }
            const auto label=list[juce::Identifier("name"+key)].toString();
            if (!validLabel(label)) intact=false;
            current.pairs.push_back({key,validLabel(label)?label:Text(),key==comparison()?active():heard});
        }
        for (int i=0;i<3;++i)
        {
            key=list[juce::Identifier("pin"+Text(i))].toString();
            auto& t=current.toolbar;
            if (saved(key) && std::find(t.begin(),t.end(),key)==t.end()) t[size_t(i)]=key;
            else if (key.isNotEmpty()) intact=false;
        }
        return intact;
    }
    static Text letter(char id) { return Text::charToString(juce::juce_wchar(id)); }
    static char parseLetter(const Text& id)
    {
        return id.length() == 1 && id[0] >= 'A' && id[0] <= 'Z' ? char(id[0]) : 0;
    }
    static bool validLabel(const Text& label)
    {
        for (auto c : label) if (c < 32) return false;
        return label.length() <= 255;
    }

    Tree clean(const Tree& source) const
    {
        if (!source.hasType("SuzEQState")) return {};
        auto xml = source.createXml();
        if (!xml || !validPresetState(*xml, layout)) return {};
        Tree result("SuzEQState");
        BandChannels::write(result,BandChannels::read(source));
        if (source.hasProperty("dspRevision"))
            result.setProperty("dspRevision", source["dspRevision"], nullptr);
        if (source.hasProperty("directStart"))
            result.setProperty("directStart", 1, nullptr);
        if (source.hasProperty("satBlend"))
            result.setProperty("satBlend", 1, nullptr);
        if (source.hasProperty("cleanStart"))
            result.setProperty("cleanStart", 1, nullptr);
        if (source.hasProperty("gainLimit18"))
            result.setProperty("gainLimit18", int(source["gainLimit18"]) != 0 ? 1 : 0, nullptr);
        for (auto child : source)
        {
            if (child.getNumChildren() != 0) return {};
            result.addChild(child.createCopy(), -1, nullptr);
        }
        return result;
    }

    bool replaceSound(char target, const Tree& state, const Text& preset, bool modified)
    {
        if (!contains(target) || locked(target) || !validLabel(preset)) return false;
        auto next = clean(state);
        if (!next.isValid()) return false;
        auto& slot = at(target);
        if (slot.modified == modified && slot.origin == preset && slot.sound.isEquivalentTo(next))
            return true;
        checkpoint("Replace "+letter(target)+"   "+preset);
        slot.sound = next;
        slot.modified = modified;
        slot.origin = preset;
        return true;
    }

    void reset(const Tree& initial)
    {
        current = State{};
        current.slots = {{'A', {}, {}, initial}, {'B', {}, {}, initial}};
        clearHistory();
    }
    bool append(Tree payload, Text preset, bool modified = false)
    {
        if (!payload.isValid() || !validLabel(preset) || size() >= 26) return false;
        char id = nextFree();
        checkpoint("New snapshot "+letter(id)+"   "+preset);
        current.slots.push_back({id, {}, preset, payload, false, modified});
        return select(id);
    }
    const Slot* find(char id) const
    {
        for (const auto& s : current.slots) if (s.id == id) return &s;
        return nullptr;
    }
    Slot& at(char id)
    {
        return *std::find_if(current.slots.begin(), current.slots.end(),
                             [id](auto& s){ return s.id == id; });
    }
    // Internally shared payloads are immutable. Replacements never mutate
    // an older snapshot, even if its preset disappears from the library.
    Text parameterLabel(const Tree& before,const Tree& after) const
    {
        int index=0;
        for (auto child:after)
        {
            const auto id=child["id"].toString();
            auto old=before.getChild(index++);
            if (juce::approximatelyEqual(float(old["value"]),float(child["value"]))) continue;
            if (auto* p=layout.getParameter(id))
                return letter(active())+"   "+p->getName(64)+"   "+
                    p->getText(p->convertTo0to1(float(child["value"])),32);
        }
        const auto a=BandChannels::read(before), b=BandChannels::read(after);
        for(int i=0;i<24;++i)
            if(BandChannels::get(a,i)!=BandChannels::get(b,i))
                return letter(active())+"   Band "+Text(i+1)+"   "+BandChannels::name(BandChannels::get(b,i));
        return "Edit "+letter(active());
    }
    void clearHistory()
    {
        history.clear();
        cursor=0;
        trimmed=false;
        ++version;
    }
    void checkpoint(Text label,bool parameter=false,bool presentation=false)
    {
        history.resize(size_t(cursor));
        if (history.size()==100)
        {
            history.erase(history.begin());
            trimmed=true;
        }
        history.push_back({current,std::move(label),parameter,presentation});
        cursor=int(history.size());
        ++version;
    }

    juce::AudioProcessorValueTreeState& layout;
    State current;
    int cursor=0;
    unsigned version=0;
    bool trimmed=false;
    struct Step { State state; Text label; bool parameter, presentation; bool group=false; };
    std::vector<Step> history;
};
}
