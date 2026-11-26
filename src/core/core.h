#pragma once
// flowstate_core: what the parameter panel shows and how a row looks. Everything here can be
// rebuilt and reloaded while 3ds Max runs (flowstate/abi.h).
#include <max.h>
#include <iparamb2.h>

#include <string>
#include <vector>

#include "flowstate/abi.h"

namespace fscore {

// The shell's services; null before initialize().
const FsHostApi* Host();
void SetHost(const FsHostApi* host);
void Log(const std::wstring& text, bool listener = false);

// ---- rollout dialog templates (dialog_template.cpp) ---------------------------------------------
// A control of a rollout, as the plug-in's dialog resource declares it. Units are dialog units.
struct DialogControl {
    int id = 0;
    int x = 0, y = 0, width = 0, height = 0;
    unsigned style = 0;
    std::wstring type;  // "Button", "Static", "Edit", "ComboBox", or a custom class ("CustEdit")
    std::wstring text;

    bool IsStatic() const;
    bool IsCheckbox() const;
    bool IsRadio() const;
    bool IsGroupBox() const;
};

struct DialogTemplate {
    std::vector<DialogControl> controls;
    const DialogControl* Find(int id) const;
};

// The dialog resource `id` of `module`, parsed once and kept; null when the module has none.
const DialogTemplate* FindDialogTemplate(HINSTANCE module, int id);
void ForgetDialogTemplates();

// ---- the panel (schema.cpp, row_paint.cpp) ------------------------------------------------------
int Describe(ReferenceTarget* object, FsPanelSink sink);
int PaintRow(const FsRowPaint& paint);

}  // namespace fscore
