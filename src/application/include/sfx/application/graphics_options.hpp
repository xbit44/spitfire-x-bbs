#pragma once

#include "sfx/application/terminal.hpp"

namespace sfx::application {
inline constexpr auto graphics_options_prompt =
    "Do you want [1] ANSI, [2] ASCII, [3] BIG, [4] APC Graphics?\n\n"
    "Your choice [1/2/3/4 or ? for help]\n(Enter = ANSI) > ";


inline constexpr auto builtin_graphics_help = R"HELP(>>>> SFX Graphics Options Help <<<<

ANSI
    The default on most BBSes, including SFX.
    Size   80x24 or 80x25 text (typical)
    Color  16 for menus, up to 256 for artwork on compatible terminals

ASCII
    Size   80x24 or 80x25 text (typical)
    Color  Plain text without color

IGS (Instant Graphics and Sound)
    Size   320x200 or 640x200 pixels
    Color  16 or 4 colors. Use an IGS-capable terminal such as SyncTERM 2.0.

BIG (Blue Instant Graphics)
    Size   640x200, 640x350, or 640x480 pixels
    Color  16 colors. Use a BIG-capable terminal such as SyncTERM 2.0.

APC Graphics (Application Program Command)
    Size   640x480 pixels (80x30 text) for SFX menus
    Color  24-bit RGB, up to 16.7 million colors
    Use a SyncTERM 2.0 build with JPEG XL support. Use your keyboard.
Press <ENTER> to return to Graphics Options.)HELP";

enum class CallerGraphicsChoice { ansi, ascii, igs, big, apc };

struct GraphicsPicker {
    TerminalKeyRequest request;
    std::vector<CallerGraphicsChoice> choices;

    CallerGraphicsChoice selected(char key) const {
        if (choices.size()==2 && request.identity=="prelogin.graphics")
            return key=='N' || key=='n' ? CallerGraphicsChoice::ascii : CallerGraphicsChoice::ansi;
        return choices.at(static_cast<std::size_t>(key-'1'));
    }
};

inline GraphicsPicker make_graphics_picker(GraphicsPickerOptions options,
    std::string_view current = {}, unsigned encoding = 0) {
    using Mode = CallerGraphicsChoice;
    GraphicsPicker picker;
    picker.choices = {Mode::ansi, Mode::ascii};
    if (options.igs) picker.choices.push_back(Mode::igs);
    if (options.big) picker.choices.push_back(Mode::big);
    if (options.apc) picker.choices.push_back(Mode::apc);
    const bool login = current.empty();
    if (login && picker.choices.size()==2) {
        picker.request = {"prelogin.graphics","Do you want ANSI COLOR GRAPHICS? [Y/n] ",
                          {'Y','y','N','n'},'Y'};
        return picker;
    }
    picker.request.identity = login ? "prelogin.graphics" : "menu.graphics";
    picker.request.default_key = login ? '1' : 'Q';
    picker.request.prompt = login ? "Do you want " :
        "\r\nGraphics: "+std::string(current)+"\r\n";
    constexpr std::string_view names[] = {"ANSI","ASCII","IGS","BIG","APC"};
    std::string keys;
    for (std::size_t i=0; i<picker.choices.size(); ++i) {
        const char key = static_cast<char>('1'+i);
        picker.request.allowed_keys.push_back(key);
        if (i) {
            picker.request.prompt += login ? ", " : "  ";
            keys += '/';
        }
        picker.request.prompt += '[';
        picker.request.prompt += key;
        picker.request.prompt += "] ";
        picker.request.prompt += names[static_cast<std::size_t>(picker.choices[i])];
        keys += key;
    }
    picker.request.allowed_keys.push_back('?');
    if (login) {
        picker.request.prompt += " Graphics?\n\nYour choice ["+keys+
            " or ? for help]\n(Enter = ANSI) > ";
    } else {
        picker.request.allowed_keys.insert(picker.request.allowed_keys.end(),{'6','7','8','Q','q'});
        picker.request.prompt += "  [?] Help\r\n\r\nTerminal Encoding: ";
        picker.request.prompt += encoding==2 ? "UTF-8" : encoding==1 ? "CP437" : "Auto";
        picker.request.prompt += "\r\n[6] Auto  [7] CP437  [8] UTF-8\r\n\r\n[Q] Back\r\n> ";
    }
    return picker;
}

inline TerminalOutcome apply_graphics_choice(ICallerTerminal& terminal, CallerGraphicsChoice choice) {
    const auto styled = terminal.set_text_style(choice==CallerGraphicsChoice::ascii
        ? TerminalTextStyle::plain : TerminalTextStyle::ogsf_ansi);
    if (styled!=TerminalOutcome::completed) return styled;
    constexpr const char* names[]={"ANSI","ASCII","IGS","BIG","APC"};
    terminal.selected_graphics=names[static_cast<unsigned>(choice)];
    switch (choice) {
    case CallerGraphicsChoice::igs: terminal.choose_igs(true); break;
    case CallerGraphicsChoice::big: terminal.choose_big(); break;
    case CallerGraphicsChoice::apc: terminal.choose_apc(); break;
    default: terminal.choose_igs(false); break;
    }
    return styled;
}

inline TerminalKeyResult read_graphics_options(ICallerTerminal& terminal, const TerminalKeyRequest& request,
    const std::function<TerminalOutcome()>& redraw = {}) {
    for (;;) {
        const auto choice = terminal.read_key(request);
        if (!valid_terminal_key_result(request,choice) || choice.key != '?') return choice;
        auto outcome = terminal.clear_screen();
        if (outcome == TerminalOutcome::completed) {
            auto document = terminal.graphics_help_document();
            if (document.text.empty()) document.text = builtin_graphics_help;
            if (request.identity=="menu.graphics") {
                const auto back=document.text.rfind("Press <ENTER>");
                document.text.insert(back==std::string::npos ? document.text.size() : back,
                    "\nTerminal Encoding saves to your account. Match your terminal.\n"
                    "[6] Auto detects each call, defaulting to CP437. [7] CP437  [8] UTF-8\n");
            }
            if (document.missing) document.text.insert(document.text.find('\n')+1,
                "Graphics help file is missing. Please let your Sysop know.");
            outcome = terminal.present({"graphics.help",std::move(document.text)});
        }
        if (outcome == TerminalOutcome::completed) outcome = terminal.pause({"graphics.help.return"});
        if (outcome == TerminalOutcome::completed)
            outcome = redraw ? redraw() : terminal.clear_screen();
        if (outcome != TerminalOutcome::completed) return {outcome,{}};
    }
}

// Only the authenticated Settings screen writes account preferences.
// The login picker keeps its own key set and default.
template<class Ports, class Changed>
bool run_graphics_settings(ICallerTerminal& terminal, GraphicsPickerOptions options,
    std::string current, const Ports& ports, Changed changed) {
    std::string feedback;
    for (;;) {
        const auto screen=ports.snapshot();
        if (!screen) return false;
        const auto& saved=screen->preferences;
        auto picker=make_graphics_picker(options,current,saved.preferences.encoding);
        if (!feedback.empty()) picker.request.prompt.insert(0,feedback+"\r\n");
        if (terminal.clear_screen()!=TerminalOutcome::completed) return false;
        const auto result=read_graphics_options(terminal,picker.request);
        if (!valid_terminal_key_result(picker.request,result) || !result.has_key()) return false;
        const auto key=*result.key;
        if (key=='Q' || key=='q') return true;
        if (key>='6' && key<='8') {
            auto next=saved.preferences;
            next.encoding=static_cast<std::uint8_t>(key-'6');
            if (next.encoding==saved.preferences.encoding) {
                feedback="Already selected.";
            } else {
                feedback=ports.save_preferences({saved.account_id,saved.revision,next,ports.utc_now()})
                    ? "Saved. Match the encoding in your terminal."
                    : "Not saved. Please try again.";
            }
            continue;
        }
        const auto mode=picker.selected(key);
        if (apply_graphics_choice(terminal,mode)!=TerminalOutcome::completed) return false;
        current=terminal.selected_graphics;
        changed(mode);
        feedback="Graphics updated for this call.";
    }
}
} // namespace sfx::application
