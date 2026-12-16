#include "RuntimePins.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "Json.hpp"

namespace pv::app {

bool PinnedArchive::holds(const std::string& rel) const {
    for (const auto& f : files)
        if (f.first == rel) return true;
    return false;
}

std::string DolphinPins::folder() const {
    const size_t slash = executable.rfind('/');
    return slash == std::string::npos ? std::string() : executable.substr(0, slash);
}

const std::vector<std::string>& vc_runtime_files() {
    static const std::vector<std::string> files = {"msvcp140.dll",   "msvcp140_1.dll",   "msvcp140_2.dll",
                                                   "msvcp140_atomic_wait.dll", "vcruntime140.dll", "vcruntime140_1.dll"};
    return files;
}

bool parse_vc_manifest(const std::string& text, std::vector<std::pair<std::string, std::string>>* out) {
    out->clear();
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty()) continue;
        if (line.size() < 66 || line[64] != ' ') return false;
        std::string sha = line.substr(0, 64);
        for (char& c : sha) {
            c = (char)std::tolower((unsigned char)c);
            if (!std::isxdigit((unsigned char)c)) return false;
        }
        std::string name = line.substr(65);
        if (!name.empty() && (name[0] == '*' || name[0] == ' ')) name.erase(0, 1);
        for (char& c : name) c = (char)std::tolower((unsigned char)c);
        const auto& known = vc_runtime_files();
        if (std::find(known.begin(), known.end(), name) == known.end()) return false;
        for (const auto& [n, h] : *out)
            if (n == name) return false;
        out->push_back({name, sha});
    }
    return out->size() == vc_runtime_files().size();
}

uint64_t RuntimePins::download_size() const {
    uint64_t n = 0;
    for (const auto& a : archives) n += a.size;
    return n;
}

uint64_t RuntimePins::installed_size() const {
    uint64_t n = 0;
    for (const auto& a : archives) n += a.unpacked_size;
    return n;
}

uint64_t RuntimePins::installed_files() const {
    uint64_t n = 0;
    for (const auto& a : archives) n += a.unpacked_files;
    return n;
}

const PinnedArchive* RuntimePins::archive_of(const std::string& rel) const {
    for (const auto& a : archives)
        if (a.holds(rel)) return &a;
    return nullptr;
}

bool is_sha256_hex(const std::string& s) {
    if (s.size() != 64) return false;
    for (char c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

bool is_safe_relative_path(const std::string& rel) {
    if (rel.empty() || rel[0] == '/' || rel[0] == '\\' || rel.find(':') != std::string::npos || rel.find('\\') != std::string::npos)
        return false;
    size_t pos = 0;
    while (pos <= rel.size()) {
        size_t slash = rel.find('/', pos);
        if (slash == std::string::npos) slash = rel.size();
        const std::string part = rel.substr(pos, slash - pos);
        if (part.empty() || part == "." || part == "..") return false;
        pos = slash + 1;
    }
    return true;
}

namespace {

bool size_of(const Json& j, uint64_t* out) {
    if (!j.is_number()) return false;
    const double d = j.as_number();
    if (!(d >= 0) || d > 9.0e15 || std::floor(d) != d) return false;
    *out = (uint64_t)d;
    return true;
}

bool allowed_url(const std::string& url) {
    if (url.rfind("https://", 0) == 0) return url.size() > 8;
    return url.rfind("http://127.0.0.1:", 0) == 0 || url.rfind("http://127.0.0.1/", 0) == 0;
}

} // namespace

bool parse_runtime_pins(const std::string& text, RuntimePins* out, std::string* err) {
    auto bad = [&](const std::string& why) {
        if (err) *err = "runtime.json: " + why;
        return false;
    };
    std::string perr;
    const Json j = Json::parse(text, &perr);
    if (!perr.empty()) return bad(perr);
    RuntimePins p;
    p.set_version = j["setVersion"].as_int(0);
    p.name = j["name"].as_string("");
    p.version = j["version"].as_string("");
    p.executable = j["executable"].as_string("");
    if (p.set_version <= 0) return bad("setVersion must be a positive number");
    if (p.name.empty() || p.version.empty()) return bad("name and version are needed");
    if (!j["archives"].is_array() || j["archives"].size() == 0) return bad("no archives");
    for (const Json& a : j["archives"].items()) {
        PinnedArchive x;
        x.name = a["name"].as_string("");
        x.url = a["url"].as_string("");
        x.sha256 = a["sha256"].as_string("");
        x.root = a["root"].as_string("");
        x.dest = a["dest"].as_string("");
        const std::string unpack = a["unpack"].as_string("all");
        x.unpack_all = unpack == "all";
        if (x.name.empty() || x.name.find_first_of("/\\:") != std::string::npos || x.name[0] == '.') return bad("bad archive name '" + x.name + "'");
        for (const auto& other : p.archives)
            if (other.name == x.name) return bad("archive " + x.name + " is listed twice");
        if (!allowed_url(x.url)) return bad(x.name + ": the address must be https");
        if (!is_sha256_hex(x.sha256)) return bad(x.name + ": sha256 must be 64 lower-case hex digits");
        if (!size_of(a["size"], &x.size) || x.size == 0) return bad(x.name + ": size is missing");
        if (unpack != "all" && unpack != "listed") return bad(x.name + ": unpack must be all or listed");
        if (!x.root.empty() && !is_safe_relative_path(x.root)) return bad(x.name + ": bad root");
        if (!x.dest.empty() && !is_safe_relative_path(x.dest)) return bad(x.name + ": bad dest");
        size_of(a["unpackedSize"], &x.unpacked_size);
        size_of(a["unpackedFiles"], &x.unpacked_files);
        if (!a["files"].is_object() || a["files"].members().empty()) return bad(x.name + ": no files");
        for (const auto& [rel, sha] : a["files"].members()) {
            if (!is_safe_relative_path(rel)) return bad(x.name + ": bad path '" + rel + "'");
            if (!sha.is_string() || !is_sha256_hex(sha.as_string())) return bad(x.name + ": bad sha256 for " + rel);
            if (p.archive_of(rel) || x.holds(rel)) return bad(rel + " is pinned twice");
            if (!x.dest.empty() && rel.compare(0, x.dest.size() + 1, x.dest + "/") != 0)
                return bad(x.name + ": " + rel + " is not in its folder " + x.dest);
            x.files.push_back({rel, sha.as_string()});
        }
        if (!x.unpack_all && x.unpacked_files == 0) x.unpacked_files = x.files.size();
        p.archives.push_back(std::move(x));
    }
    if (p.executable.empty() || !p.archive_of(p.executable)) return bad("the executable is not pinned");
    for (const auto& [id, rel] : j["cores"].members()) {
        const std::string path = rel.as_string("");
        if (!p.archive_of(path)) return bad("core " + id + " is not pinned");
        p.cores.push_back({id, path});
    }
    if (j["dolphin"].is_object()) {
        const Json& d = j["dolphin"];
        p.dolphin.version = d["version"].as_string("");
        p.dolphin.executable = d["executable"].as_string("");
        p.dolphin.tool = d["tool"].as_string("");
        if (p.dolphin.version.empty() || !p.archive_of(p.dolphin.executable) || !p.archive_of(p.dolphin.tool))
            return bad("Dolphin's programs are not pinned");
        if (p.dolphin.folder().empty() || p.dolphin.folder() != p.archive_of(p.dolphin.executable)->dest)
            return bad("Dolphin must be in its own folder");
    }
    for (const Json& c : j["credits"].items())
        p.credits.push_back({c["name"].as_string(""), c["licence"].as_string(""), c["source"].as_string("")});
    *out = std::move(p);
    if (err) err->clear();
    return true;
}

} // namespace pv::app
