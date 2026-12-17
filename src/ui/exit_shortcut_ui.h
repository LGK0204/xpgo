#pragma once
#ifdef __SWITCH__

#include <borealis.hpp>
#include "../input/button_mapping.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace lunar::ui {

inline brls::SelectorCell* makeExitShortcutSelector() {
    std::vector<uint64_t> masks;
    std::vector<std::string> labels;
    for (size_t i = 0; i < input::exitChordPresetCount(); ++i) {
        const uint64_t mask = input::exitChordPresetMask(i);
        masks.push_back(mask);
        labels.push_back(input::formatHidButtonMask(mask));
    }
    const uint64_t current = input::currentExitChord();
    auto found = std::find(masks.begin(), masks.end(), current);
    int selected = 0;
    if (found == masks.end()) {
        masks.push_back(current);
        labels.push_back(input::formatHidButtonMask(current));
        selected = static_cast<int>(masks.size() - 1);
    } else {
        selected = static_cast<int>(std::distance(masks.begin(), found));
    }

    auto* cell = new brls::SelectorCell();
    cell->init(brls::getStr("lunarnx/settings/exit_shortcut"), labels, selected,
        [masks = std::move(masks)](int index) {
            if (index < 0 || index >= static_cast<int>(masks.size())) return;
            const uint64_t mask = masks[static_cast<size_t>(index)];
            if (!input::saveExitChord(mask)) {
                brls::Application::notify(
                    brls::getStr("lunarnx/settings/exit_shortcut_save_failed"));
                return;
            }
            brls::Application::notify(brls::getStr(
                "lunarnx/settings/exit_shortcut_saved",
                input::formatHidButtonMask(mask)));
        });
    return cell;
}

} // namespace lunar::ui

#endif
