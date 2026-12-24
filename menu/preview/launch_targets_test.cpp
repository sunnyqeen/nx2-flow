#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "lfs/launch_targets.h"

namespace {
int checked = 0;
int failed = 0;
void check(bool value, const char* name) {
    ++checked;
    if (!value) std::printf("FAILED: %s\n", name), ++failed;
}
}

int main() {
    using namespace KaihenLaunchTargets;

    check(validName("game_1"), "valid target name");
    check(!validName("bad name"), "unsupported name character");

    std::string normalized;
    check(validRoot("sdmc:/nx2-flow/games/test", 0x0400486024dec000ull, normalized),
          "absolute sdmc root");
    check(normalized == "/nx2-flow/games/test", "sdmc prefix normalized");
    check(!validRoot("../switch/game", 0x0400486024dec000ull, normalized),
          "relative root rejected");
    check(!validRoot("/switch/C:\\game", 0x0400486024dec000ull, normalized),
          "prohibited root character rejected");
    check(!validRoot("/switch//game", 0x0400486024dec000ull, normalized),
          "duplicate path separators rejected");
    check(validRoot("/switch/{folder_id}/{folder_id}", 0x0400486024dec000ull, normalized),
          "repeated folder placeholders expanded");

    std::vector<std::uint64_t> ids;
    check(parseFolderIds("0400486024dec001,0100b8e016f76000,0400486024decfff", ids),
          "folder IDs parsed and distinct");
    check(ids.size() == 2 && ids[0] == 0x0400486024dec000ull,
          "program IDs normalized to folder IDs");

    const std::vector<std::pair<std::uint64_t, std::string>> donors{
        {0x0400486024dec000ull, "Other"}, {0x0100b8e016f76000ull, "Host"}};
    check(nextDonor(donors, 0x0100b8e016f76001ull, 0, 1) == donors[1].first,
          "first choice is the compatible current host");
    check(nextDonor(donors, donors[1].first, donors[1].first, 1) == donors[0].first &&
              nextDonor(donors, donors[1].first, donors[1].first, -1) == donors[0].first,
          "donor selection cycles to the other installed title");
    check(nextDonor(donors, 0, 0, 1) == donors[0].first &&
              nextDonor(donors, 0, 0, -1) == donors[1].first,
          "without a compatible host the first selection is not skipped");
    check(nextDonor({}, donors[1].first, 0, 1) == 0,
          "an empty donor list has no selection");

    std::vector<std::string> existing{"game", "game_0000000000000001"};
    const std::string generated = validIdentifier("Unsupported / title", 1, existing);
    check(generated == "Unsupportedtitle", "unsupported title characters removed");
    existing = {"game", "game_0000000000000001", "x"};
    const std::string collision = validIdentifier("!!!", 1, existing);
    check(validName(collision) &&
              std::find(existing.begin(), existing.end(), collision) == existing.end(),
          "identifier collisions remain unique even with short existing names");

    const std::string original =
        "; header\n[target.one]\nfolder_id = 0400486024dec000\nkey = L\nroot_path = /one\n"
        "# keep\n[target.other]\nfolder_id = 0100b8e016f76000\nkey = X\nroot_path = /other\n";
    std::size_t position = 0;
    std::string warning;
    const std::string edited = setTarget(original, "one", "Y",
                                         0x0400486024dec000ull, "/one",
                                         position, warning);
    check(edited.find("key = Y") != std::string::npos, "target key updated");
    check(edited.find("# keep") != std::string::npos, "unrelated comment preserved");
    check(edited.find("[target.other]") != std::string::npos, "unrelated target preserved");

    std::string button;
    check(parseButton("ZL", button) && button == "ZL", "recognized button");
    check(!parseButton("L+ZL", button), "button combos rejected");

    check(effectiveHbloaderKey("") == "R", "hbmenu default key");
    check(effectiveHbloaderKey("[other]\noverride_key = L\n[hbloader]\noverride_key = ZR\n") == "ZR",
          "effective hbmenu override key");
    check(effectiveHbloaderKey("[hbloader]\noverride_key = invalid\n") == "R",
          "invalid hbmenu override keeps default");

    const std::string withComments =
        "; header\n[target.one]\n; preserve this note\nunknown = keep me\n"
        "folder_id = 0400486024dec000\nkey = L\nroot_path = /one\n"
        "[target.other]\nfolder_id = 0100b8e016f76000\nkey = X\nroot_path = /other\n";
    const std::string commentEdit = setTarget(withComments, "one", "Y",
                                               0x0400486024dec000ull, "/one",
                                               position, warning);
    check(commentEdit.find("; preserve this note") != std::string::npos,
          "managed section comments preserved");
    check(commentEdit.find("unknown = keep me") != std::string::npos,
          "unrecognized section data preserved");
    std::vector<TargetSection> editedSections = sections(commentEdit);
    ParsedTarget editedTarget;
    check(editedSections.size() == 2 && parseTarget(editedSections[0], editedTarget) &&
              editedTarget.button == "Y",
          "appended managed values take effect without dropping prior data");

    const std::string interleaved =
        "[target.one]\nfolder_id = 0400486024dec000\nkey = L\nroot_path = /one\n"
        "[unrelated]\nthing = keep\n"
        "[target.two]\nfolder_id = 0400486024ded000\nkey = X\nroot_path = /two\n";
    editedSections = sections(interleaved);
    check(editedSections.size() == 2 &&
              editedSections[0].text.find("[unrelated]") == std::string::npos &&
              parseTarget(editedSections[0], editedTarget) && editedTarget.button == "L",
          "unrelated sections do not extend the preceding target");
    const std::string interleavedEdit = setTarget(interleaved, "one", "Y",
                                                    0x0400486024dec000ull, "/one",
                                                    position, warning);
    editedSections = sections(interleavedEdit);
    check(editedSections.size() == 2 && parseTarget(editedSections[0], editedTarget) &&
              editedTarget.button == "Y" &&
              interleavedEdit.find("[unrelated]\nthing = keep\n[target.two]") != std::string::npos,
          "editing a target leaves interleaved unrelated sections intact");
    const std::string malformedLine =
        "[target.one]\nfolder_id = 0400486024dec000\nbad line\nkey = L\nroot_path = /one\n";
    editedSections = sections(malformedLine);
    check(parseTarget(editedSections[0], editedTarget),
          "malformed non-key lines are ignored as in kaiHEN");
    const std::string invalidEarlierRoot =
        "[target.one]\nfolder_id = 0400486024dec000\nkey = L\nroot_path = relative\nroot_path = /one\n";
    editedSections = sections(invalidEarlierRoot);
    check(!parseTarget(editedSections[0], editedTarget),
          "an invalid earlier root invalidates the target as in kaiHEN");

    const std::string existingRoots =
        "[target.other]\nfolder_id = 0400486024dec000\nkey = L\nroot_path = /other\n"
        "[target.game]\nfolder_id = 0100b8e016f76000\nkey = X\nroot_path = sdmc:/nx2-flow/games/test/\n";
    ParsedTarget matchedTarget;
    std::uint64_t matchedFolder = 0;
    check(findTargetByRoot(existingRoots, "/nx2-flow/games/test", matchedTarget, &matchedFolder) ==
              RootMatch::Unique && matchedTarget.name == "game" && matchedTarget.button == "X" &&
              matchedFolder == 0x0100b8e016f76000ull,
          "existing target is found by normalized root, not donor or name");
    check(findTargetByRoot(existingRoots, "/nx2-flow/games/missing", matchedTarget) == RootMatch::None,
          "unmatched game root does not load another target");
    const std::string templatedRoot =
        "[target.template]\nfolder_id = 0400486024dec000,0100b8e016f76000\n"
        "key = Y\nroot_path = /nx2-flow/{folder_id}\n";
    check(findTargetByRoot(templatedRoot, "/nx2-flow/0100b8e016f76000", matchedTarget, &matchedFolder) ==
              RootMatch::Unique && matchedFolder == 0x0100b8e016f76000ull &&
              matchedTarget.folderIds.size() == 2,
          "placeholder roots select the matching folder without losing other donors");
    check(!targetMatchesRoot(matchedTarget, "/nx2-flow/0100b8e016f76000", 0x0400486024dec000ull),
          "a different donor does not match an expanded root");
    const std::string ambiguousRoots = existingRoots +
        "[target.also]\nfolder_id = 0400486024dec000\nkey = Y\nroot_path = /nx2-flow/games/test\n";
    check(findTargetByRoot(ambiguousRoots, "/nx2-flow/games/test", matchedTarget) == RootMatch::Ambiguous,
          "multiple targets for a game root are reported as ambiguous");

    const std::string fiveTargets =
        "[target.one]\nfolder_id = 0400486024dec000\nkey = L\nroot_path = /one\n"
        "[target.two]\nfolder_id = 0400486024ded000\nkey = X\nroot_path = /two\n"
        "[target.three]\nfolder_id = 0400486024dee000\nkey = Y\nroot_path = /three\n"
        "[target.four]\nfolder_id = 0400486024def000\nkey = ZL\nroot_path = /four\n";
    const std::string moved = setTarget(fiveTargets, "five", "ZR",
                                         0x0400486024dec000ull, "/five",
                                         position, warning);
    editedSections = sections(moved);
    check(position == 5 && editedSections.size() == 5 &&
              editedSections.front().name == "five",
          "fifth target is moved to the front");
    check(!warning.empty(), "moving fifth target reports button precedence");

    const std::string commentBeforeFifth =
        "[target.one]\nfolder_id = 0400486024dec000\nkey = L\nroot_path = /one\n"
        "[target.two]\nfolder_id = 0400486024ded000\nkey = X\nroot_path = /two\n"
        "[target.three]\nfolder_id = 0400486024dee000\nkey = Y\nroot_path = /three\n"
        "[target.four]\nfolder_id = 0400486024def000\nkey = ZL\nroot_path = /four\n"
        "; belongs to target five\n[target.five]\nfolder_id = 0400486024df0000\n"
        "key = ZR\nroot_path = /five\n";
    const std::string commentMoved = setTarget(commentBeforeFifth, "five", "ZR",
                                                0x0400486024df0000ull, "/five",
                                                position, warning);
    check(commentMoved.rfind("; belongs to target five\n[target.five]", 0) == 0,
          "comments immediately before a moved section stay with it");

    const std::string duplicateName =
        "[target.same]\nkey = L\n[target.same]\nkey = X\n";
    check(setTarget(duplicateName, "same", "Y", 0x0400486024dec000ull,
                    "/same", position, warning).empty(),
          "duplicate target names fail safe");

    std::printf("launch target checks: %d, failed: %d\n", checked, failed);
    return failed ? 1 : 0;
}
