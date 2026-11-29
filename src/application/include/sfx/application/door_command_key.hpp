#pragma once
#include "sfx/application/chat.hpp"

namespace sfx::application {

// Validate a Sysop's proposed shortcut. Stored Message Menu Y shortcuts still
// work alongside Your Message Scan and can be edited in place.
inline std::string door_command_key_problem(const ChatConfiguration& config,
        MenuId menu, char key, const ChatDoorCommand* editing) {
    if (key < 'A' || key > 'Z') return "Enter one letter from A to Z.";
    const auto& definition = menu_definition(menu);
    const std::string where = std::string(1, key) + " on " + std::string(definition.title);
    for (const auto& saved : config.commands) {
        if (&saved != editing && saved.menu == menu && saved.key == key) {
            return where + " is assigned to " + saved.name +
                (saved.enabled ? "." : " (disabled).") + " Choose another letter.";
        }
    }
    if (editing && editing->menu == MenuId::messages && editing->key == 'Y' &&
        menu == editing->menu && key == editing->key) return {};
    for (const auto& built_in : definition.commands) {
        if (key == built_in.key)
            return where + " is reserved for " + std::string(built_in.label) + ". Choose another letter.";
    }
    if (!available_door_command_key(menu, key))
        return where + " is reserved for Door Menu navigation. Choose another letter.";
    return {};
}
}
