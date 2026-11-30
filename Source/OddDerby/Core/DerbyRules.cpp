#include "DerbyCore.h"
#include <charconv>
#include <fstream>
#include <set>
#include <string_view>

namespace derby {
namespace {
// The public schema is a flat JSON object of named integers and fixed-size
// integer arrays. Require every field exactly once so typos cannot go unnoticed.
class RulesReader {
    std::string_view source;
    size_t at = 0;
    void Spaces() { while (at<source.size() && (source[at]==' '||source[at]=='\n'||source[at]=='\r'||source[at]=='\t')) ++at; }
    bool Take(char c) {
        Spaces();
        if (at==source.size() || source[at]!=c) return false;
        ++at; return true;
    }
    bool Int(int& value) {
        Spaces(); const size_t begin=at;
        if (at<source.size() && source[at]=='-') ++at;
        if (at==source.size() || source[at]<'0'||source[at]>'9') return false;
        if (source[at]=='0') ++at;
        else while (at<source.size() && source[at]>='0' && source[at]<='9') ++at;
        return std::from_chars(source.data()+begin,source.data()+at,value).ec==std::errc{};
    }
public:
    explicit RulesReader(std::string_view s):source(s) {}
    bool Read(Rules& r,std::string& error) {
        if (source.substr(0,3)=="\xEF\xBB\xBF") at=3;
        if (!Take('{')) return false;
        std::set<std::string> seen;
        do {
            if (!Take('"')) return false;
            const size_t begin=at;
            while (at<source.size() && source[at]!='"') ++at;
            std::string name(source.substr(begin,at-begin));
            if (!Take('"')||!Take(':')||!seen.insert(name).second) return false;
            const std::array<std::pair<const char*,int*>,10> scalars{{
                {"version",&r.version},{"startPoints",&r.startPoints},{"races",&r.races},
                {"minimum",&r.minimum},{"maximum",&r.maximum},{"unit",&r.unit},
                {"defaultStake",&r.defaultStake},{"deadHeatFull",&r.deadHeatFull},
                {"eventMin",&r.eventMin},{"eventMax",&r.eventMax}}};
            bool found=false;
            for(const auto& p:scalars) if(name==p.first){found=true;if(!Int(*p.second))return false;}
            if (found) continue;
            auto* arr=name=="odds100"?&r.odds100:name=="paceCm"?&r.paceCm:name=="gagDragCm"?&r.gagDragCm:nullptr;
            if (!arr) {error="알 수 없는 규칙 필드: "+name; return false;}
            if (!Take('[')) return false;
            for (int h=0;h<HorseCount;++h) if ((h && !Take(',')) || !Int((*arr)[h])) return false;
            if (!Take(']')) return false;
        } while (Take(','));
        if (!Take('}')) return false;
        Spaces(); return at==source.size() && seen.size()==13;
    }
};
}
bool LoadRules(const std::filesystem::path& path,Rules& out,std::string& error) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if (!in || in.tellg()<0 || in.tellg()>16384) {error="규칙 파일을 읽을 수 없거나 16 KiB를 초과했습니다.";return false;}
    std::string file(static_cast<size_t>(in.tellg()),'\0');
    in.seekg(0);
    if (!in.read(file.data(),static_cast<std::streamsize>(file.size()))) {error="규칙 파일 읽기에 실패했습니다.";return false;}
    Rules candidate; error.clear();
    if (!RulesReader(file).Read(candidate,error)) {
        if (error.empty()) error="규칙 JSON을 확인하세요. 필수 필드, 정수 타입, 배열 길이(8), 중복 이름을 검사합니다.";
        return false;
    }
    if (!candidate.Validate(error)) return false;
    out=candidate;return true;
}
bool EnsureRules(const std::filesystem::path& defaults,const std::filesystem::path& external,Rules& out,std::string& error) {
    std::error_code ec;
    if (!std::filesystem::exists(external,ec)) {
        if (!LoadRules(defaults,out,error)) return false;
        if(!external.parent_path().empty()) std::filesystem::create_directories(external.parent_path(),ec);
        if (ec) {error="외부 규칙 폴더를 만들 수 없습니다.";return false;}
        std::filesystem::copy_file(defaults,external,std::filesystem::copy_options::skip_existing,ec);
        if (ec) {error="외부 규칙 파일을 만들 수 없습니다.";return false;}
    }
    return LoadRules(external,out,error);
}
} // namespace derby
