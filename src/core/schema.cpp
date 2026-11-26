// Describes one stack entry as the panel shows it: the entry's rollouts as sections, and in each
// the parameters 3ds Max puts in that rollout, labelled and ordered as there.
//
// Two sources, both static, so nothing here needs the modify panel:
//   the parameter block descriptor  which rollout a parameter sits in, its control and what
//                                   enables it;
//   the rollout's dialog template   the label next to that control, where it sits, and the
//                                   captions of radio buttons (dialog_template.cpp).
// A block without automatic UI (a Qt rollout, or one its plug-in builds by hand) has neither, and
// is listed whole under its own name.
#include "core.h"

#include <algorithm>
#include <cwctype>
#include <map>
#include <set>

namespace fscore {

namespace {

// More rows than this and only the first rollout starts open.
const int kCompactRowLimit = 24;

bool IsFloat(int t) {
    return t == TYPE_FLOAT || t == TYPE_ANGLE || t == TYPE_PCNT_FRAC || t == TYPE_WORLD || t == TYPE_COLOR_CHANNEL;
}
bool IsInt(int t) { return t == TYPE_INT || t == TYPE_TIMEVALUE || t == TYPE_RADIOBTN_INDEX || t == TYPE_INDEX; }

struct Row {
    IParamBlock2* block = nullptr;
    ParamID param = 0;
    int type = 0;
    int kind = kFsRowNumber;
    unsigned flags = 0;
    std::wstring name, label;
    std::vector<std::wstring> choiceLabels;
    std::vector<int> choiceValues;
    long position = 0;  // top to bottom, then left to right, as in the rollout
};

struct Section {
    std::wstring title, key;
    unsigned flags = 0;
    std::vector<Row> rows;
};

std::wstring Trim(std::wstring text) {
    while (!text.empty() && iswspace(text.back())) text.pop_back();
    size_t start = 0;
    while (start < text.size() && iswspace(text[start])) ++start;
    return text.substr(start);
}

// A control caption as a label: no accelerator marks, no trailing colon.
std::wstring Caption(const std::wstring& raw) {
    std::wstring out;
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == L'&') {
            if (i + 1 < raw.size() && raw[i + 1] == L'&') out.push_back(raw[++i]);
            continue;
        }
        out.push_back(raw[i]);
    }
    out = Trim(out);
    while (!out.empty() && out.back() == L':') out.pop_back();
    return Trim(out);
}

// "selByVertex" -> "Sel By Vertex": the last resort, when 3ds Max has no name for a parameter.
std::wstring Words(const std::wstring& name) {
    std::wstring out;
    for (size_t i = 0; i < name.size(); ++i) {
        const wchar_t c = name[i];
        if (c == L'_') {
            if (!out.empty() && out.back() != L' ') out.push_back(L' ');
            continue;
        }
        const bool startsWord =
            i > 0 && iswupper(c) && (iswlower(name[i - 1]) || (i + 1 < name.size() && iswlower(name[i + 1])));
        if (startsWord && !out.empty() && out.back() != L' ') out.push_back(L' ');
        out.push_back(out.empty() || out.back() == L' ' ? static_cast<wchar_t>(towupper(c)) : c);
    }
    return Trim(out);
}

// "voxelSize", "HideBooleanOnCreate": one word with capitals inside, not a name written for people.
bool IsIdentifier(const std::wstring& text) {
    bool inner = false;
    for (size_t i = 0; i < text.size(); ++i) {
        if (iswspace(text[i])) return false;
        if (i > 0 && iswupper(text[i]) && iswlower(text[i - 1])) inner = true;
        if (text[i] == L'_') inner = true;
    }
    return inner;
}

std::wstring ResourceText(ParamBlockDesc2* desc, int id) {
    if (!desc || !desc->cd || id == 0) return {};
    const MCHAR* text = desc->GetString(id);
    return text ? Caption(text) : std::wstring();
}

bool Overlaps(int a0, int a1, int b0, int b1) { return a0 < b1 && b0 < a1; }

// The text 3ds Max shows beside `anchor`: the nearest caption to its left on the same line.
// `ownedByCheckbox` is set when that caption is a checkbox: it names the checkbox's parameter,
// and the control beside it is the value that checkbox switches on.
std::wstring LabelLeftOf(const DialogTemplate& dialog, const DialogControl& anchor, bool& ownedByCheckbox) {
    const DialogControl* best = nullptr;
    for (const DialogControl& c : dialog.controls) {
        if (&c == &anchor || c.text.empty() || !(c.IsStatic() || c.IsCheckbox())) continue;
        if (c.x >= anchor.x) continue;
        if (!Overlaps(c.y, c.y + std::max(c.height, 8), anchor.y, anchor.y + std::max(anchor.height, 8))) continue;
        if (!best || c.x > best->x) best = &c;
    }
    ownedByCheckbox = best && best->IsCheckbox();
    return best ? Caption(best->text) : std::wstring();
}

// The caption of the group box that frames `inside`, the innermost when boxes nest.
std::wstring GroupAround(const DialogTemplate& dialog, const DialogControl& inside) {
    const DialogControl* best = nullptr;
    for (const DialogControl& c : dialog.controls) {
        if (!c.IsGroupBox() || c.text.empty()) continue;
        if (inside.x < c.x || inside.x >= c.x + c.width || inside.y < c.y || inside.y >= c.y + c.height) continue;
        if (!best || c.width * c.height < best->width * best->height) best = &c;
    }
    return best ? Caption(best->text) : std::wstring();
}

struct Rollout {
    MapID map = 0;
    int dialog = 0;
    int title = 0;
    int rollupFlags = 0;
    int section = -1;  // index into the block's sections once it has a row
};

std::wstring BlockKey(ParamBlockDesc2* desc) { return L"b" + std::to_wstring(static_cast<int>(desc->ID)); }

// Appends the sections of one parameter block.
void DescribeBlock(IParamBlock2* block, TimeValue time, std::vector<Section>& sections) {
    ParamBlockDesc2* desc = block->GetDesc();
    if (!desc) return;
    const bool autoUi = (desc->flags & P_AUTO_UI) != 0;
    const bool multiMap = (desc->flags & P_MULTIMAP) != 0;
    HINSTANCE module = desc->cd ? desc->cd->HInstance() : nullptr;

    std::vector<Rollout> rollouts;
    if (autoUi && multiMap) {
        for (int i = 0; i < desc->map_specs.Count(); ++i) {
            const auto& spec = desc->map_specs[i];
            rollouts.push_back({spec.map_id, spec.dlg_template, spec.title, spec.rollup_flags});
        }
    } else if (autoUi) {
        rollouts.push_back({0, desc->dlg_template, desc->title, desc->rollup_flags});
    }

    // A checkbox that is off greys the controls it enables.
    std::set<ParamID> disabled;
    for (int i = 0; i < block->NumParams(); ++i) {
        const ParamID id = block->IndextoID(i);
        const ParamDef& def = block->GetParamDef(id);
        if (def.enable_count <= 0 || !def.enable_ctrls || (def.type & TYPE_TAB)) continue;
        if (def.type != TYPE_BOOL && !IsInt(def.type)) continue;
        if (block->GetInt(id, time) != 0) continue;
        for (int k = 0; k < def.enable_count; ++k) disabled.insert(def.enable_ctrls[k]);
    }

    const size_t firstSection = sections.size();
    int settings = -1, other = -1, whole = -1;
    const auto sectionFor = [&](int& slot, const std::wstring& title, const std::wstring& suffix, unsigned flags) {
        if (slot < 0) {
            slot = static_cast<int>(sections.size());
            sections.push_back({title, BlockKey(desc) + suffix, flags, {}});
        }
        return slot;
    };

    for (int i = 0; i < block->NumParams(); ++i) {
        const ParamID id = block->IndextoID(i);
        const ParamDef& def = block->GetParamDef(id);
        if (def.type & TYPE_TAB) continue;
        if (!IsFloat(def.type) && !IsInt(def.type) && def.type != TYPE_BOOL) continue;
        if (def.flags & P_OBSOLETE) continue;

        Row row;
        row.block = block;
        row.param = id;
        row.type = def.type;
        row.name = def.int_name ? def.int_name : L"";
        row.kind = def.type == TYPE_BOOL ? kFsRowToggle : kFsRowNumber;
        row.position = 1000000L + i;  // after every control that has a place
        if (disabled.count(id)) row.flags |= kFsRowDisabled;

        const bool hasControl = autoUi && def.ctrl_count > 0 && def.ctrl_IDs;
        Rollout* rollout = nullptr;
        if (hasControl) {
            const MapID map = multiMap && def.maps.Count() > 0 ? def.maps[0] : 0;
            for (Rollout& r : rollouts)
                if (r.map == map) {
                    rollout = &r;
                    break;
                }
        }

        if (hasControl) {
            if (IsInt(def.type) && (def.ctrl_type == TYPE_SINGLECHECKBOX || def.ctrl_type == TYPE_CHECKBUTTON))
                row.kind = kFsRowToggle;
            const DialogTemplate* dialog = rollout ? FindDialogTemplate(module, rollout->dialog) : nullptr;
            const DialogControl* anchor = dialog ? dialog->Find(def.ctrl_IDs[0]) : nullptr;
            if (anchor) {
                row.position = static_cast<long>(anchor->y) * 4096L + anchor->x;
                if (def.ctrl_type == TYPE_RADIO && IsInt(def.type)) {
                    for (int k = 0; k < def.ctrl_count; ++k) {
                        const DialogControl* radio = dialog->Find(def.ctrl_IDs[k]);
                        if (!radio || radio->text.empty()) continue;
                        row.choiceLabels.push_back(Caption(radio->text));
                        row.choiceValues.push_back(def.val_bits ? def.val_bits[k] : k);
                    }
                    if (row.choiceLabels.size() >= 2) row.kind = kFsRowChoice;
                    row.label = GroupAround(*dialog, *anchor);
                } else if (anchor->IsCheckbox() || (!anchor->IsStatic() && !anchor->text.empty() &&
                                                    def.ctrl_type != TYPE_SPINNER)) {
                    row.label = Caption(anchor->text);
                } else {
                    bool ownedByCheckbox = false;
                    row.label = LabelLeftOf(*dialog, *anchor, ownedByCheckbox);
                    // "[x] By Angle: [45]": the checkbox row already reads "By Angle", so the
                    // value takes the parameter's own name ("Select Angle").
                    if (ownedByCheckbox) {
                        const std::wstring own = Caption(block->GetLocalName(id).data());
                        if (!own.empty() && own != row.label) row.label = own;
                    }
                }
            }
        }
        if (row.label.empty()) row.label = Caption(block->GetLocalName(id).data());
        // A plug-in that gave the parameter no name of its own hands back an identifier.
        if (row.label.empty()) row.label = row.name;
        if (IsIdentifier(row.label)) row.label = Words(row.label);

        int target;
        if (!autoUi) {
            std::wstring title = block->GetLocalName() ? Caption(block->GetLocalName()) : std::wstring();
            target = sectionFor(whole, title.empty() ? std::wstring(L"Parameters") : title, L"", 0);
        } else if (rollout) {
            if (rollout->section < 0) {
                rollout->section = static_cast<int>(sections.size());
                std::wstring title = ResourceText(desc, rollout->title);
                const unsigned flags = (rollout->rollupFlags & APPENDROLL_CLOSED) ? kFsSectionCollapsed : 0;
                sections.push_back({title.empty() ? std::wstring(L"Parameters") : title,
                                    BlockKey(desc) + L"." + std::to_wstring(static_cast<int>(rollout->map)), flags, {}});
            }
            target = rollout->section;
        } else if (hasControl) {
            // In a dialog 3ds Max opens on demand (a settings caddy), not in a rollout.
            target = sectionFor(settings, L"Settings", L".settings", kFsSectionCollapsed);
        } else {
            // No control at all: 3ds Max never shows it.
            target = sectionFor(other, L"Other", L".other", kFsSectionCollapsed);
        }
        sections[target].rows.push_back(std::move(row));
    }

    // Rollouts in the order 3ds Max stacks them, then the on-demand and unshown parameters.
    const auto rank = [&](const Section& s) {
        for (size_t r = 0; r < rollouts.size(); ++r)
            if (rollouts[r].section >= 0 &&
                s.key == BlockKey(desc) + L"." + std::to_wstring(static_cast<int>(rollouts[r].map)))
                return static_cast<int>(r);
        if (settings >= 0 && s.key == BlockKey(desc) + L".settings") return 100000;
        if (other >= 0 && s.key == BlockKey(desc) + L".other") return 100001;
        return 0;
    };
    std::stable_sort(sections.begin() + firstSection, sections.end(),
                     [&](const Section& a, const Section& b) { return rank(a) < rank(b); });
    for (size_t s = firstSection; s < sections.size(); ++s)
        std::stable_sort(sections[s].rows.begin(), sections[s].rows.end(),
                         [](const Row& a, const Row& b) { return a.position < b.position; });
}

void EmitRow(const Row& row, FsPanelSink sink) {
    std::vector<FsChoice> choices;
    for (size_t i = 0; i < row.choiceLabels.size(); ++i) choices.push_back({row.choiceLabels[i].c_str(), row.choiceValues[i]});
    FsRow out{};
    out.block = row.block;
    out.param = row.param;
    out.type = row.type;
    out.kind = row.kind;
    out.flags = row.flags;
    out.name = row.name.c_str();
    out.label = row.label.c_str();
    out.choices = choices.empty() ? nullptr : choices.data();
    out.choiceCount = static_cast<int>(choices.size());
    sink.row(sink.ctx, &out);
}

}  // namespace

int Describe(ReferenceTarget* object, FsPanelSink sink) {
    if (!object || !sink.row || !sink.section) return 0;
    Interface* ip = GetCOREInterface();
    const TimeValue time = ip ? ip->GetTime() : 0;

    std::vector<IParamBlock2*> blocks;
    for (int b = 0; b < object->NumParamBlocks(); ++b)
        if (IParamBlock2* block = object->GetParamBlock(b)) blocks.push_back(block);
    if (blocks.empty()) {
        for (int r = 0; r < object->NumRefs(); ++r) {
            RefTargetHandle ref = object->GetReference(r);
            if (ref && ref->SuperClassID() == PARAMETER_BLOCK2_CLASS_ID) blocks.push_back(static_cast<IParamBlock2*>(ref));
        }
    }
    // Nothing the descriptors can describe (a version 1 block): the shell lists the entry itself.
    if (blocks.empty()) return 0;

    std::vector<Section> sections;
    for (IParamBlock2* block : blocks) DescribeBlock(block, time, sections);
    sections.erase(std::remove_if(sections.begin(), sections.end(), [](const Section& s) { return s.rows.empty(); }),
                   sections.end());

    int total = 0;
    for (const Section& s : sections) total += static_cast<int>(s.rows.size());
    if (total == 0) return 0;

    // One rollout needs no heading of its own: its rows sit directly under the stack entry.
    if (sections.size() == 1 && !(sections[0].flags & kFsSectionCollapsed)) {
        for (const Row& row : sections[0].rows) EmitRow(row, sink);
        return total;
    }
    for (size_t i = 0; i < sections.size(); ++i) {
        const Section& s = sections[i];
        unsigned flags = s.flags;
        if (total > kCompactRowLimit && i > 0) flags |= kFsSectionCollapsed;
        const FsSection out = {s.title.c_str(), s.key.c_str(), flags};
        sink.section(sink.ctx, &out);
        for (const Row& row : s.rows) EmitRow(row, sink);
    }
    return total;
}

}  // namespace fscore
