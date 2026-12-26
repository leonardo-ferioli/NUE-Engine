// What cellMsgDialog and cellOskDialog ask of the player. A port that can show it gives a host; without one every question is answered at once with its first button, a
// text keeps what the game proposed, and both go to the log. Owner: package ps3-sysutil.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace nue::legacy::ps3 {

class DialogHost {
public:
    enum class Buttons : uint32_t { None, Ok, YesNo };
    enum class Answer : uint32_t { Ok /* also yes */, No, Escape };
    virtual ~DialogHost() = default;
    // From a guest thread; neither waits. `answered` may be called from any thread, once. progress: 0 to 1 of up to two bars, -1 no bar.
    virtual void message(const std::string& text, Buttons buttons, std::function<void(Answer)> answered) = 0;
    virtual void progress(uint32_t bar, const std::string& text, float value) = 0;
    virtual void keyboard(const std::u16string& title, const std::u16string& initial, uint32_t max_length, std::function<void(Answer, std::u16string)> answered) = 0;
    virtual void close() = 0;                                   // the game took the dialog away
};
void set_dialog_host(DialogHost* host);                         // null: the answers above

}  // namespace nue::legacy::ps3
