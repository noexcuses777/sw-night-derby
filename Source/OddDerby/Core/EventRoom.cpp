#include "EventRoom.h"
#include <algorithm>

namespace derby::event {
namespace {
void vacate(Entry& entry) {
    entry.owner.clear();
    entry.name.clear();
    entry.expires = {};
}
bool validKind(int kind) { return kind >= 0 && kind < TypeCount; }
bool validOwner(const std::string& key) {
    return key.size() == 32 && std::all_of(key.begin(), key.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
}
bool cleanName(const std::string& input, std::string& output) {
    const size_t first = input.find_first_not_of(' ');
    if (first == std::string::npos || input.size() > 128) return false;
    output = input.substr(first, input.find_last_not_of(' ') - first + 1);
    size_t pos = 0;
    int letters = 0;
    while (pos < output.size()) {
        unsigned a = static_cast<unsigned char>(output[pos++]);
        unsigned value = a;
        int following = 0;
        if (a >= 0x80) {
            if (a >= 0xc2 && a <= 0xdf) { following = 1; value = a & 31; }
            else if (a >= 0xe0 && a <= 0xef) { following = 2; value = a & 15; }
            else if (a >= 0xf0 && a <= 0xf4) { following = 3; value = a & 7; }
            else return false;
            for (int k = 0; k < following; ++k) {
                if (pos >= output.size()) return false;
                const unsigned b = static_cast<unsigned char>(output[pos++]);
                if ((b & 0xc0) != 0x80) return false;
                value = value * 64 + (b & 63);
            }
            if ((following == 2 && value < 0x800) || (following == 3 && value < 0x10000) ||
                value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) return false;
        }
        if (value < 32 || (value >= 0x7f && value <= 0x9f) || value == 0xad || value == 0x61c ||
            (value >= 0x200b && value <= 0x200f) || (value >= 0x2028 && value <= 0x202e) ||
            (value >= 0x2060 && value <= 0x206f) || value == 0xfeff || ++letters > 16) return false;
    }
    return letters > 0;
}
const char* NameError = "말 이름은 보이는 글자 1~16자로 입력해 주세요.";
}

void Room::catalog(const std::array<std::string, TypeCount>& names, const std::array<std::string, TypeCount>& bios,
                   const std::array<std::string, TypeCount>& moves) {
    std::lock_guard lock(mutex);
    for (int i = 0; i < TypeCount; ++i) {
        state.entries[i].type = names[i];
        state.entries[i].bio = bios[i];
        state.entries[i].move = moves[i];
    }
    ++state.revision;
}
void Room::portraits(const std::array<bool,TypeCount>& present) {
    std::lock_guard lock(mutex);
    for(int i=0;i<TypeCount;++i)state.entries[i].portrait=present[i];
    ++state.revision;
}
std::string Room::restoreConfirmed(int cap,const std::array<Entry,TypeCount>& entries) {
    if(cap<2 || cap>TypeCount)return "접수 기록의 참가 정원이 올바르지 않습니다.";
    std::array<std::string,TypeCount> owners;
    int count=0;
    for(const auto& e:entries){
        if(e.owner.empty() && e.name.empty())continue;
        std::string name;
        if(!validOwner(e.owner) || !cleanName(e.name,name) || count>=cap ||
            std::find(owners.begin(),owners.begin()+count,e.owner)!=owners.begin()+count)
            return "접수 기록의 말 이름 또는 참가 정보가 올바르지 않습니다.";
        owners[count++]=e.owner;
    }
    const auto newCode=NewToken().substr(0,8);
    if(newCode.size()!=8)return "새 접수 코드를 만들 수 없습니다.";
    std::lock_guard lock(mutex);
    state.capacity=cap;state.open=true;state.frozen=false;state.code=newCode;
    for(int i=0;i<TypeCount;++i){
        auto& dst=state.entries[i];vacate(dst);
        dst.owner=entries[i].owner;dst.name=entries[i].name;
    }
    ++state.revision;
    return {};
}
void Room::open(int capacityValue) {
    std::lock_guard lock(mutex);
    state.open = true;
    state.frozen = false;
    state.capacity = std::clamp(capacityValue, 2, TypeCount);
    state.code = NewToken().substr(0, 8);
    for (auto& item : state.entries) vacate(item);
    ++state.revision;
}
void Room::close() {
    std::lock_guard lock(mutex);
    state.open = state.frozen = false;
    state.code.clear();
    for (auto& item : state.entries) vacate(item);
    ++state.revision;
}
void Room::expireLocked() const {
    if (state.frozen) return;
    const auto now = std::chrono::steady_clock::now();
    for (auto& item : state.entries) {
        if (!item.owner.empty() && !item.ready() && now >= item.expires) {
            vacate(item);
            ++state.revision;
        }
    }
}
int Room::countLocked() const {
    return static_cast<int>(std::count_if(state.entries.begin(), state.entries.end(), [](const Entry& e){return !e.owner.empty();}));
}
int Room::ownLocked(const std::string& owner) const {
    if (owner.empty()) return -1;
    for (int i = 0; i < TypeCount; ++i) if (state.entries[i].owner == owner) return i;
    return -1;
}
std::string Room::mutableErrorLocked() const {
    if (!state.open) return "현재 열린 참가 접수가 없습니다.";
    if (state.frozen) return "접수가 마감되었습니다.";
    return {};
}
Snapshot Room::snapshot() const {
    std::lock_guard lock(mutex);
    expireLocked();
    return state;
}
uint64_t Room::revision() const {
    std::lock_guard lock(mutex);
    expireLocked();
    return state.revision;
}
std::string Room::capacity(int value) {
    std::lock_guard lock(mutex);
    expireLocked();
    if (auto error = mutableErrorLocked(); !error.empty()) return error;
    if (value < 2 || value > TypeCount) return "참가 인원은 2~"+std::to_string(TypeCount)+"명으로 설정해 주세요.";
    if (value < countLocked()) return "현재 선택한 참가자 수보다 적습니다. 참가 등록을 먼저 해제해 주세요.";
    if (state.capacity != value) { state.capacity = value; ++state.revision; }
    return {};
}
std::string Room::freeze() {
    std::lock_guard lock(mutex);
    expireLocked();
    if (!state.open) return "행사 접수를 먼저 열어 주세요.";
    if (state.frozen) return {};
    const auto ready = std::count_if(state.entries.begin(),state.entries.end(),[](const Entry& e){return e.ready();});
    if (ready != state.capacity) return "설정한 인원 모두 말 이름을 확정해야 출발할 수 있습니다.";
    state.frozen = true;
    ++state.revision;
    return {};
}
void Room::reopen() {
    std::lock_guard lock(mutex);
    if (state.open && state.frozen) { state.frozen = false; ++state.revision; }
}
std::string Room::reserveLocked(const std::string& owner, int kind) {
    expireLocked();
    if (auto error = mutableErrorLocked(); !error.empty()) return error;
    if (!validOwner(owner) || !validKind(kind)) return "참가 번호 또는 말 번호를 확인해 주세요.";
    auto& next = state.entries[kind];
    if (!next.owner.empty() && next.owner != owner) return "다른 참가자가 먼저 선택한 말입니다.";
    const int prior = ownLocked(owner);
    if (prior < 0 && countLocked() >= state.capacity) return "참가 인원이 모두 찼습니다.";
    if (prior != kind) {
        std::string name;
        if (prior >= 0) { name = state.entries[prior].name; vacate(state.entries[prior]); }
        next.owner = owner;
        next.name = std::move(name);
        ++state.revision;
    }
    if (!next.ready()) next.expires = std::chrono::steady_clock::now() + std::chrono::minutes(2);
    return {};
}
std::string Room::reserve(const std::string& owner, int kind) {
    std::lock_guard lock(mutex);
    return reserveLocked(owner, kind);
}
std::string Room::confirm(const std::string& owner, const std::string& name) {
    std::lock_guard lock(mutex);
    expireLocked();
    if (auto error = mutableErrorLocked(); !error.empty()) return error;
    const int index = ownLocked(owner);
    if (index < 0) return "먼저 말을 선택해 주세요. 임시 선택은 2분 동안 유지됩니다.";
    std::string value;
    if (!cleanName(name, value)) return NameError;
    if (state.entries[index].name != value) { state.entries[index].name = std::move(value); ++state.revision; }
    return {};
}
std::string Room::release(const std::string& owner) {
    std::lock_guard lock(mutex);
    expireLocked();
    if (auto error = mutableErrorLocked(); !error.empty()) return error;
    const int index = ownLocked(owner);
    if (index >= 0) { vacate(state.entries[index]); ++state.revision; }
    return {};
}
std::string Room::claimLocal(int kind, const std::string& name) {
    std::lock_guard lock(mutex);
    std::string value;
    if (!cleanName(name, value)) return NameError;
    const auto error = reserveLocked(NewToken(), kind);
    if (!error.empty()) return error;
    state.entries[kind].name = std::move(value);
    ++state.revision;
    return {};
}
std::string Room::renameLocal(int kind, const std::string& name) {
    std::lock_guard lock(mutex);
    expireLocked();
    if (auto error = mutableErrorLocked(); !error.empty()) return error;
    if (!validKind(kind) || state.entries[kind].owner.empty()) return "등록된 말을 선택해 주세요.";
    std::string value;
    if (!cleanName(name, value)) return NameError;
    if (state.entries[kind].name != value) { state.entries[kind].name = std::move(value); ++state.revision; }
    return {};
}
std::string Room::releaseLocal(int kind) {
    std::lock_guard lock(mutex);
    if (auto error = mutableErrorLocked(); !error.empty()) return error;
    if (!validKind(kind)) return "말 번호를 확인해 주세요.";
    if (!state.entries[kind].owner.empty()) { vacate(state.entries[kind]); ++state.revision; }
    return {};
}

std::string JsonString(const std::string& value) {
    const char hex[] = "0123456789abcdef";
    std::string out = "\"";
    for (unsigned char c : value) {
        if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c < 0x20) { out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15]; }
        else out += static_cast<char>(c);
    }
    return out + "\"";
}
std::string PublicJson(const Snapshot& room, const std::string& owner) {
    std::string out = "{\"revision\":" + std::to_string(room.revision) + ",\"capacity\":" + std::to_string(room.capacity)
        + ",\"open\":" + (room.open ? "true" : "false") + ",\"frozen\":" + (room.frozen ? "true" : "false") + ",\"horses\":[";
    int nextBib=0;
    for (int i=0; i<TypeCount; ++i) {
        const auto& e=room.entries[i];
        const int bib=(room.frozen&&e.ready())?++nextBib:0;
        if (i) out += ",";
        out += "{\"kind\":" + std::to_string(i) + ",\"bib\":" + std::to_string(bib) + ",\"type\":" + JsonString(e.type) + ",\"bio\":" + JsonString(e.bio)
            + ",\"move\":" + JsonString(e.move) + ",\"portrait\":" + (e.portrait?"true":"false")
            + ",\"name\":" + JsonString(e.name) + ",\"status\":" + JsonString(e.owner.empty()?"free":(e.ready()?"ready":"held"))
            + ",\"mine\":" + ((!owner.empty() && owner == e.owner)?"true":"false") + "}";
    }
    return out + "]}";
}
}
