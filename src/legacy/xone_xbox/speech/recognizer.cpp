// Windows.Xbox.Speech.Recognition.SpeechRecognizerFactory: commands spoken to the console's sensor. There is no sensor and no recognizer: no factory for any language.
#include "module.hpp"
#include "support/object.hpp"

namespace nue::legacy::xone::xbox::speech {
namespace {
struct IFactoryStatics;
class Factories final : public XboxObject<Factories, Interface<IFactoryStatics>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Speech.Recognition.SpeechRecognizerFactory";
    static constexpr Guid kIids[] = {{0x9D99295C, 0xECD0, 0x44E5, {0x9F, 0x3D, 0x61, 0x30, 0xAC, 0xFF, 0x3A, 0x18}}};
    Factories() { Interface<IFactoryStatics>::vtable = vtable_partial<Interface<IFactoryStatics>, 12, NUE_XONE_IINSPECTABLE(Factories), &Factories::GetFactory>("ISpeechRecognizerFactoryStatics"); }
    // Success with no object: the title that this was read from looks whether it got one and does without voice. What a console answers for a language it lacks is not known.
    HResult GetFactory(uint16_t, void** out) { if (!out) return E_Pointer; *out = nullptr; return S_Ok; }
};
}  // namespace
void add_recognizer() { add_class<Factories>(); }
}  // namespace nue::legacy::xone::xbox::speech
