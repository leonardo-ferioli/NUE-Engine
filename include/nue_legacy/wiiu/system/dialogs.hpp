// What erreula (error messages) and swkbd (the software keyboard) ask of the player. A port that can show it gives a host; without one every question is answered at once
// with its first button, a text keeps what the game proposed, and both go to the log. Owner: package wiiu-apps.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace nue::legacy::wiiu {

class DialogHost {
public:
    virtual ~DialogHost() = default;
    // Neither waits. `answered` may be called from any thread, once.
    virtual void message(const std::u16string& text, const std::u16string& first_button, const std::u16string& second_button, std::function<void(bool first)> answered) = 0;
    virtual void keyboard(const std::u16string& title, const std::u16string& initial, uint32_t max_length, std::function<void(bool confirmed, std::u16string)> answered) = 0;
    virtual void close() = 0;                                   // the game took the dialog away
};
void set_dialog_host(DialogHost* host);                         // null: the answers above

}  // namespace nue::legacy::wiiu
