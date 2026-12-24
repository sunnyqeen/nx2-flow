// SPDX-License-Identifier: GPL-2.0-or-later

// Host-testable reader and non-destructive editor for kaiHEN's
// sdmc:/kaihen/config/targets.ini.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace KaihenLaunchTargets {

inline bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\r'; }

inline std::string trim(std::string s) {
    while (!s.empty() && isSpace(s.front())) s.erase(s.begin());
    while (!s.empty() && isSpace(s.back())) s.pop_back();
    return s;
}

inline std::string withoutComment(const std::string& line) {
    for (std::size_t i = 0; i < line.size(); ++i)
        if (line[i] == ';' && (i == 0 || isSpace(line[i - 1])))
            return line.substr(0, i);
    return line;
}

inline bool validName(const std::string& name) {
    if (name.empty() || name.size() > 32) return false;
    for (char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
            return false;
    return true;
}

inline bool parseButton(const std::string& text, std::string& out) {
    static const char* const buttons[] = {
        "A", "B", "X", "Y", "LS", "RS", "L", "R", "ZL", "ZR",
        "PLUS", "MINUS", "DLEFT", "DUP", "DRIGHT", "DDOWN"
    };
    for (const char* button : buttons) {
        if (text == button) { out = button; return true; }
    }
    return false;
}

inline bool parseProgramId(const std::string& text, std::uint64_t& id) {
    if (text.size() != 16) return false;
    std::uint64_t value = 0;
    for (char c : text) {
        unsigned digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return false;
        value = (value << 4) | digit;
    }
    id = value;
    return true;
}

inline std::uint64_t folderId(std::uint64_t programId) {
    return programId & ~0xFFFULL;
}

inline bool parseFolderIds(const std::string& text, std::vector<std::uint64_t>& out) {
    out.clear();
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t comma = text.find(',', start);
        if (comma == std::string::npos) comma = text.size();
        std::uint64_t program = 0;
        if (!parseProgramId(trim(text.substr(start, comma - start)), program))
            return false;
        const std::uint64_t namespaceId = program >> 56;
        if ((namespaceId != 0x01 && namespaceId != 0x04) ||
            (program & 0x00FFFFFFFFFFFFFFULL) < 0x10000)
            return false;
        const std::uint64_t folder = folderId(program);
        if (std::find(out.begin(), out.end(), folder) == out.end()) {
            if (out.size() == 4) return false;
            out.push_back(folder);
        }
        if (comma == text.size()) break;
        start = comma + 1;
    }
    return !out.empty();
}

inline std::string hexId(std::uint64_t id) {
    char text[17];
    std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(id));
    return text;
}

inline std::uint64_t nextDonor(const std::vector<std::pair<std::uint64_t, std::string>>& donors,
                               std::uint64_t host, std::uint64_t current, int direction) {
    std::vector<std::uint64_t> choices;
    if (host) {
        for (const auto& donor : donors) {
            if (folderId(donor.first) == folderId(host)) {
                choices.push_back(donor.first);
                break;
            }
        }
    }
    for (const auto& donor : donors)
        if (std::find(choices.begin(), choices.end(), donor.first) == choices.end())
            choices.push_back(donor.first);
    if (choices.empty()) return 0;
    auto at = std::find(choices.begin(), choices.end(), current);
    if (at == choices.end()) return direction < 0 ? choices.back() : choices.front();
    const std::size_t index = static_cast<std::size_t>(at - choices.begin());
    return choices[(index + (direction < 0 ? choices.size() - 1 : 1)) % choices.size()];
}

inline bool validRoot(const std::string& input,
                      std::uint64_t folderIdValue,
                      std::string& normalized) {
    std::string root = input;
    if (root.rfind("sdmc:", 0) == 0) root.erase(0, 5);
    if (root.empty() || root.front() != '/' || root.find(':') != std::string::npos ||
        root.find('\\') != std::string::npos)
        return false;
    for (std::size_t i = 0; i < root.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(root[i]);
        if (c < 0x20) return false;
        if (root[i] == '/' && i + 1 < root.size() && root[i + 1] == '/') return false;
        if (root[i] == '.' && (i == 0 || root[i - 1] == '/') &&
            i + 1 < root.size() && root[i + 1] == '.' &&
            (i + 2 == root.size() || root[i + 2] == '/'))
            return false;
    }
    while (root.size() > 1 && root.back() == '/') root.pop_back();
    if (root.size() == 1) return false;
    normalized = root;
    std::string expanded = root;
    std::size_t at = 0;
    while ((at = expanded.find("{folder_id}", at)) != std::string::npos) {
        expanded.replace(at, 11, hexId(folderIdValue));
        at += 16;
    }
    if (expanded.size() > 245) return false;
    return true;
}

inline std::string validIdentifier(const std::string& title, std::uint64_t titleId,
                                   const std::vector<std::string>& existing) {
    std::string base;
    for (unsigned char c : title) {
        if (base.size() >= 32) break;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')
            base.push_back(static_cast<char>(c));
    }
    if (base.empty()) base = "game";
    if (std::find(existing.begin(), existing.end(), base) == existing.end()) return base;
    for (std::size_t collision = 0;; ++collision) {
        char suffix[32];
        if (collision == 0)
            std::snprintf(suffix, sizeof suffix, "_%016llx", static_cast<unsigned long long>(titleId));
        else
            std::snprintf(suffix, sizeof suffix, "_%zu", collision);
        const std::size_t keep = 32 - std::strlen(suffix);
        const std::string candidate = base.substr(0, keep) + suffix;
        if (std::find(existing.begin(), existing.end(), candidate) == existing.end())
            return candidate;
    }
}

struct TargetSection {
    std::size_t begin{};
    std::size_t end{};
    std::string name;
    std::string text;
};

struct ParsedTarget {
    std::string name;
    std::string button;
    std::vector<std::uint64_t> folderIds;
    std::string root;
};

inline std::vector<TargetSection> sections(const std::string& ini) {
    std::vector<TargetSection> out;
    std::size_t pos = 0;
    bool inTarget = false;
    while (pos <= ini.size()) {
        std::size_t end = ini.find('\n', pos);
        if (end == std::string::npos) end = ini.size();
        std::string line = trim(withoutComment(ini.substr(pos, end - pos)));
        if (!line.empty() && line.front() == '[') {
            if (inTarget) out.back().end = pos;
            inTarget = false;
            if (line.size() >= 2 && line.back() == ']') {
                std::string section = trim(line.substr(1, line.size() - 2));
                if (section.rfind("target.", 0) == 0) {
                    TargetSection s;
                    s.begin = pos;
                    s.name = section.substr(7);
                    s.end = ini.size();
                    out.push_back(s);
                    inTarget = true;
                }
            }
        }
        if (end == ini.size()) break;
        pos = end + 1;
    }
    for (auto& s : out)
        s.text = ini.substr(s.begin, s.end - s.begin);
    return out;
}

inline bool parseTarget(const TargetSection& section, ParsedTarget& target) {
    target = {};
    target.name = section.name;
    if (!validName(target.name)) return false;
    bool hasButton = false, hasFolders = false, hasRoot = false;
    std::size_t pos = section.text.find('\n');
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < section.text.size()) {
        std::size_t end = section.text.find('\n', pos);
        if (end == std::string::npos) end = section.text.size();
        const std::string line = trim(withoutComment(section.text.substr(pos, end - pos)));
        pos = end + 1;
        if (line.empty() || line.front() == '#') continue;
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq));
        const std::string value = trim(line.substr(eq + 1));
        if (key == "folder_id") {
            if (!parseFolderIds(value, target.folderIds)) return false;
            hasFolders = true;
        } else if (key == "key") {
            if (!parseButton(value, target.button)) return false;
            hasButton = true;
        } else if (key == "root_path") {
            std::string normalized;
            if (!validRoot(value, 0, normalized)) return false;
            target.root = value;
            hasRoot = true;
        }
    }
    if (!hasButton || !hasFolders || !hasRoot) return false;
    std::string normalized;
    return validRoot(target.root, target.folderIds.front(), normalized);
}

enum class RootMatch { None, Unique, Ambiguous };

inline bool targetMatchesRoot(const ParsedTarget& target, const std::string& root,
                              std::uint64_t folder) {
    std::string targetRoot, gameRoot;
    if (!validRoot(target.root, folder, targetRoot) ||
        !validRoot(root, folder, gameRoot)) return false;
    std::size_t pos = 0;
    while ((pos = targetRoot.find("{folder_id}", pos)) != std::string::npos) {
        targetRoot.replace(pos, 11, hexId(folder));
        pos += 16;
    }
    return targetRoot == gameRoot;
}

inline RootMatch findTargetByRoot(const std::string& ini, const std::string& root,
                                 ParsedTarget& match, std::uint64_t* matchedFolder = nullptr) {
    match = {};
    if (matchedFolder) *matchedFolder = 0;
    RootMatch result = RootMatch::None;
    for (const auto& section : sections(ini)) {
        ParsedTarget target;
        if (!parseTarget(section, target)) continue;
        bool matches = false;
        for (const std::uint64_t folder : target.folderIds) {
            if (targetMatchesRoot(target, root, folder)) {
                matches = true;
                if (matchedFolder) *matchedFolder = folder;
                break;
            }
        }
        if (!matches) continue;
        if (result == RootMatch::Unique) return RootMatch::Ambiguous;
        match = target;
        result = RootMatch::Unique;
    }
    return result;
}

inline std::string effectiveHbloaderKey(const std::string& ini) {
    std::string button = "R";
    bool hbloader = false;
    std::size_t pos = 0;
    while (pos <= ini.size()) {
        std::size_t end = ini.find('\n', pos);
        if (end == std::string::npos) end = ini.size();
        const std::string line = trim(withoutComment(ini.substr(pos, end - pos)));
        pos = end + 1;
        if (line.empty() || line.front() == '#') {
            if (end == ini.size()) break;
            continue;
        }
        if (line.front() == '[') {
            if (line.size() >= 2 && line.back() == ']')
                hbloader = trim(line.substr(1, line.size() - 2)) == "hbloader";
            if (end == ini.size()) break;
            continue;
        }
        if (!hbloader) {
            if (end == ini.size()) break;
            continue;
        }
        const std::size_t eq = line.find('=');
        if (eq != std::string::npos && trim(line.substr(0, eq)) == "override_key") {
            std::string parsed;
            if (parseButton(trim(line.substr(eq + 1)), parsed)) button = parsed;
        }
        if (end == ini.size()) break;
    }
    return button;
}

inline std::string setTarget(const std::string& original,
                             const std::string& name,
                             const std::string& button,
                             std::uint64_t donor,
                             const std::string& root,
                             std::size_t& targetPosition,
                             std::string& warning) {
    std::vector<TargetSection> found = sections(original);
    TargetSection* current = nullptr;
    for (auto& s : found) {
        if (s.name != name) continue;
        if (current) {
            warning = "The target name appears more than once; edit targets.ini by hand before preparing.";
            return {};
        }
        current = &s;
    }
    if (!validName(name)) {
        warning = "The generated target name is not valid for kaiHEN.";
        return {};
    }
    const std::string values = "folder_id = " + hexId(folderId(donor)) + "\n"
                               "key = " + button + "\n"
                               "root_path = " + root + "\n";
    std::string output;
    if (current) {
        targetPosition = static_cast<std::size_t>(&*current - &found.front()) + 1;
        std::string section = current->text;
        if (!section.empty() && section.back() != '\n') section += '\n';
        section += values;
        output = original.substr(0, current->begin) + section + original.substr(current->end);
    } else {
        output = original;
        if (!output.empty() && output.back() != '\n') output += '\n';
        output += "[target." + name + "]\n" + values;
        targetPosition = found.size() + 1;
    }
    if (targetPosition >= 5) {
        found = sections(output);
        for (std::size_t i = 0; i < found.size(); ++i) {
            if (found[i].name == name) {
                TargetSection moved = found[i];
                std::size_t moveBegin = moved.begin;
                while (moveBegin > 0) {
                    const std::size_t previousEnd = moveBegin - 1;
                    const std::size_t previousStart =
                        output.rfind('\n', previousEnd == 0 ? 0 : previousEnd - 1);
                    const std::size_t lineStart =
                        previousStart == std::string::npos ? 0 : previousStart + 1;
                    const std::string previous =
                        trim(output.substr(lineStart, previousEnd - lineStart));
                    if (previous.empty() || (previous.front() != ';' && previous.front() != '#')) break;
                    moveBegin = lineStart;
                }
                const std::string movedText = output.substr(moveBegin, moved.end - moveBegin);
                output.erase(moveBegin, moved.end - moveBegin);
                output.insert(0, movedText);
                warning = "Moving this target to the top gives its button precedence.";
                break;
            }
        }
    }
    return output;
}

} // namespace KaihenLaunchTargets
