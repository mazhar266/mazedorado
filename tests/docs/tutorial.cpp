#include "tutorial.hpp"

#include <cctype>
#include <filesystem>
#include <format>
#include <regex>
#include <set>
#include <sstream>
#include <utility>
#include <vector>

#include "maze/core/path.hpp"
#include "maze/platform/files.hpp"

namespace maze::docs {
namespace {

namespace fs = std::filesystem;

std::vector<std::string> split(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (line.ends_with('\r')) line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

std::string join(const std::vector<std::string>& lines) {
    std::string text;
    for (const std::string& line : lines)
        text += line + "\n";
    return text;
}

std::string trim(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\n"), last = text.find_last_not_of(" \t\n");
    return first == std::string::npos ? "" : text.substr(first, last - first + 1);
}

// The comment above a block.
struct Marker {
    std::string kind, file, begin, end;
};

Result<void> put(std::string& text, const Marker& marker, std::vector<std::string> block) {
    if (marker.kind == "append") {
        const std::size_t end = text.rfind(']');
        if (end == std::string::npos) return Error{"the file has no list"};
        text = trim(text.substr(0, end)) + ",\n" + join(block) + text.substr(end);
        return {};
    }
    std::vector<std::string> lines = split(text);
    const auto find = [&](const std::string& part, std::size_t from) {
        while (from < lines.size() && lines[from].find(part) == std::string::npos)
            ++from;
        return from;
    };
    const std::size_t begin = find(marker.begin, 0);
    if (begin == lines.size()) return Error{std::format("the file has no line with: {}", marker.begin)};
    const std::string indent = lines[begin].substr(0, lines[begin].find_first_not_of(' '));
    for (std::string& line : block)
        line = indent + line;
    std::size_t end = begin;
    if (marker.kind == "replace") {
        end = marker.end.empty() ? begin : find(marker.end, begin);
        if (end == lines.size()) return Error{std::format("the file has no line with: {}", marker.end)};
        ++end;
    }
    const auto at = lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(begin),
                                lines.begin() + static_cast<std::ptrdiff_t>(end));
    lines.insert(at, block.begin(), block.end());
    text = join(lines);
    return {};
}

// The name of a heading in links, as GitHub makes it.
std::string anchor(const std::string& heading) {
    std::string name;
    for (const char c : heading) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte >= 0x80 || c == '-' || c == '_')
            name += c;
        else if (std::isalnum(byte))
            name += static_cast<char>(std::tolower(byte));
        else if (c == ' ')
            name += '-';
    }
    return name;
}

// Code blocks can contain anything: their lines are empty here.
std::vector<std::string> prose(const std::string& text) {
    std::vector<std::string> lines;
    bool code = false;
    for (const std::string& line : split(text)) {
        const bool fence = line.starts_with("```");
        lines.push_back(code || fence ? "" : line);
        if (fence) code = !code;
    }
    return lines;
}

std::set<std::string> anchors(const std::string& text) {
    std::set<std::string> names;
    for (const std::string& line : prose(text)) {
        const std::size_t level = line.find_first_not_of('#');
        if (level == 0 || level == std::string::npos || line[level] != ' ') continue;
        const std::string name = anchor(trim(line.substr(level)));
        std::string unique = name;
        for (int i = 1; !names.insert(unique).second; ++i)
            unique = std::format("{}-{}", name, i);
    }
    return names;
}

}  // namespace

Result<void> build_tutorial(const Tutorial& tutorial, const std::function<void(const std::string& step)>& done) {
    const std::string game = "`(" + tutorial.game + "/[^`]+\\.[a-z0-9]+)`";
    const std::regex marked(R"(<!-- (append|insert|replace): (\S+)(?: \| (.*?))?(?: \| (.*?))? -->)");
    const std::regex named(game), copied("`samples/([^`]+\\.[a-z0-9]+)`.*" + game);
    const fs::path output = path_from_utf8(tutorial.output), samples = path_from_utf8(tutorial.samples);

    const std::vector<std::string> lines = split(tutorial.text);
    std::string step, above;
    bool changed = false;
    const auto finish = [&] {
        if (std::exchange(changed, false)) done(step);
    };
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        const auto wrong = [number = i + 1](const std::string& text) {
            return Error{std::format("line {}: {}", number, text)};
        };
        if (line.starts_with("## ")) {
            finish();
            step = line.substr(3);
            above.clear();
        }
        std::smatch match;
        if (std::regex_search(line, match, copied)) {
            const fs::path target = output / path_from_utf8(match[2].str());
            std::error_code error;
            fs::create_directories(target.parent_path(), error);
            if (!fs::copy_file(samples / path_from_utf8(match[1].str()), target, error))
                return wrong(std::format("cannot copy samples/{}", match[1].str()));
            changed = true;
        }
        if (!line.starts_with("```")) {
            above += line + "\n";
            continue;
        }

        const std::string language = line.substr(3);
        std::vector<std::string> block;
        while (++i < lines.size() && lines[i] != "```")
            block.push_back(lines[i]);
        if (i == lines.size()) return wrong("the block does not end");
        const std::string text = std::exchange(above, "");
        if (language != "json" && language != "lua") continue;

        std::string file, content;
        if (std::regex_search(text, match, marked)) {
            const Marker marker = {match[1].str(), match[2].str(), match[3].str(), match[4].str()};
            file = marker.file;
            Result<std::string> old = read_text(output / path_from_utf8(file));
            if (!old) return wrong(old.error());
            content = std::move(old).value();
            if (const Result<void> r = put(content, marker, block); !r) return wrong(file + ": " + r.error());
        } else {
            for (std::sregex_iterator found(text.begin(), text.end(), named), end; found != end; ++found)
                file = (*found)[1].str();
            if (file.empty()) return wrong("the text above does not say in which file the block belongs");
            content = join(block);
        }
        const fs::path target = output / path_from_utf8(file);
        std::error_code error;
        fs::create_directories(target.parent_path(), error);
        if (const Result<void> r = write_text(target, content); !r) return wrong(r.error());
        changed = true;
    }
    finish();
    return {};
}

std::string dead_links(const std::string& file) {
    const fs::path path = path_from_utf8(file);
    const Result<std::string> text = read_text(path);
    if (!text) return text.error() + "\n";
    static const std::regex link(R"(\]\(([^)\s]+)\))");
    std::string dead;
    const std::vector<std::string> lines = prose(text.value());
    for (std::size_t i = 0; i < lines.size(); ++i) {
        for (std::sregex_iterator found(lines[i].begin(), lines[i].end(), link), end; found != end; ++found) {
            const std::string whole = (*found)[1].str();
            if (whole.find("://") != std::string::npos || whole.starts_with("mailto:")) continue;
            const std::size_t mark = whole.find('#');
            const std::string name = whole.substr(0, mark);
            const fs::path target = name.empty() ? path : path.parent_path() / path_from_utf8(name);
            bool good = fs::exists(target);
            if (good && mark != std::string::npos && target.extension() == ".md") {
                const Result<std::string> other = read_text(target);
                good = other.ok() && anchors(other.value()).contains(whole.substr(mark + 1));
            }
            if (!good) dead += std::format("line {}: {}\n", i + 1, whole);
        }
    }
    return dead;
}

}  // namespace maze::docs
