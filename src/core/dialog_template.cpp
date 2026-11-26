// Reads a rollout's dialog resource (DLGTEMPLATE / DLGTEMPLATEEX) straight from the plug-in that
// owns it. The template is what 3ds Max builds the rollout from, so it gives the labels, the order
// and the radio captions of the native panel without that panel having to exist.
#include "core.h"

#include <cstring>
#include <map>
#include <memory>
#include <utility>

namespace fscore {

namespace {

// Walks the template's bytes; every read is bounds-checked, a short resource just stops the parse.
class Reader {
public:
    Reader(const BYTE* data, size_t size) : data_(data), size_(size) {}

    bool ok() const { return ok_; }
    void Skip(size_t bytes) { Take(bytes); }
    void Align4() { pos_ = (pos_ + 3) & ~size_t(3); }

    WORD Word() {
        WORD value = 0;
        if (const BYTE* p = Take(sizeof(value))) std::memcpy(&value, p, sizeof(value));
        return value;
    }
    DWORD Dword() {
        DWORD value = 0;
        if (const BYTE* p = Take(sizeof(value))) std::memcpy(&value, p, sizeof(value));
        return value;
    }
    short Short() { return static_cast<short>(Word()); }

    // A string, or an ordinal: 0x0000 is empty, 0xFFFF is followed by the ordinal.
    std::wstring TextOrOrdinal(WORD* ordinal = nullptr) {
        if (ordinal) *ordinal = 0;
        const WORD first = Word();
        if (first == 0) return {};
        if (first == 0xFFFF) {
            const WORD value = Word();
            if (ordinal) *ordinal = value;
            return {};
        }
        std::wstring text(1, static_cast<wchar_t>(first));
        for (WORD c = Word(); ok_ && c != 0; c = Word()) text.push_back(static_cast<wchar_t>(c));
        return text;
    }

private:
    const BYTE* Take(size_t bytes) {
        if (!ok_ || pos_ + bytes > size_) {
            ok_ = false;
            return nullptr;
        }
        const BYTE* p = data_ + pos_;
        pos_ += bytes;
        return p;
    }

    const BYTE* data_;
    size_t size_;
    size_t pos_ = 0;
    bool ok_ = true;
};

const wchar_t* PredefinedClass(WORD ordinal) {
    switch (ordinal) {
        case 0x80: return L"Button";
        case 0x81: return L"Edit";
        case 0x82: return L"Static";
        case 0x83: return L"ListBox";
        case 0x84: return L"ScrollBar";
        case 0x85: return L"ComboBox";
        default: return L"";
    }
}

std::unique_ptr<DialogTemplate> Parse(const BYTE* data, size_t size) {
    auto result = std::make_unique<DialogTemplate>();
    Reader head(data, size);
    const bool extended = head.Word() == 1 && head.Word() == 0xFFFF;

    Reader in(data, size);
    DWORD style = 0;
    WORD count = 0;
    if (extended) {
        in.Skip(4);   // dlgVer, signature
        in.Skip(8);   // helpID, exStyle
        style = in.Dword();
        count = in.Word();
    } else {
        style = in.Dword();
        in.Skip(4);   // exStyle
        count = in.Word();
    }
    in.Skip(8);  // x, y, cx, cy
    in.TextOrOrdinal();  // menu
    in.TextOrOrdinal();  // window class
    in.TextOrOrdinal();  // title
    if (style & DS_SETFONT) {
        in.Skip(extended ? 6 : 2);  // point size (, weight, italic, charset)
        in.TextOrOrdinal();         // typeface
    }

    for (WORD i = 0; i < count && in.ok(); ++i) {
        in.Align4();
        DialogControl control;
        if (extended) {
            in.Skip(8);  // helpID, exStyle
            control.style = in.Dword();
        } else {
            control.style = in.Dword();
            in.Skip(4);  // exStyle
        }
        control.x = in.Short();
        control.y = in.Short();
        control.width = in.Short();
        control.height = in.Short();
        control.id = extended ? static_cast<int>(in.Dword() & 0xFFFF) : in.Word();
        WORD classOrdinal = 0;
        control.type = in.TextOrOrdinal(&classOrdinal);
        if (control.type.empty()) control.type = PredefinedClass(classOrdinal);
        control.text = in.TextOrOrdinal();
        in.Skip(in.Word());  // creation data
        if (in.ok()) result->controls.push_back(std::move(control));
    }
    return result;
}

std::map<std::pair<HINSTANCE, int>, std::unique_ptr<DialogTemplate>>& Cache() {
    static std::map<std::pair<HINSTANCE, int>, std::unique_ptr<DialogTemplate>> cache;
    return cache;
}

}  // namespace

bool DialogControl::IsStatic() const { return type == L"Static"; }

bool DialogControl::IsCheckbox() const {
    if (type != L"Button") return false;
    const unsigned kind = style & 0xF;
    return kind == BS_CHECKBOX || kind == BS_AUTOCHECKBOX || kind == BS_3STATE || kind == BS_AUTO3STATE;
}

bool DialogControl::IsRadio() const {
    if (type != L"Button") return false;
    const unsigned kind = style & 0xF;
    return kind == BS_RADIOBUTTON || kind == BS_AUTORADIOBUTTON;
}

bool DialogControl::IsGroupBox() const { return type == L"Button" && (style & 0xF) == BS_GROUPBOX; }

const DialogControl* DialogTemplate::Find(int id) const {
    for (const DialogControl& control : controls)
        if (control.id == id) return &control;
    return nullptr;
}

const DialogTemplate* FindDialogTemplate(HINSTANCE module, int id) {
    if (!module || id <= 0) return nullptr;
    auto& cache = Cache();
    const auto key = std::make_pair(module, id);
    const auto found = cache.find(key);
    if (found != cache.end()) return found->second.get();

    std::unique_ptr<DialogTemplate> parsed;
    if (HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(id), RT_DIALOG)) {
        const DWORD size = SizeofResource(module, resource);
        HGLOBAL loaded = LoadResource(module, resource);
        const BYTE* data = loaded ? static_cast<const BYTE*>(LockResource(loaded)) : nullptr;
        if (data && size >= 18) parsed = Parse(data, size);
    }
    // A missing template is remembered too, so it is looked up once.
    return cache.emplace(key, std::move(parsed)).first->second.get();
}

void ForgetDialogTemplates() { Cache().clear(); }

}  // namespace fscore
