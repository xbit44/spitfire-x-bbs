#pragma once
#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace nmc {
namespace fs = std::filesystem;
using Fields = std::vector<std::string>;

inline bool field(const std::string& s, size_t limit) {
    return !s.empty() && s.size() <= limit && std::none_of(s.begin(), s.end(),
        [](unsigned char c) { return c < 32 || c == 127; });
}
inline bool key(const std::string& s) {
    const auto alpha = [](char c) { return (c >= 'A' && c <= 'Z') ||
        (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
    return !s.empty() && s.size() <= 64 && alpha(s.front()) &&
        std::all_of(s.begin(), s.end(), [&](char c){ return alpha(c) || c=='_' || c=='-' || c=='.'; });
}
inline Fields split(const std::string& s, char separator) {
    Fields fields;
    size_t start = 0;
    for (;;) {
        const auto end = s.find(separator,start);
        fields.push_back(s.substr(start,end-start));
        if (end == s.npos) return fields;
        start = end+1;
    }
}
inline std::optional<unsigned> number(const std::string& s, unsigned maximum=65535) {
    unsigned value{};
    auto parsed = std::from_chars(s.data(),s.data()+s.size(),value);
    if (parsed.ec != std::errc{} || parsed.ptr != s.data()+s.size() || value>maximum) return std::nullopt;
    return value;
}
inline bool address(const std::string& s) {
    if (s.size()>96) return false;
    auto parts=split(s,'@');
    if(parts.size()>2) return false;
    if(parts.size()==2) {
        const auto& d=parts[1];
        auto alnum=[](char c){return (c>='A' && c<='Z') || (c>='a' && c<='z') || (c>='0' && c<='9');};
        if(d.empty() || d.size()>48 || !alnum(d.front()) || !alnum(d.back()) || d.find("..")!=d.npos ||
           std::any_of(d.begin(),d.end(),[&](char c){return !alnum(c) && c!='-' && c!='.';})) return false;
    }
    auto zone = split(parts[0],':');
    if (zone.size()!=2 || !number(zone[0]).value_or(0)) return false;
    auto net=split(zone[1],'/');
    if (net.size()!=2 || !number(net[0]).value_or(0)) return false;
    auto node=split(net[1],'.');
    return node.size()<=2 && number(node[0]) && (node.size()==1 || number(node[1]));
}
inline std::vector<Fields> records(const fs::path& path, size_t limit) {
    if (!fs::is_regular_file(fs::symlink_status(path)) || fs::file_size(path)>limit)
        throw std::runtime_error("Invalid data file.");
    std::ifstream input(path,std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open data file.");
    std::vector<Fields> rows;
    std::string row;
    while (std::getline(input,row)) {
        if (!row.empty() && row.back()=='\r') row.pop_back();
        if (row.size()>8192) throw std::runtime_error("Invalid data row.");
        rows.push_back(split(row,'\t'));
    }
    if (!input.eof() || input.bad()) throw std::runtime_error("Cannot read data file.");
    return rows;
}
inline void write_rows(const fs::path& path, const std::vector<Fields>& rows) {
    std::ofstream out(path,std::ios::binary);
    out.exceptions(std::ios::badbit|std::ios::failbit);
    for (const auto& row:rows) {
        for (size_t i=0;i<row.size();++i) {
            if (!row[i].empty() && !field(row[i],4096)) throw std::runtime_error("Invalid data field.");
            if (i) out.put('\t');
            out << row[i];
        }
        out.put('\n');
    }
    out.close();
}
struct Target {std::string network, address, name;};
inline bool valid(const Target& t) {return field(t.network,64) && address(t.address) && field(t.name,35);}
}

