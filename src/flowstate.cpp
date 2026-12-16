// The supported Max versions run on Windows 10+. The SDK still defaults these
// to Windows 7, which hides the per-monitor DPI APIs from Windows headers.
#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <max.h>
#include <gup.h>
#include <iparamb2.h>
#include <plugapi.h>
#include <maxapi.h>
#include <modstack.h>
#include <object.h>
#include <actiontable.h>
#include <custcont.h>
#include <iparamm2.h>
#include <iepoly.h>
#include <igrip.h>
#include <splshape.h>
#include <triobj.h>
#include <polyobj.h>
#include <mnmesh.h>
#include <mesh.h>
#include <channels.h>
#include <cmdmode.h>
#include <notify.h>
#include <maxscript/maxscript.h>
#include <hold.h>
#include <windowsx.h>
#include "powershader.h"
#include "modstack.h"
#include "normalize_edges/normalize_poly.h"
#include "modifiers/loop_subdivision/loop_subdivision.h"
#include "flowstate/abi.h"
#include "core_host.h"
#include <cmath>
#include <cerrno>
#include <climits>
#include <cfloat>
#include <atomic>
#include <string>
#include <vector>
#include <set>
#include <map>

#define PPARAM_CLASS_ID  Class_ID(0x7A1CE200, 0x3B4D5E6F)
#define PPARAM_NAME      _T("PowerParams")
#define PPARAM_CATEGORY  _T("MCP")

extern HINSTANCE hInstance;
HINSTANCE hInstance = nullptr;

static const ActionTableId   kTableId   = 0x7A1CE201;
static const ActionContextId kContextId = 0x7A1CE202;
static const TCHAR*          kActionCategory = _T("flowstate");
static const int             kToggleId          = 1;
static const int             kOrbitCycleId      = 2;
static const int             kAutoOffId         = 3;
static const int             kAutoStandardId    = 4;
static const int             kAutoSelectedId    = 5;
static const int             kAutoPOIId         = 6;
static const int             kAutoDynamicId     = 7;
static const int             kSetOrbitId        = 8;
static const int             kSetSelectedId     = 9;
static const int             kSetSubObjectId    = 10;
static const int             kSetPOIId          = 11;
static const int             kReloadSettingsId  = 12;
static const int             kShaderSearchId    = 13;
static const int             kMacroSearchId     = 14;

// ── Config ──────────────────────────────────────────────────────
static const TCHAR* kWndClass = _T("PowerParamsPanel");
static int g_panelScalePercent = 100;
static int g_uiScalePercent = 100;
static UINT g_panelDpi = USER_DEFAULT_SCREEN_DPI;
static const int kMinPanelScale = 75;
static const int kMaxPanelScale = 250;

static int UiPx(int dip) {
    return MulDiv(dip, (int)g_panelDpi * g_uiScalePercent, 9600);
}

// Only our windows opt into per-monitor DPI. Never change Max's process DPI mode.
class PanelDpiScope {
    DPI_AWARENESS_CONTEXT previous_;
public:
    PanelDpiScope() : previous_(SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {}
    ~PanelDpiScope() { if (previous_) SetThreadDpiAwarenessContext(previous_); }
};

static int kPad       = 10;
static int kLineH     = 24;
static int kGroupGap  = 6;
static int kEditW     = 96;
static int kEditH     = 22;
static const int kMaxParams = 50;
static int kMinW      = 320;
static const UINT_PTR kPB1FallbackTimerId = 0x4653;
static const UINT_PTR kRetuneSetTimerId = 0x4654;
static const UINT kPB1FallbackMs = 2000;
static int kBtnW      = 30;    // side button width
static int kBtnH      = 20;    // side button height
static int kBtnGap    = 2;     // gap between side buttons
static int kSideGap   = 4;     // gap between button strip and panel
static int kMaxPanelH = 700;
static int kFavLabelH = 11;
static int kFavCellW  = 72;
static int kFavCellH  = 37;
static int kFavGap    = 3;

static void UpdatePanelMetrics() {
    kPad = UiPx(10);
    kLineH = UiPx(24); kGroupGap = UiPx(6);
    kEditW = UiPx(96); kEditH = UiPx(22); kMinW = UiPx(320);
    kBtnW = UiPx(30); kBtnH = UiPx(20); kBtnGap = UiPx(2);
    kSideGap = UiPx(4); kMaxPanelH = UiPx(700);
    kFavLabelH = UiPx(11); kFavCellW = UiPx(72); kFavGap = UiPx(3);
    kFavCellH = kFavLabelH + kEditH + UiPx(4);
}

// Theme colors
static COLORREF kBg        = RGB(215, 218, 222);
static COLORREF kBorder    = RGB(140, 145, 150);
static COLORREF kAccent    = RGB(150, 155, 165);
static COLORREF kGroupClr  = RGB(40, 40, 40);
static COLORREF kLabelClr  = RGB(60, 60, 60);
static COLORREF kValueClr  = RGB(20, 20, 20);
static COLORREF kEditBg    = RGB(240, 242, 245);
static COLORREF kEditFocus = RGB(255, 255, 255);
static COLORREF kCloseHov  = RGB(180, 50, 50);
static COLORREF kBtnBg     = RGB(225, 228, 232);
static COLORREF kBtnHov    = RGB(240, 242, 245);
static COLORREF kBtnAct    = RGB(180, 185, 190);

static void UpdateTheme(bool light) {
    if (light) {
        kBg        = RGB(215, 218, 222);
        kBorder    = RGB(140, 145, 150);
        kAccent    = RGB(150, 155, 165);
        kGroupClr  = RGB(40, 40, 40);
        kLabelClr  = RGB(60, 60, 60);
        kValueClr  = RGB(20, 20, 20);
        kEditBg    = RGB(240, 242, 245);
        kEditFocus = RGB(255, 255, 255);
        kCloseHov  = RGB(180, 50, 50);
        kBtnBg     = RGB(225, 228, 232);
        kBtnHov    = RGB(240, 242, 245);
        kBtnAct    = RGB(180, 185, 190);
    } else {
        kBg        = RGB(56, 56, 56);
        kBorder    = RGB(42, 42, 42);
        kAccent    = RGB(38, 148, 168);   // teal
        kGroupClr  = RGB(190, 190, 190);
        kLabelClr  = RGB(195, 195, 195);
        kValueClr  = RGB(230, 230, 230);
        kEditBg    = RGB(42, 42, 42);
        kEditFocus = RGB(48, 58, 65);
        kCloseHov  = RGB(200, 60, 60);
        kBtnBg     = RGB(68, 68, 68);
        kBtnHov    = RGB(80, 80, 80);
        kBtnAct    = RGB(38, 148, 168);   // active = teal
    }
}

static std::wstring MakeParamLabel(const MCHAR* rawName) {
    if (!rawName || !rawName[0]) return L"?";
    std::wstring label(rawName);
    for (auto& ch : label) {
        if (ch == L'_') ch = L' ';
    }
    return label;
}

static bool GetSelectionAnchor(Interface* ip, Point3& anchor) {
    if (!ip) return false;
    int selCount = ip->GetSelNodeCount();
    if (selCount <= 0) return false;

    anchor = Point3(0.0f, 0.0f, 0.0f);
    int validCount = 0;
    TimeValue t = ip->GetTime();
    for (int i = 0; i < selCount; ++i) {
        INode* nd = ip->GetSelNode(i);
        if (!nd) continue;
        anchor += nd->GetNodeTM(t).GetTrans();
        ++validCount;
    }
    if (validCount <= 0) return false;
    anchor /= (float)validCount;
    return true;
}

enum ScreenGrabState {
    SCREEN_GRAB_NONE = 0,
    SCREEN_GRAB_PENDING,
    SCREEN_GRAB_ACTIVE,
};

enum ScreenGrabTarget {
    SCREEN_GRAB_TARGET_NONE = 0,
    SCREEN_GRAB_TARGET_NODES,
    SCREEN_GRAB_TARGET_SUBOBJECT,
};

static ScreenGrabState g_screenGrabState = SCREEN_GRAB_NONE;
static ScreenGrabTarget g_screenGrabTarget = SCREEN_GRAB_TARGET_NONE;
static HWND            g_screenGrabViewHwnd = nullptr;
static POINT           g_screenGrabPendingStartPt = { 0, 0 };
static POINT           g_screenGrabLastScreenPt = { 0, 0 };
static BaseObject*      g_screenGrabEditObj = nullptr;
static bool             g_screenGrabHoldStarted = false;
static bool             g_screenGrabMoved = false;
enum AutoOrbitMode {
    AUTO_ORBIT_OFF      = 0,
    AUTO_ORBIT_STANDARD = 1,
    AUTO_ORBIT_SELECTED = 2,
    AUTO_ORBIT_POI      = 3,
    AUTO_ORBIT_DYNAMIC  = 4,
};
static AutoOrbitMode    g_autoOrbitMode = AUTO_ORBIT_OFF;
static bool             g_autoOrbitNotifyRegistered = false;

static void ShowOSD(const std::wstring& text);
static void HideOSD();

static bool TryGetViewportFromScreenPoint(const POINT& screenPt, HWND& viewHwnd, POINT* ptLocal = nullptr) {
    viewHwnd = nullptr;
#if MAX_VERSION_MAJOR >= 28  // Interface17::GetViewportFromScreenCoord is 2026+ only
    if (Interface17* ip17 = GetCOREInterface17()) {
        int panelIndex = 0, vptIndex = 0, vptID = 0;
        POINT localPt{};
        INode* hitNode = nullptr;
        if (ip17->GetViewportFromScreenCoord(screenPt, panelIndex, vptIndex, vptID, localPt, viewHwnd, &hitNode)
            && viewHwnd && IsWindow(viewHwnd)) {
            if (ptLocal) *ptLocal = localPt;
            return true;
        }
    }
#endif

    Interface* ip = GetCOREInterface();
    if (!ip) return false;
    ViewExp& vpt = ip->GetActiveViewExp();
    viewHwnd = vpt.GetHWnd();
    if (!viewHwnd || !IsWindow(viewHwnd)) return false;
    if (ptLocal) {
        *ptLocal = screenPt;
        ScreenToClient(viewHwnd, ptLocal);
    }
    return true;
}

static bool GetScreenGrabAnchor(Interface* ip, Point3& anchor) {
    if (!ip) return false;

    if (ip->GetSubObjectLevel() > 0) {
        if (Interface11* ip11 = GetCOREInterface11()) {
            Matrix3 gizmoTM = ip11->GetTransformGizmoTM();
            anchor = gizmoTM.GetTrans();
            return true;
        }
    }

    return GetSelectionAnchor(ip, anchor);
}

static bool GetScreenGrabDelta(HWND viewHwnd, const POINT& prevScreenPt, const POINT& screenPt,
    Point3& delta, Matrix3& tmAxis) {
    Interface* ip = GetCOREInterface();
    if (!ip || !viewHwnd || !IsWindow(viewHwnd)) return false;

    Point3 anchor(0.0f, 0.0f, 0.0f);
    if (!GetScreenGrabAnchor(ip, anchor))
        return false;

    ViewExp& vpt = ip->GetViewExp(viewHwnd);
    Matrix3 worldToView;
    vpt.GetAffineTM(worldToView);
    Matrix3 viewToWorld = Inverse(worldToView);

    Point3 anchorView = worldToView.PointTransform(anchor);

    POINT prevClient = prevScreenPt;
    POINT curClient = screenPt;
    ScreenToClient(viewHwnd, &prevClient);
    ScreenToClient(viewHwnd, &curClient);

    Point3 prevView = vpt.MapScreenToView(IPoint2(prevClient.x, prevClient.y), anchorView.z);
    Point3 curView = vpt.MapScreenToView(IPoint2(curClient.x, curClient.y), anchorView.z);

    delta = curView - prevView;
    tmAxis = viewToWorld;
    tmAxis.SetTrans(anchor);

    return true;
}

static bool EnsureScreenGrabHoldStarted() {
    Interface* ip = GetCOREInterface();
    if (!ip) return false;
    if (g_screenGrabHoldStarted) return true;
    if (theHold.Holding()) return false;

    if (g_screenGrabTarget == SCREEN_GRAB_TARGET_SUBOBJECT) {
        if (!g_screenGrabEditObj) return false;
        g_screenGrabEditObj->TransformStart(ip->GetTime());
    }

    theHold.Begin();

    if (g_screenGrabTarget == SCREEN_GRAB_TARGET_SUBOBJECT && g_screenGrabEditObj)
        g_screenGrabEditObj->TransformHoldingStart(ip->GetTime());

    g_screenGrabHoldStarted = true;
    return true;
}

static bool ApplyScreenGrabDelta(const POINT& screenPt) {
    Interface* ip = GetCOREInterface();
    if (!ip || !g_screenGrabViewHwnd || !IsWindow(g_screenGrabViewHwnd))
        return false;

    Point3 delta(0.0f, 0.0f, 0.0f);
    Matrix3 tmAxis;
    if (!GetScreenGrabDelta(g_screenGrabViewHwnd, g_screenGrabLastScreenPt, screenPt, delta, tmAxis))
        return false;

    g_screenGrabLastScreenPt = screenPt;

    if (std::fabs(delta.x) <= 1.0e-6f && std::fabs(delta.y) <= 1.0e-6f && std::fabs(delta.z) <= 1.0e-6f)
        return true;
    if (!EnsureScreenGrabHoldStarted())
        return false;

    TimeValue t = ip->GetTime();

    if (g_screenGrabTarget == SCREEN_GRAB_TARGET_SUBOBJECT && g_screenGrabEditObj) {
        ModContextList modContexts;
        INodeTab nodes;
        ip->GetModContexts(modContexts, nodes);

        bool any = false;
        if (nodes.Count() > 0) {
            for (int i = 0; i < nodes.Count(); ++i) {
                INode* node = nodes[i];
                ModContext* mc = (i < modContexts.Count()) ? modContexts[i] : nullptr;

                Matrix3 partm;
                if (node)
                    partm = node->GetObjectTM(t);
                if (mc && mc->tm)
                    partm = partm * Inverse(*mc->tm);

                Matrix3 partmCopy = partm;
                Matrix3 tmAxisCopy = tmAxis;
                Point3 moveDelta = delta;
                g_screenGrabEditObj->Move(t, partmCopy, tmAxisCopy, moveDelta, FALSE);
                any = true;
            }
        }
        else if (ip->GetSelNodeCount() > 0) {
            Matrix3 partm = ip->GetSelNode(0)->GetObjectTM(t);
            Matrix3 partmCopy = partm;
            Matrix3 tmAxisCopy = tmAxis;
            Point3 moveDelta = delta;
            g_screenGrabEditObj->Move(t, partmCopy, tmAxisCopy, moveDelta, FALSE);
            any = true;
        }

        if (!any)
            return false;

        g_screenGrabEditObj->NotifyDependents(FOREVER, PART_GEOM, REFMSG_CHANGE);
    }
    else {
        int selCount = ip->GetSelNodeCount();
        if (selCount <= 0)
            return false;

        for (int i = 0; i < selCount; ++i) {
            INode* node = ip->GetSelNode(i);
            if (!node) continue;
            Point3 moveDelta = delta;
            node->Move(t, tmAxis, moveDelta, FALSE, TRUE, PIV_NONE, FALSE);
        }
    }

    g_screenGrabMoved = true;
    ip->RedrawViews(t, REDRAW_INTERACTIVE);
    return true;
}

static bool BeginScreenGrab(const POINT& screenPt) {
    Interface* ip = GetCOREInterface();
    if (!ip || ip->GetSelNodeCount() <= 0) return false;

    HWND viewHwnd = nullptr;
    if (!TryGetViewportFromScreenPoint(screenPt, viewHwnd, nullptr))
        return false;

    g_screenGrabState = SCREEN_GRAB_ACTIVE;
    g_screenGrabViewHwnd = viewHwnd;
    g_screenGrabLastScreenPt = screenPt;
    g_screenGrabEditObj = nullptr;
    g_screenGrabHoldStarted = false;
    g_screenGrabMoved = false;

    int subObjectLevel = ip->GetSubObjectLevel();
    BaseObject* editObj = ip->GetCurEditObject();
    if (subObjectLevel > 0 && editObj) {
        g_screenGrabTarget = SCREEN_GRAB_TARGET_SUBOBJECT;
        g_screenGrabEditObj = editObj;
    }
    else {
        g_screenGrabTarget = SCREEN_GRAB_TARGET_NODES;
    }

    SetFocus(viewHwnd);
    return true;
}

// Orbit toolbar flyoff: 0=Orbit  1=Orbit Selected  2=Orbit SubObject  3=Orbit POI
constexpr int kOrbitFlyoffStandard  = 0;
constexpr int kOrbitFlyoffSelected  = 1;
constexpr int kOrbitFlyoffSubObject = 2;
constexpr int kOrbitFlyoffPOI       = 3;
constexpr UINT kOrbitFlyoffCtrlId   = 50018;

static BOOL CALLBACK FindViewControlToolbarProc(HWND hwnd, LPARAM lp) {
    wchar_t text[128] = {};
    GetWindowTextW(hwnd, text, 128);
    if (wcscmp(text, L"ViewControlPanelBottomToolbar") == 0) {
        *(HWND*)lp = hwnd;
        return FALSE;
    }
    return TRUE;
}

static bool IsSafeOrbitSwapMode(int cid) {
    // Skip flyoff swap during create / modify-param / pick / manipulate / etc.,
    // where pushing CID_ROTATEVIEW would interrupt a user operation.
    switch (cid) {
        case -1:
        case CID_NULL:
        case CID_OBJSELECT:
        case CID_OBJMOVE:
        case CID_OBJROTATE:
        case CID_OBJSCALE:
        case CID_OBJUSCALE:
        case CID_OBJSQUASH:
        case CID_SUBOBJSELECT:
        case CID_SUBOBJMOVE:
        case CID_SUBOBJROTATE:
        case CID_SUBOBJSCALE:
        case CID_SUBOBJUSCALE:
        case CID_SUBOBJSQUASH:
        case CID_ROTATEVIEW:
            return true;
        default:
            return false;
    }
}

static bool SetOrbitFlyoffImpl(int idx, bool force) {
    Interface* ip = GetCOREInterface();
    if (!ip) return false;

    // Cache the view-control toolbar HWND: EvaluateAutoOrbit calls this ~4x/sec.
    // Revalidate both ancestry and the flyoff control because Max may rebuild
    // the toolbar while leaving a still-valid (or recycled) HWND behind.
    static HWND s_tb = nullptr;
    HWND maxWnd = ip->GetMAXHWnd();
    HWND btnHwnd = nullptr;
    if (s_tb && IsWindow(s_tb) && IsChild(maxWnd, s_tb))
        btnHwnd = GetDlgItem(s_tb, kOrbitFlyoffCtrlId);

    if (!btnHwnd) {
        s_tb = nullptr;
        EnumChildWindows(maxWnd, FindViewControlToolbarProc, (LPARAM)&s_tb);
        if (!s_tb) return false;
        btnHwnd = GetDlgItem(s_tb, kOrbitFlyoffCtrlId);
        if (!btnHwnd) return false;
    }
    ICustButton* btn = GetICustButton(btnHwnd);
    if (!btn) return false;

    if (btn->GetCurFlyOff() == idx) {
        ReleaseICustButton(btn);
        return true;
    }

    CommandMode* prevMode = ip->GetCommandMode();
    int prevId = prevMode ? prevMode->ID() : -1;
    if (!force && !IsSafeOrbitSwapMode(prevId)) {
        ReleaseICustButton(btn);
        return false;
    }

    btn->SetCurFlyOff(idx, TRUE);
    ReleaseICustButton(btn);

    CommandMode* nowMode = ip->GetCommandMode();
    if (nowMode && nowMode->ID() == CID_ROTATEVIEW && prevId != CID_ROTATEVIEW) {
        ip->PopCommandMode();
    }
    return true;
}

static bool SetOrbitFlyoff(int idx)       { return SetOrbitFlyoffImpl(idx, false); }
static bool SetOrbitFlyoffForced(int idx) { return SetOrbitFlyoffImpl(idx, true); }

// Returns true if there's an effective sub-element selection (or active
// gizmo) at the current sub-object level — covers Editable Poly/Mesh/Spline,
// Edit_Poly/Edit_Mesh/Edit_Spline modifiers, and gizmo modifiers (Bend,
// Twist, FFD, Skin, etc., where being in sub-obj level == active focus).
static bool HasSubSelection() {
    // C++ fast path: Editable_Poly object and Edit_Poly modifier both expose
    // EPOLY_INTERFACE; walk MNMesh flags directly to skip the MAXScript trip.
    if (Interface* ip0 = GetCOREInterface()) {
        int lvl = ip0->GetSubObjectLevel();
        if (lvl > 0) {
            if (BaseObject* obj = ip0->GetCurEditObject()) {
                if (EPoly* ep = (EPoly*)obj->GetInterface(EPOLY_INTERFACE)) {
                    if (MNMesh* m = ep->GetMeshPtr()) {
                        const DWORD skip = MN_DEAD;
                        if (lvl == 1) {
                            for (int i = 0; i < m->numv; ++i)
                                if (!(m->v[i].GetFlag(skip)) && m->v[i].GetFlag(MN_SEL)) return true;
                            return false;
                        }
                        if (lvl == 2 || lvl == 3) {
                            for (int i = 0; i < m->nume; ++i)
                                if (!(m->e[i].GetFlag(skip)) && m->e[i].GetFlag(MN_SEL)) return true;
                            return false;
                        }
                        if (lvl == 4 || lvl == 5) {
                            for (int i = 0; i < m->numf; ++i)
                                if (!(m->f[i].GetFlag(skip)) && m->f[i].GetFlag(MN_SEL)) return true;
                            return false;
                        }
                    }
                }
            }
        }
    }

    static const MCHAR* script =
        _T("(local r=false;")
        _T("if subobjectlevel!=0 then (")
        _T("  local o=try(modPanel.getCurrentObject())catch undefined;")
        _T("  local node=if selection.count>0 then selection[1] else undefined;")
        _T("  local lvl=subobjectlevel;")
        _T("  if o!=undefined then (")
        _T("    local cls=classOf o;local sc=superClassOf o;")
        _T("    if cls==Editable_Poly then (")
        _T("      if lvl==1 do (if (polyOp.getVertSelection o).numberSet>0 do r=true);")
        _T("      if lvl==2 or lvl==3 do (if (polyOp.getEdgeSelection o).numberSet>0 do r=true);")  // Edge(2)/Border(3)
        _T("      if lvl>=4 do (if (polyOp.getFaceSelection o).numberSet>0 do r=true)")
        _T("    )")
        _T("    else if cls==Editable_Mesh and node!=undefined then (")
        _T("      if lvl==1 do (if (getVertSelection node).numberSet>0 do r=true);")
        _T("      if lvl==2 do (if (getEdgeSelection node).numberSet>0 do r=true);")
        _T("      if lvl>=3 do (if (getFaceSelection node).numberSet>0 do r=true)")  // Face(3)/Polygon(4)/Element(5)
        _T("    )")
        _T("    else if sc==shape and node!=undefined then try(")
        _T("      local ns=numSplines node;")
        _T("      if lvl==1 do (for i=1 to ns where not r do (local s=getKnotSelection node i;if s!=undefined and s.count>0 do r=true));")
        _T("      if lvl==2 do (for i=1 to ns where not r do (local s=getSegmentSelection node i;if s!=undefined and s.count>0 do r=true));")
        _T("      if lvl==3 do (local s=getSplineSelection node;if s!=undefined and s.count>0 do r=true)")
        _T("    )catch()")
        _T("    else if sc==modifier then (")
        _T("      local handled=false;")
        _T("      try(local sel=o.GetSelection #CurrentLevel;")
        _T("        if sel!=undefined then (handled=true;if sel.numberSet>0 do r=true)")
        _T("      )catch();")
        _T("      if not handled and node!=undefined and cls==Edit_Mesh then (handled=true;")
        _T("        if lvl==1 do (if (getVertSelection node).numberSet>0 do r=true);")
        _T("        if lvl==2 do (if (getEdgeSelection node).numberSet>0 do r=true);")
        _T("        if lvl>=3 do (if (getFaceSelection node).numberSet>0 do r=true));")
        _T("      if not handled and node!=undefined and cls==Edit_Spline then (handled=true;")
        _T("        try(local ns=numSplines node;")
        _T("          if lvl==1 do (for i=1 to ns where not r do (local s=getKnotSelection node i;if s!=undefined and s.count>0 do r=true));")
        _T("          if lvl==2 do (for i=1 to ns where not r do (local s=getSegmentSelection node i;if s!=undefined and s.count>0 do r=true));")
        _T("          if lvl==3 do (local s=getSplineSelection node;if s!=undefined and s.count>0 do r=true)")
        _T("        )catch());")
        _T("      if not handled do r=true")
        _T("    )")
        _T("  )")
        _T(");")
        _T("r)");
    FPValue result;
    BOOL ok = ExecuteMAXScriptScript(const_cast<MCHAR*>(script),
                                     MAXScript::ScriptSource::Dynamic, TRUE, &result);
    if (!ok) return false;
    if (result.type == TYPE_BOOL) return result.b != 0;
    return false;
}

static int DesiredOrbitFlyoff() {
    Interface* ip = GetCOREInterface();

    if (g_autoOrbitMode == AUTO_ORBIT_DYNAMIC) {
        if (!ip) return kOrbitFlyoffPOI;
        bool inModify = ip->GetCommandPanelTaskMode() == TASK_MODE_MODIFY;
        int  level    = ip->GetSubObjectLevel();
        if (!inModify || level == 0)
            return ip->GetSelNodeCount() > 0 ? kOrbitFlyoffSubObject : kOrbitFlyoffPOI;
        return HasSubSelection() ? kOrbitFlyoffSubObject : kOrbitFlyoffPOI;
    }

    int exitFlyoff = kOrbitFlyoffPOI;
    if (g_autoOrbitMode == AUTO_ORBIT_STANDARD) exitFlyoff = kOrbitFlyoffStandard;
    else if (g_autoOrbitMode == AUTO_ORBIT_SELECTED) exitFlyoff = kOrbitFlyoffSelected;

    if (!ip) return exitFlyoff;
    if (ip->GetSelNodeCount() > 0
        && ip->GetSubObjectLevel() > 0
        && ip->GetCommandPanelTaskMode() == TASK_MODE_MODIFY)
        return kOrbitFlyoffSubObject;
    return exitFlyoff;
}

static void EvaluateAutoOrbit() {
    if (g_autoOrbitMode == AUTO_ORBIT_OFF) return;
    // SDK hack: SetCurFlyOff(..,TRUE) briefly pushes CID_ROTATEVIEW which
    // cancels in-progress LMB drags. CID_OBJMOVE is in IsSafeOrbitSwapMode
    // (for normal scrubbing), so object-mode shift+drag-clone — which also
    // runs under CID_OBJMOVE — gets killed by the 250ms timer mid-drag.
    // Gate on physical mouse state since the CID can't tell the two apart.
    if (GetAsyncKeyState(VK_LBUTTON) & 0x8000) return;
    SetOrbitFlyoff(DesiredOrbitFlyoff());
}

static void AutoOrbitNotifyCB(void* /*param*/, NotifyInfo* /*info*/) {
    EvaluateAutoOrbit();
}

static UINT_PTR g_autoOrbitTimer = 0;

static VOID CALLBACK AutoOrbitTimerProc(HWND, UINT, UINT_PTR, DWORD) {
    EvaluateAutoOrbit();
}

static void SetAutoOrbitMode(AutoOrbitMode mode) {
    if (mode == g_autoOrbitMode) return;
    bool nowOn = mode != AUTO_ORBIT_OFF;
    g_autoOrbitMode = mode;

    if (nowOn && !g_autoOrbitNotifyRegistered) {
        RegisterNotification(AutoOrbitNotifyCB, nullptr, NOTIFY_SELECTIONSET_CHANGED);
        RegisterNotification(AutoOrbitNotifyCB, nullptr, NOTIFY_MODPANEL_SUBOBJECTLEVEL_CHANGED);
        g_autoOrbitNotifyRegistered = true;
    } else if (!nowOn && g_autoOrbitNotifyRegistered) {
        UnRegisterNotification(AutoOrbitNotifyCB, nullptr, NOTIFY_SELECTIONSET_CHANGED);
        UnRegisterNotification(AutoOrbitNotifyCB, nullptr, NOTIFY_MODPANEL_SUBOBJECTLEVEL_CHANGED);
        g_autoOrbitNotifyRegistered = false;
    }

    if (nowOn && !g_autoOrbitTimer) {
        g_autoOrbitTimer = SetTimer(nullptr, 0, 250, AutoOrbitTimerProc);
    } else if (!nowOn && g_autoOrbitTimer) {
        KillTimer(nullptr, g_autoOrbitTimer);
        g_autoOrbitTimer = 0;
    }

    if (nowOn) EvaluateAutoOrbit();
    else SetOrbitFlyoff(kOrbitFlyoffStandard);

    switch (mode) {
        case AUTO_ORBIT_OFF:      ShowOSD(L"Auto orbit: OFF");         break;
        case AUTO_ORBIT_STANDARD: ShowOSD(L"Auto orbit: ORBIT");       break;
        case AUTO_ORBIT_SELECTED: ShowOSD(L"Auto orbit: SELECTED");    break;
        case AUTO_ORBIT_POI:      ShowOSD(L"Auto orbit: POI");         break;
        case AUTO_ORBIT_DYNAMIC:  ShowOSD(L"Auto orbit: DYNAMIC POI"); break;
    }
}

static void CycleAutoOrbitMode() {
    AutoOrbitMode next = AUTO_ORBIT_OFF;
    switch (g_autoOrbitMode) {
        case AUTO_ORBIT_OFF:      next = AUTO_ORBIT_STANDARD; break;
        case AUTO_ORBIT_STANDARD: next = AUTO_ORBIT_SELECTED; break;
        case AUTO_ORBIT_SELECTED: next = AUTO_ORBIT_POI;      break;
        case AUTO_ORBIT_POI:      next = AUTO_ORBIT_DYNAMIC;  break;
        case AUTO_ORBIT_DYNAMIC:  next = AUTO_ORBIT_OFF;      break;
    }
    SetAutoOrbitMode(next);
}

static void DisableAutoSilent() {
    g_autoOrbitMode = AUTO_ORBIT_OFF;
    if (g_autoOrbitNotifyRegistered) {
        UnRegisterNotification(AutoOrbitNotifyCB, nullptr, NOTIFY_SELECTIONSET_CHANGED);
        UnRegisterNotification(AutoOrbitNotifyCB, nullptr, NOTIFY_MODPANEL_SUBOBJECTLEVEL_CHANGED);
        g_autoOrbitNotifyRegistered = false;
    }
    if (g_autoOrbitTimer) { KillTimer(nullptr, g_autoOrbitTimer); g_autoOrbitTimer = 0; }
}

static BOOL DispatchOrbitAction(int id) {
    switch (id) {
        case kOrbitCycleId:    CycleAutoOrbitMode();                return TRUE;
        case kAutoOffId:       SetAutoOrbitMode(AUTO_ORBIT_OFF);    return TRUE;
        case kAutoStandardId:  SetAutoOrbitMode(AUTO_ORBIT_STANDARD); return TRUE;
        case kAutoSelectedId:  SetAutoOrbitMode(AUTO_ORBIT_SELECTED); return TRUE;
        case kAutoPOIId:       SetAutoOrbitMode(AUTO_ORBIT_POI);    return TRUE;
        case kAutoDynamicId:   SetAutoOrbitMode(AUTO_ORBIT_DYNAMIC); return TRUE;
        case kSetOrbitId:
            DisableAutoSilent(); SetOrbitFlyoffForced(kOrbitFlyoffStandard);
            ShowOSD(L"Orbit");            return TRUE;
        case kSetSelectedId:
            DisableAutoSilent(); SetOrbitFlyoffForced(kOrbitFlyoffSelected);
            ShowOSD(L"Orbit: Selected");  return TRUE;
        case kSetSubObjectId:
            DisableAutoSilent(); SetOrbitFlyoffForced(kOrbitFlyoffSubObject);
            ShowOSD(L"Orbit: SubObject"); return TRUE;
        case kSetPOIId:
            DisableAutoSilent(); SetOrbitFlyoffForced(kOrbitFlyoffPOI);
            ShowOSD(L"Orbit: POI");       return TRUE;
    }
    return FALSE;
}

static void EndScreenGrab(bool accept) {
    Interface* ip = GetCOREInterface();
    BaseObject* editObj = g_screenGrabEditObj;
    bool holdStarted = g_screenGrabHoldStarted;
    bool moved = g_screenGrabMoved;

    g_screenGrabState = SCREEN_GRAB_NONE;
    g_screenGrabTarget = SCREEN_GRAB_TARGET_NONE;
    g_screenGrabViewHwnd = nullptr;
    g_screenGrabEditObj = nullptr;
    g_screenGrabHoldStarted = false;
    g_screenGrabMoved = false;

    if (holdStarted) {
        TimeValue t = ip ? ip->GetTime() : 0;
        if (accept && moved) {
            if (editObj)
                editObj->TransformHoldingFinish(t);
            theHold.Accept(_T("Screen Grab"));
            if (editObj)
                editObj->TransformFinish(t);
        }
        else {
            theHold.Cancel();
            if (editObj)
                editObj->TransformCancel(t);
        }
    }

    if (ip)
        ip->RedrawViews(ip->GetTime());
}

// ── Data ────────────────────────────────────────────────────────
struct EditField {
    HWND         hwnd = nullptr;   // only used by favorites strip
    std::wstring label;
    std::wstring key;
    std::wstring msPath;  // MaxScript path suffix for PB1 params (e.g. ".modifiers[2]")
    int          keyOrdinal = 0;
    IParamBlock2* pb  = nullptr;
    ParamID      id   = 0;
    ParamType2   type = (ParamType2)0;
    int          logY = 0;   // logical Y before scroll
    bool         retune = false;  // parameter of the operation group
    // What the panel core says about the row (flowstate/abi.h). A row the shell lists itself
    // stays a plain number field.
    int          kind = kFsRowNumber;
    unsigned     rowFlags = 0;
    std::vector<std::wstring> choiceLabels;  // kFsRowChoice: the names, and the value each stands for
    std::vector<int>          choiceValues;
};

// Old saved keys continue to address the first occurrence. Repeated modifiers
// need a distinct key for favorites and Mouse4 assignments as well as edits.
static std::wstring FieldKey(const EditField& ef) {
    return ef.keyOrdinal > 0 ? ef.key + L"@" + std::to_wstring(ef.keyOrdinal) : ef.key;
}

static std::wstring DecodeFieldKey(const std::wstring& savedKey, int& ordinal) {
    ordinal = 0;
    const size_t at = savedKey.rfind(L'@');
    if (at == std::wstring::npos || at + 1 == savedKey.size()) return savedKey;
    const std::wstring suffix = savedKey.substr(at + 1);
    if (suffix.find_first_not_of(L"0123456789") != std::wstring::npos) return savedKey;
    wchar_t* end = nullptr;
    errno = 0;
    const long value = wcstol(suffix.c_str(), &end, 10);
    if (errno == ERANGE || *end || value <= 0 || value > INT_MAX) return savedKey;
    ordinal = (int)value;
    return savedKey.substr(0, at);
}

struct ActionBtn {
    std::wstring label;
    FPInterface* iface = nullptr;
    FunctionID   fnId  = 0;
    int          logY  = 0;
};

struct GroupHeader {
    std::wstring title;
    std::wstring collapseKey;
    int startIdx = 0;
    int count    = 0;
    int actionStart = 0;
    int actionCount = 0;
    Modifier* mod = nullptr;
    bool retune = false;  // the operation group
    // A rollout of a stack entry: it follows the entry's own group, shows only while that group
    // is open, and can start closed.
    bool sub = false;
    int  parent = -1;               // index of the entry's group
    bool defaultCollapsed = false;
};

static const std::wstring& GroupCollapseKey(const GroupHeader& group) {
    return group.collapseKey.empty() ? group.title : group.collapseKey;
}

// ── Globals ─────────────────────────────────────────────────────
static HWND     g_panel      = nullptr;
static HWND     g_btnLeft    = nullptr;   // floating sub-obj button strip
static HWND     g_btnRight   = nullptr;   // floating ops button strip
static const TCHAR* kBtnStripClass = _T("PPBtnStrip");
static HFONT    g_font       = nullptr;
static HFONT    g_fontBold   = nullptr;
static HBRUSH   g_brEdit     = nullptr;
static HBRUSH   g_brEditFoc  = nullptr;
static WNDPROC  g_origEdit   = nullptr;
static int      g_hoverParam = -1;    // param index under cursor
static int      g_editParam  = -1;    // param being edited (-1 = none)
static HWND     g_editHwnd   = nullptr; // single active edit control
static HHOOK    g_mouseHook  = nullptr;
static HHOOK    g_kbHook     = nullptr;

// Modifier search (embedded in header)
static bool     g_modSearch      = false;  // search mode active
static HWND     g_modSearchEdit  = nullptr;
static std::vector<int> g_modSearchResults; // indices into ModStack cache
static int      g_modSearchSel   = 0;      // selected result index
static int      g_modSearchScrollY = 0;
static bool     g_open       = false;
static bool     g_hoverClose    = false;
static RECT     g_closeRect     = {};
static bool     g_hoverScale    = false;
static RECT     g_scaleRect     = {};
static bool     g_scaleMenuOpen = false;
static bool     g_scalingPanel  = false;
static bool     g_hoverVisBtn   = false;
static RECT     g_visBtnRect    = {};
static bool     g_visEditMode   = false;  // visibility edit mode — shows hidden params, click to toggle

static const UINT WM_PP_TOGGLE   = WM_USER + 100;
static const UINT WM_PP_GRAB_START = WM_USER + 106;
static const UINT WM_PP_GRAB_END   = WM_USER + 107;
static const UINT WM_PP_REFRESH    = WM_APP + 41;

enum PanelRefreshFlags : unsigned {
    PANEL_REFRESH_VALUES    = 1u << 0,
    PANEL_REFRESH_SELECTION = 1u << 1,
    PANEL_REFRESH_STRUCTURE = 1u << 2,
    PANEL_REFRESH_STACK     = 1u << 3,  // modify panel stack item or level
};

static std::atomic<unsigned> g_panelRefreshFlags { 0 };
static std::atomic<bool>     g_panelRefreshPosted { false };
static std::atomic<bool>     g_panelObserversActive { false };
static std::atomic<bool>     g_panelStackEditing { false };

// Forward declarations
static LRESULT CALLBACK ModSearchEditProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
static void KillActiveEdit(bool apply);
static void QueuePanelRefresh(unsigned flags);
static void BuildLayout(bool preserveEdit = false);
static bool RefreshPanelScale(UINT dpi);

static void LayoutPanelHeader(int width) {
    const int h = kEditH, gap = UiPx(4);
    g_closeRect = { width - kPad - h, kPad, width - kPad, kPad + h };
    g_scaleRect = { g_closeRect.left - gap - UiPx(54), kPad, g_closeRect.left - gap, kPad + h };
    g_visBtnRect = { g_scaleRect.left - gap - h, kPad, g_scaleRect.left - gap, kPad + h };
    if (g_modSearchEdit)
        SetWindowPos(g_modSearchEdit, nullptr, kPad, kPad,
            std::max(1, (int)g_visBtnRect.left - gap - kPad), h, SWP_NOZORDER | SWP_NOACTIVATE);
}

// Modifier search cache
struct ModCacheEntry { std::wstring label; std::wstring normLabel; std::wstring search; std::wstring internalName; ClassDesc* cd = nullptr; SClass_ID sid = 0; Class_ID cid = Class_ID(0, 0); };
static std::vector<ModCacheEntry> g_modCache;
static bool g_modCacheReady = false;
// Per g_modCache entry: whether the modify panel can insert it at its current
// stack item. It depends on the selection and stack, not the query, so it is
// computed when a search starts and when the stack changes.
static std::vector<char> g_modSearchValid;
// Command panel mode a search switched away from, or -1.
static int g_modSearchPrevTaskMode = -1;

// Shared with the ModStack palette.
bool AddModifierViaModPanelScript(SClass_ID sid, const Class_ID& cid) {
    const wchar_t* classes = sid == OSM_CLASS_ID ? L"modifier"
                           : sid == WSM_CLASS_ID ? L"spacewarpModifier" : nullptr;
    if (!classes) return false;

    // This follows the same command-panel route as Max's modifier UI. It is
    // safer for stack/selection setup than passing a raw C++ modifier pointer
    // into AddModToSelection from this modeless panel.
    // The MAXScript class is resolved by class ID because display and internal
    // names are not constructors ("Face Extrude" is Face_Extrude). Negative
    // halves are normalized so signed and unsigned classid readbacks both match.
    // addModifier inserts at the top of each stack and skips objects that do
    // not accept the class. It covers a panel add that did not happen and mixed
    // selections the panel rejects as a whole, but never a class the panel
    // rejects at a stack item below the top.
    std::wstring script =
        L"try("
        L"local cls = undefined;"
        L"for c in " + std::wstring(classes) + L".classes while cls == undefined do ("
        L"local a = c.classid[1]; local b = c.classid[2];"
        L"if a < 0 do a += 4294967296L; if b < 0 do b += 4294967296L;"
        L"if a == " + std::to_wstring(cid.PartA()) + L"L and b == " + std::to_wstring(cid.PartB()) + L"L do cls = c);"
        L"if cls == undefined then \"0\" else "
        L"(undo \"Add Modifier\" on ("
        L"local before=0;for o in selection do try(before+=o.modifiers.count)catch();"
        L"max modify mode;try(subObjectLevel = 0)catch();"
        L"local m = createInstance cls;"
        L"local panelValid = try(modPanel.validModifier m)catch(undefined);"
        L"local cur = try(modPanel.getCurrentObject())catch(undefined);"
        L"local belowTop = false;"
        L"if cur != undefined do for o in selection do "
        L"(local topObj = if o.modifiers.count > 0 then o.modifiers[1] else o.baseObject; if topObj != cur do belowTop = true);"
        L"if panelValid == true do try(modPanel.addModToSelection m)catch();"
        L"local mid=0;for o in selection do try(mid+=o.modifiers.count)catch();"
        L"if mid <= before and not (panelValid == false and belowTop) do (for o in selection do try(addModifier o m)catch());"
        L"local after=0;for o in selection do try(after+=o.modifiers.count)catch();"
        L"if after > before then \"1\" else \"0\"))"
        L")catch(\"0\")";
    FPValue result;
    BOOL ok = ExecuteMAXScriptScript(script.c_str(), MAXScript::ScriptSource::Dynamic,
        TRUE, &result);
    return ok && result.type == TYPE_STRING && result.s && wcscmp(result.s, L"1") == 0;
}

static void EnsureModCache() {
    if (g_modCacheReady) return;
    g_modCache.clear();
    auto scan = [](SClass_ID sid) {
        SubClassList* list = ClassDirectory::GetInstance().GetClassList(sid);
        if (!list) return;
        using CIDPair = std::pair<ULONG, ULONG>;
        std::set<CIDPair> seen;
        for (int i = list->GetFirst(ACC_PUBLIC); i != -1; i = list->GetNext(ACC_PUBLIC)) {
            ClassEntry& ce = (*list)[i];
            ClassDesc* cd = ce.CD();
            if (!cd) continue;
            Class_ID cid = ce.ClassID();
            if (!seen.insert({cid.PartA(), cid.PartB()}).second) continue;
            const MCHAR* cn = cd->NonLocalizedClassName();
            const MCHAR* cl = cd->ClassName();
            const MCHAR* intN = cd->InternalName();
            std::wstring name = (cn && cn[0]) ? cn : (cl ? cl : L"");
            if (name.empty() && intN && intN[0]) name = intN;
            if (name.empty()) continue;
            std::wstring norm; norm.reserve(name.size());
            for (auto c : name) { wchar_t lc = towlower(c); if (iswalnum(lc)) norm += lc; else if (!norm.empty() && norm.back() != L' ') norm += L' '; }
            while (!norm.empty() && norm.back() == L' ') norm.pop_back();
            ModCacheEntry e;
            e.label = name; e.normLabel = norm; e.search = norm;
            e.internalName = (intN && intN[0]) ? intN : L"";
            e.cd = cd; e.sid = sid; e.cid = cid;
            g_modCache.push_back(std::move(e));
        }
    };
    scan(OSM_CLASS_ID); scan(WSM_CLASS_ID);
    std::sort(g_modCache.begin(), g_modCache.end(),
        [](const ModCacheEntry& a, const ModCacheEntry& b) { return a.label < b.label; });
    g_modCacheReady = true;
}

// Switching modes can move keyboard focus out of the search field.
static void SetCommandPanelModeKeepFocus(Interface* ip, int mode) {
    HWND focus = GetFocus();
    ip->SetCommandPanelTaskMode(mode);
    if (focus && GetFocus() != focus) SetFocus(focus);
}

// Validity is only defined in the modify panel, and an add switches there
// anyway, so a search opens it once when it starts. EndModSearchPanel puts the
// previous mode back when the search is cancelled. A panel closed by a click
// elsewhere keeps Modify, since that click may be in the modify panel.
static void BeginModSearchPanel() {
    Interface* ip = GetCOREInterface();
    if (!ip || ip->GetSelNodeCount() == 0) return;
    const int mode = ip->GetCommandPanelTaskMode();
    if (mode == TASK_MODE_MODIFY) return;
    g_modSearchPrevTaskMode = mode;
    SetCommandPanelModeKeepFocus(ip, TASK_MODE_MODIFY);
}

static void EndModSearchPanel(bool restore) {
    const int mode = g_modSearchPrevTaskMode;
    g_modSearchPrevTaskMode = -1;
    if (!restore || mode < 0) return;
    // Leave the panel alone if the user already switched it during the search.
    Interface* ip = GetCOREInterface();
    if (ip && ip->GetCommandPanelTaskMode() == TASK_MODE_MODIFY)
        SetCommandPanelModeKeepFocus(ip, mode);
}

// Mirrors Max's modifier list: only classes the modify panel can insert at its
// current stack item for the current selection (an Extrude above a Shell is not).
static void RefreshModSearchValidity() {
    Interface7* ip = GetCOREInterface7();
    if (!ip || ip->GetSelNodeCount() == 0) { g_modSearchValid.assign(g_modCache.size(), 0); return; }
    // Keep the last result while the user has the panel in another mode.
    if (ip->GetCommandPanelTaskMode() != TASK_MODE_MODIFY &&
        g_modSearchValid.size() == g_modCache.size()) return;
    std::vector<char> valid(g_modCache.size(), 0);
    ClassDirectory& dir = ClassDirectory::GetInstance();
    for (size_t i = 0; i < g_modCache.size(); i++) {
        ClassEntry* ce = dir.FindClassEntry(g_modCache[i].sid, g_modCache[i].cid);
        valid[i] = (ce && ip->IsValidModForSelection(ce)) ? 1 : 0;
    }
    g_modSearchValid = std::move(valid);
}

static const ModCacheEntry* FindModCacheEntry(const std::wstring& name) {
    EnsureModCache();
    const ModCacheEntry* labelMatch = nullptr;
    for (const auto& e : g_modCache) {
        if (!e.internalName.empty() && e.internalName == name) return &e;
        if (!labelMatch && e.label == name) labelMatch = &e;
    }
    return labelMatch;
}

static void FilterModSearch(const std::wstring& query) {
    g_modSearchResults.clear();
    const std::vector<char>& valid = g_modSearchValid;
    if (valid.size() != g_modCache.size()) return;
    if (query.empty()) { for (int i = 0; i < (int)g_modCache.size(); i++) if (valid[i]) g_modSearchResults.push_back(i); return; }
    std::wstring norm; for (auto c : query) { wchar_t lc = towlower(c); if (iswalnum(lc)) norm += lc; else if (!norm.empty() && norm.back() != L' ') norm += L' '; }
    std::vector<std::wstring> tokens; size_t s = 0;
    while (s < norm.size()) { while (s < norm.size() && norm[s] == L' ') s++; size_t e = norm.find(L' ', s); if (e == std::wstring::npos) e = norm.size(); if (e > s) tokens.push_back(norm.substr(s, e - s)); s = e + 1; }
    struct Scored { int idx; int score; };
    std::vector<Scored> scored;
    for (int i = 0; i < (int)g_modCache.size(); i++) {
        if (!valid[i]) continue;
        auto& mc = g_modCache[i]; int score = 100;
        for (auto& tok : tokens) { size_t pos = mc.search.find(tok); if (pos == std::wstring::npos) { score = 0; break; } if (pos == 0 || mc.search[pos-1] == L' ') score += 10; }
        if (score > 0) { if (!tokens.empty() && mc.normLabel.find(tokens[0]) == 0) score += 50; score += std::max(0, 40 - (int)mc.label.size()); scored.push_back({i, score}); }
    }
    std::sort(scored.begin(), scored.end(), [](const Scored& a, const Scored& b) { return a.score > b.score; });
    for (auto& s2 : scored) g_modSearchResults.push_back(s2.idx);
    g_modSearchSel = 0; g_modSearchScrollY = 0;
}

static bool ApplyModSearchResult() {
    if (g_modSearchSel < 0 || g_modSearchSel >= (int)g_modSearchResults.size()) return false;
    auto& mc = g_modCache[g_modSearchResults[g_modSearchSel]];
    Interface* ip = GetCOREInterface();
    if (!ip || ip->GetSelNodeCount() == 0) return false;

    // Script-only add. Do not fall back to a raw C++ Modifier* here; that
    // path can crash Max for spline modifiers.
    const bool added = AddModifierViaModPanelScript(mc.sid, mc.cid);
    if (!added) ShowOSD(L"Could not add " + mc.label);
    ip->RedrawViews(ip->GetTime());
    return added;
}

static void UpdateModSearch() {
    if (!g_modSearchEdit) return;
    TCHAR buf[256]; GetWindowText(g_modSearchEdit, buf, 256);
    bool wasSearch = g_modSearch;
    g_modSearch = (buf[0] != 0);
    if (g_modSearch && !wasSearch) {
        // Entering search mode
        KillActiveEdit(false);
        g_hoverParam = -1;
        g_modSearchScrollY = 0;
        BuildLayout();
        EnsureModCache();
        BeginModSearchPanel();
        g_modSearchValid.clear();
        RefreshModSearchValidity();
        // The mode switch can pump messages; filter what the field holds now.
        GetWindowText(g_modSearchEdit, buf, 256);
    } else if (!g_modSearch && wasSearch) {
        // Search text cleared without an add
        EndModSearchPanel(true);
    }
    if (g_modSearch) FilterModSearch(buf);
    InvalidateRect(g_panel, nullptr, FALSE);
}

// restorePanel: the search was cancelled or its add failed, so switch the
// command panel back to the mode the search started from.
static void ExitModSearch(bool restorePanel = false) {
    g_modSearch = false;
    if (g_modSearchEdit) SetWindowText(g_modSearchEdit, _T(""));
    g_modSearchResults.clear();
    EndModSearchPanel(restorePanel);
    InvalidateRect(g_panel, nullptr, FALSE);
}

// Favorites strip
static HWND     g_favWnd     = nullptr;
static const TCHAR* kFavClass = _T("PPFavStrip");
static std::set<std::wstring> g_favorites;
static std::vector<EditField> g_favEdits;
static const int kFavMaxParams = 12;
static std::map<std::wstring, std::wstring> g_pb1ValueCache;

static ULONG        g_nodeHandle       = 0;

static std::wstring PB1CacheKey(const EditField& ef) {
    size_t sep = ef.key.find(L':');
    const std::wstring prop = sep == std::wstring::npos ? ef.key : ef.key.substr(sep + 1);
    return ef.msPath + L"\x1f" + prop;
}

static std::wstring NormalizePB1DisplayValue(const std::wstring& raw, ParamType2 type) {
    if (type == (ParamType2)TYPE_BOOL) {
        if (_wcsicmp(raw.c_str(), L"true") == 0 ||
            _wcsicmp(raw.c_str(), L"on") == 0 || raw == L"1")
            return L"On";
        if (_wcsicmp(raw.c_str(), L"false") == 0 ||
            _wcsicmp(raw.c_str(), L"off") == 0 || raw == L"0")
            return L"Off";
    }
    return raw;
}

static void QueuePanelRefresh(unsigned flags) {
    if (!g_panelObserversActive.load(std::memory_order_acquire) || !g_panel) return;
    g_panelRefreshFlags.fetch_or(flags, std::memory_order_relaxed);
    if (g_panelStackEditing.load(std::memory_order_acquire)) return;
    bool expected = false;
    if (g_panelRefreshPosted.compare_exchange_strong(expected, true,
            std::memory_order_acq_rel, std::memory_order_relaxed)) {
        if (!PostMessage(g_panel, WM_PP_REFRESH, 0, 0))
            g_panelRefreshPosted.store(false, std::memory_order_release);
    }
}

class PanelNodeWatcher final : public SingleRefMaker {
public:
    PanelNodeWatcher() : SingleRefMaker(Never) {}

    void GetClassName(MSTR& s, bool localized = true) const override {
        UNUSED_PARAM(localized);
        s = _T("FlowStatePanelNodeWatcher");
    }

    RefResult NotifyRefChanged(const Interval& changeInt, RefTargetHandle hTarget,
                               PartID& partID, RefMessage message, BOOL propagate) override {
        if (g_panelObserversActive.load(std::memory_order_acquire)) {
            switch (message) {
            case REFMSG_CHANGE:
                // Moving the selected node does not change any displayed parameter.
                if (partID != PART_TM) QueuePanelRefresh(PANEL_REFRESH_VALUES);
                break;
            case REFMSG_TARGET_SELECTIONCHANGE:
            case REFMSG_CONTROLREF_CHANGE:
            case REFMSG_BECOMING_ANIMATED:
            case REFMSG_SUBANIM_STRUCTURE_CHANGED:
            case REFMSG_REF_DELETED:
            case REFMSG_REF_ADDED:
                QueuePanelRefresh(PANEL_REFRESH_VALUES);
                break;
            case REFMSG_NODE_NAMECHANGE:
                QueuePanelRefresh(PANEL_REFRESH_SELECTION);
                break;
            case REFMSG_TARGET_DELETED:
                QueuePanelRefresh(PANEL_REFRESH_SELECTION | PANEL_REFRESH_STRUCTURE);
                break;
            case REFMSG_OBREF_CHANGE:
            case REFMSG_MODIFIER_ADDED:
            case REFMSG_OBJECT_REPLACED:
                QueuePanelRefresh(PANEL_REFRESH_STRUCTURE);
                break;
            }
        }
        return SingleRefMaker::NotifyRefChanged(
            changeInt, hTarget, partID, message, propagate);
    }
};

class PanelTimeChangeCallback final : public TimeChangeCallback {
public:
    void TimeChanged(TimeValue) override {
        if (g_panelObserversActive.load(std::memory_order_acquire))
            QueuePanelRefresh(PANEL_REFRESH_VALUES);
    }
};

static PanelNodeWatcher* g_panelNodeWatcher = nullptr;
static PanelTimeChangeCallback g_panelTimeChangeCallback;

static unsigned g_panelSelectionNotifyFlags = PANEL_REFRESH_SELECTION | PANEL_REFRESH_VALUES;
static unsigned g_panelValueNotifyFlags = PANEL_REFRESH_VALUES | PANEL_REFRESH_STACK;
static unsigned g_panelStructureNotifyFlags = PANEL_REFRESH_STRUCTURE;

static void PanelRefreshNotifyCB(void* param, NotifyInfo*) {
    if (!g_panelObserversActive.load(std::memory_order_acquire) || !param) return;
    QueuePanelRefresh(*static_cast<unsigned*>(param));
}

static void StartPanelObservers() {
    if (g_panelObserversActive.load(std::memory_order_acquire)) return;

    if (!g_panelNodeWatcher)
        g_panelNodeWatcher = new PanelNodeWatcher();

    Interface* ip = GetCOREInterface();
    INode* node = (ip && ip->GetSelNodeCount() > 0) ? ip->GetSelNode(0) : nullptr;
    g_panelNodeWatcher->SetRef(node);

    RegisterNotification(PanelRefreshNotifyCB, &g_panelSelectionNotifyFlags,
                         NOTIFY_SELECTIONSET_CHANGED);
    RegisterNotification(PanelRefreshNotifyCB, &g_panelSelectionNotifyFlags,
                         NOTIFY_NODE_RENAMED);
    RegisterNotification(PanelRefreshNotifyCB, &g_panelValueNotifyFlags,
                         NOTIFY_MODPANEL_SEL_CHANGED);
    RegisterNotification(PanelRefreshNotifyCB, &g_panelValueNotifyFlags,
                         NOTIFY_MODPANEL_SUBOBJECTLEVEL_CHANGED);
    RegisterNotification(PanelRefreshNotifyCB, &g_panelStructureNotifyFlags,
                         NOTIFY_POST_MODIFIER_ADDED);
    RegisterNotification(PanelRefreshNotifyCB, &g_panelStructureNotifyFlags,
                         NOTIFY_POST_MODIFIER_DELETED);
    if (ip) ip->RegisterTimeChangeCallback(&g_panelTimeChangeCallback);
    g_panelObserversActive.store(true, std::memory_order_release);
}

static void StopPanelObservers() {
    if (g_panelObserversActive.exchange(false, std::memory_order_acq_rel)) {
        UnRegisterNotification(PanelRefreshNotifyCB, &g_panelSelectionNotifyFlags,
                               NOTIFY_SELECTIONSET_CHANGED);
        UnRegisterNotification(PanelRefreshNotifyCB, &g_panelSelectionNotifyFlags,
                               NOTIFY_NODE_RENAMED);
        UnRegisterNotification(PanelRefreshNotifyCB, &g_panelValueNotifyFlags,
                               NOTIFY_MODPANEL_SEL_CHANGED);
        UnRegisterNotification(PanelRefreshNotifyCB, &g_panelValueNotifyFlags,
                               NOTIFY_MODPANEL_SUBOBJECTLEVEL_CHANGED);
        UnRegisterNotification(PanelRefreshNotifyCB, &g_panelStructureNotifyFlags,
                               NOTIFY_POST_MODIFIER_ADDED);
        UnRegisterNotification(PanelRefreshNotifyCB, &g_panelStructureNotifyFlags,
                               NOTIFY_POST_MODIFIER_DELETED);
        if (Interface* ip = GetCOREInterface())
            ip->UnRegisterTimeChangeCallback(&g_panelTimeChangeCallback);
    }
    if (g_panelNodeWatcher) g_panelNodeWatcher->SetRef(nullptr);
    g_panelRefreshFlags.store(0, std::memory_order_release);
    g_panelRefreshPosted.store(false, std::memory_order_release);
}


// Context-aware tool system
enum ObjContext { CTX_NONE, CTX_EPOLY, CTX_SPLINE };
static ObjContext g_ctx = CTX_NONE;
static FPInterface* g_epolyForButtons = nullptr;
static SplineShape* g_splineForButtons = nullptr;

// Spline operation values (local storage — ISplineOps is empty stubs)
static float g_splineVals[] = { 0.1f, 0.0f, 0.0f, 0.0f }; // Weld, Fillet, Chamfer, Outline
// Spline op IDs offset by sentinel to avoid collision with PB1 ef.id=0
constexpr int kSpSentinel = 9000;
enum { kSpWeld=kSpSentinel, kSpFillet=kSpSentinel+1, kSpChamfer=kSpSentinel+2, kSpOutline=kSpSentinel+3 };
constexpr int kSpCount = 4;
static const TCHAR* kSpLabels[] = { _T("Weld"), _T("Fillet"), _T("Chamfer"), _T("Outline") };

struct SplineFakeDragState {
    int valueIdx = -1;
    float startValue = 0.0f;
    bool active = false;
};
static SplineFakeDragState g_splineFakeDrag;

struct BtnDef { const TCHAR* label; int id; };
static const int kSplineButtonOpBase = 10000;

// EPoly buttons
static const BtnDef kEPolySubObj[] = {
    {_T("V"),1}, {_T("E"),2}, {_T("B"),3}, {_T("F"),4}, {_T("El"),5}
};

// Spline buttons
static const BtnDef kSplineSubObj[] = {
    {_T("V"),SS_VERTEX}, {_T("S"),SS_SEGMENT}, {_T("Sp"),SS_SPLINE}
};
static const BtnDef kSplineOps[] = {
    {_T("REF"),ScmRefine}, {_T("FIL"),ScmFillet},
    {_T("CHM"),ScmChamfer}, {_T("OTL"),ScmOutline},
    {_T("CON"),ScmConnect}, {_T("TRM"),ScmTrim},
    {_T("EXD"),ScmExtend}, {_T("BOL"),ScmUnion},
    {_T("ATT"),ScmAttach}, {_T("DET"),kSplineButtonOpBase + SopDetach}
};
static int g_hoverBtn  = -1;  // hovered button ID for strip windows
static bool g_showSubObj = false; // sub-object toggles (off by default, configurable)
static bool g_tabShader  = true;  // Tab key opens PowerShader when SME focused (on by default)
static bool g_lightTheme = false; // light theme (brushed aluminium)
static bool  g_mmDragging = false;  // middle-mouse panel drag
static POINT g_mmStart = {};
static RECT  g_mmPanelRect = {};

// Left-click drag on param label to scrub value
static bool  g_lmbDragging = false;
static int   g_lmbDragIdx  = -1;
static int   g_lmbDragStartX = 0;
static int   g_lmbDragAccum  = 0;  // accumulated sub-threshold movement for ints
static bool  g_lmbDragMoved  = false; // true once mouse moves enough to be a drag (not a click)
static bool  g_lmbDragChanged = false;
static bool  g_lmbBoolToggled = false;
static bool  g_lmbDragOwnHold = false;

// Module and input enable flags (read from FlowState.cfg)
static bool g_enablePowerParams = true;
static bool g_enablePowerShader = true;
static bool g_enableSideKeys    = true;

struct QuickMod {
    std::wstring internalName;
    std::wstring label;
    std::wstring shortLabel;
};
static std::vector<QuickMod> g_quickMods;

static void PositionBtnStrips();
static void SaveSettings();

static void AddPowerParamsQuickModifier(const std::wstring& internalName,
                                        const std::wstring& label) {
    if (internalName.empty() || label.empty()) return;
    for (const auto& item : g_quickMods)
        if (item.internalName == internalName) return;

    std::wstring shortLabel;
    for (wchar_t c : label) if (iswupper(c)) shortLabel += c;
    if (shortLabel.empty() || shortLabel.length() == 1) {
        shortLabel = label.substr(0, std::min(size_t(3), label.size()));
        for (auto& c : shortLabel) c = towupper(c);
    }
    if (shortLabel.length() > 4) shortLabel.resize(4);
    g_quickMods.push_back({internalName, label, shortLabel});
}

void TogglePowerParamsQuickModifier(const wchar_t* internalName, const wchar_t* label) {
    if (!internalName || !label) return;
    std::wstring iname(internalName);
    bool removed = false;
    for (auto it = g_quickMods.begin(); it != g_quickMods.end(); ++it) {
        if (it->internalName == iname) {
            g_quickMods.erase(it);
            removed = true;
            break;
        }
    }
    if (!removed) AddPowerParamsQuickModifier(iname, label);
    SaveSettings();
    if (g_open && g_btnRight) InvalidateRect(g_btnRight, nullptr, TRUE);
    PositionBtnStrips();
}

bool IsPowerParamsQuickModifier(const wchar_t* internalName) {
    if (!internalName) return false;
    std::wstring iname(internalName);
    for (const auto& qm : g_quickMods) {
        if (qm.internalName == iname) return true;
    }
    return false;
}

// Mouse4 dynamic assignment — two slots: vertical (V) and horizontal (H)
// Keyed per base-object class so each object type remembers its own assignments
struct XB1Slot {
    std::wstring key;
    std::wstring label;
    IParamBlock2* pb = nullptr;
    ParamID pid = 0;
    ParamType2 type = (ParamType2)0;
    std::wstring msPath;
    int spIdx = -1;
    float displayVal = 0.f; // tracked value for OSD display
    void Clear() { key.clear(); label.clear(); pb=nullptr; pid=0; type=(ParamType2)0; msPath.clear(); spIdx=-1; displayVal=0.f; }
    bool Active() const { return !key.empty(); }
};
struct XB1Pair { std::wstring vKey, hKey; };
static std::map<std::wstring, XB1Pair> g_xb1Map; // baseClass → assignments
static XB1Slot g_xb1V; // active vertical slot (resolved for current selection)
static XB1Slot g_xb1H; // active horizontal slot
static std::wstring g_xb1Class; // current base class context
static HWND         g_osdWnd = nullptr;
static bool         g_osdClassRegistered = false;
static HWND         g_dragTip = nullptr; // cursor-following value tooltip
static bool         g_dragTipClassRegistered = false;

// Mouse4 keymap — configurable modifier combos
// Combo indices: 0=bare, 1=Shift, 2=Ctrl, 3=Ctrl+Shift, 4=Ctrl+Alt+Shift,
//                5=Alt, 6=Alt+Shift, 7=Ctrl+Alt, -1=disabled (config UI "Off")
static int g_kmGrab    = 0;  // screen space grab
static int g_kmTime    = 1;  // time slider
static int g_kmSlider  = 2;  // param slider drag
static int g_kmOpacity = 3;  // opacity slider
static int g_kmClear   = 4;  // clear slider assignments
static int g_kmUVGrab  = 5;  // UV island grab

// UV grab state — built once at drag start, mutated in-place during drag
struct UVDragState {
    INode*       node       = nullptr;
    bool         isPoly     = false;
    PolyObject*  polyObj    = nullptr;
    TriObject*   triObj     = nullptr;
    int          mapChannel = 1;
    std::vector<int>    uvVerts;     // map-vert indices in the island
    std::vector<UVVert> origUVs;     // originals, parallel to uvVerts
    UVVert       centroid   = UVVert(0.0f, 0.0f, 0.0f);
    POINT        startPt    = { 0, 0 };
    HWND         viewHwnd   = nullptr;
    // Screen-aligned grab: we translate UVs purely by cursor direction
    // (cursor right → U+, cursor up → V+) regardless of the UV mapping's
    // orientation on the hit triangle. A triangle-derived isotropic scale
    // (sqrt(UV_area / screen_area)) makes the motion feel proportional
    // to the texture size as it appears on screen.
    Point3       triP[3];            // object-space verts
    UVVert       triUV[3];           // UVs of hit triangle corners
    float        screenScale = 0.0f; // UV units per screen pixel
    bool         screenValid = false;
};
static UVDragState s_uv;

static void ResetUVDrag() {
    s_uv.node       = nullptr;
    s_uv.polyObj    = nullptr;
    s_uv.triObj     = nullptr;
    s_uv.uvVerts.clear();
    s_uv.origUVs.clear();
    s_uv.centroid   = UVVert(0.0f, 0.0f, 0.0f);
    s_uv.viewHwnd   = nullptr;
    s_uv.screenValid = false;
}

// RestoreObj that captures before/after UV vert positions for a UV island
// grab so Max's undo system can step over the operation cleanly.
class UVIslandRestore : public RestoreObj {
public:
    Object* obj   = nullptr;
    INode*  node  = nullptr;
    bool    isPoly = false;
    MNMesh* mn    = nullptr;
    Mesh*   mesh  = nullptr;
    int     channel = 1;
    std::vector<int>    uvVerts;
    std::vector<UVVert> beforeUVs;
    std::vector<UVVert> afterUVs;

    void Apply(const std::vector<UVVert>& uvs) {
        if (uvs.size() != uvVerts.size()) return;
        if (isPoly && mn) {
            MNMap* mp = mn->M(channel);
            if (!mp) return;
            for (int index : uvVerts)
                if (index < 0 || index >= mp->numv) return;
            for (size_t i = 0; i < uvVerts.size(); i++)
                mp->v[uvVerts[i]] = uvs[i];
            // Mirror the live-drag invalidation chain exactly: without
            // EPoly::LocalDataChanged + RefreshScreen the cached display
            // mesh keeps the stale UVs and undo appears to do nothing.
            PolyObject* po = (PolyObject*)obj;
            if (po) po->FreeCaches();
            EPoly* iep = po ? (EPoly*)po->GetInterface(EPOLY_INTERFACE) : nullptr;
            if (iep) {
                iep->LocalDataChanged(TEXMAP_CHANNEL);
                iep->RefreshScreen();
            }
            if (obj) obj->NotifyDependents(FOREVER, PART_TEXMAP, REFMSG_CHANGE);
        } else if (mesh) {
            if (!mesh->mapSupport(channel)) return;
            UVVert* mv = mesh->mapVerts(channel);
            int count = mesh->getNumMapVerts(channel);
            if (!mv) return;
            for (int index : uvVerts)
                if (index < 0 || index >= count) return;
            for (size_t i = 0; i < uvVerts.size(); i++)
                mv[uvVerts[i]] = uvs[i];
            mesh->InvalidateGeomCache();
            if (obj) obj->NotifyDependents(FOREVER, PART_TEXMAP, REFMSG_CHANGE);
        }
        if (node) {
            node->NotifyDependents(FOREVER, PART_TEXMAP, REFMSG_CHANGE);
            Interface* ip = GetCOREInterface();
            if (ip) node->InvalidateRect(ip->GetTime());
        }
        Interface* ip = GetCOREInterface();
        if (ip) ip->RedrawViews(ip->GetTime(), REDRAW_NORMAL);
    }
    void Restore(int /*isUndo*/) override { Apply(beforeUVs); }
    void Redo() override { Apply(afterUVs); }
    TSTR Description() override { return TSTR(_M("UV Island Grab")); }
    int  Size() override { return (int)(sizeof(*this) + uvVerts.size()*sizeof(int) + (beforeUVs.size()+afterUVs.size())*sizeof(UVVert)); }
};

// Walk a node's pipeline to its base object.
static Object* GetBaseObject(INode* node) {
    if (!node) return nullptr;
    Object* obj = node->GetObjectRef();
    while (obj && obj->SuperClassID() == GEN_DERIVOB_CLASS_ID) {
        obj = ((IDerivedObject*)obj)->GetObjRef();
    }
    return obj;
}

// BFS the UV island containing seedFace on an MNMesh map channel.
static bool BuildUVIslandFromMNMesh(MNMesh& mn, int channel, int seedFace, std::vector<int>& outVerts) {
    MNMap* mp = mn.M(channel);
    if (!mp || mp->numv == 0 || mp->numf == 0) return false;
    if (seedFace < 0 || seedFace >= mp->numf) return false;

    std::vector<std::vector<int>> uv2f(mp->numv);
    for (int f = 0; f < mp->numf; f++) {
        const MNMapFace& mf = mp->f[f];
        for (int j = 0; j < mf.deg; j++) {
            int vi = mf.tv[j];
            if (vi >= 0 && vi < mp->numv) uv2f[vi].push_back(f);
        }
    }

    std::vector<bool> visF(mp->numf, false);
    std::vector<bool> visV(mp->numv, false);
    std::vector<int>  stack; stack.reserve(64);
    stack.push_back(seedFace);
    visF[seedFace] = true;

    while (!stack.empty()) {
        int f = stack.back(); stack.pop_back();
        const MNMapFace& mf = mp->f[f];
        for (int j = 0; j < mf.deg; j++) {
            int vi = mf.tv[j];
            if (vi < 0 || vi >= mp->numv || visV[vi]) continue;
            visV[vi] = true;
            outVerts.push_back(vi);
            for (int nf : uv2f[vi]) {
                if (!visF[nf]) { visF[nf] = true; stack.push_back(nf); }
            }
        }
    }
    return !outVerts.empty();
}

// BFS the UV island containing seedFace on a Mesh (Editable Mesh).
static bool BuildUVIslandFromMesh(Mesh& mesh, int channel, int seedFace, std::vector<int>& outVerts) {
    if (!mesh.mapSupport(channel)) return false;
    int nFaces = mesh.getNumFaces();
    int nMV    = mesh.getNumMapVerts(channel);
    TVFace* mf = mesh.mapFaces(channel);
    if (!mf || nMV == 0 || nFaces == 0) return false;
    if (seedFace < 0 || seedFace >= nFaces) return false;

    std::vector<std::vector<int>> uv2f(nMV);
    for (int f = 0; f < nFaces; f++) {
        for (int j = 0; j < 3; j++) {
            int vi = (int)mf[f].t[j];
            if (vi >= 0 && vi < nMV) uv2f[vi].push_back(f);
        }
    }

    std::vector<bool> visF(nFaces, false);
    std::vector<bool> visV(nMV, false);
    std::vector<int>  stack; stack.reserve(64);
    stack.push_back(seedFace);
    visF[seedFace] = true;

    while (!stack.empty()) {
        int f = stack.back(); stack.pop_back();
        for (int j = 0; j < 3; j++) {
            int vi = (int)mf[f].t[j];
            if (vi < 0 || vi >= nMV || visV[vi]) continue;
            visV[vi] = true;
            outVerts.push_back(vi);
            for (int nf : uv2f[vi]) {
                if (!visF[nf]) { visF[nf] = true; stack.push_back(nf); }
            }
        }
    }
    return !outVerts.empty();
}

// Möller–Trumbore ray-triangle intersection. No back-face culling so the user
// can pick from any side. Writes the hit distance to outT on success.
static bool RayIntersectTri(const Ray& r, const Point3& a, const Point3& b, const Point3& c, float& outT) {
    const float EPS = 1e-7f;
    Point3 e1 = b - a;
    Point3 e2 = c - a;
    Point3 h  = r.dir ^ e2;
    float det = e1 % h;
    if (det > -EPS && det < EPS) return false;
    float invDet = 1.0f / det;
    Point3 s = r.p - a;
    float u = invDet * (s % h);
    if (u < 0.0f || u > 1.0f) return false;
    Point3 q = s ^ e1;
    float v = invDet * (r.dir % q);
    if (v < 0.0f || u + v > 1.0f) return false;
    float t = invDet * (e2 % q);
    if (t < EPS) return false;
    outT = t;
    return true;
}

// Build an object-space ray for the cursor.
static bool BuildPickRay(INode* node, HWND viewHwnd, const POINT& screenPt, Ray& outRay) {
    Interface* ip = GetCOREInterface();
    if (!ip || !node || !viewHwnd) return false;
    POINT clientPt = screenPt;
    ScreenToClient(viewHwnd, &clientPt);
    ViewExp& vpt = ip->GetViewExp(viewHwnd);
    Ray rayWorld;
    vpt.MapScreenToWorldRay((float)clientPt.x, (float)clientPt.y, rayWorld);
    Matrix3 inv = Inverse(node->GetObjectTM(ip->GetTime()));
    outRay.p   = inv.PointTransform(rayWorld.p);
    outRay.dir = inv.VectorTransform(rayWorld.dir);
    return true;
}

// Intersect ray with the plane of a triangle (unbounded). Returns the
// barycentric-style params (s, t) so the hit point is p[0] + s*(p[1]-p[0]) + t*(p[2]-p[0]).
static bool IntersectPlaneBary(const Ray& r, const Point3 p[3], float& outS, float& outT) {
    Point3 e1 = p[1] - p[0];
    Point3 e2 = p[2] - p[0];
    Point3 N  = e1 ^ e2;
    float denom = r.dir % N;
    if (fabsf(denom) < 1e-9f) return false;
    float ta = ((p[0] - r.p) % N) / denom;
    Point3 H = r.p + r.dir * ta;
    Point3 W = H - p[0];
    float d11 = e1 % e1;
    float d12 = e1 % e2;
    float d22 = e2 % e2;
    float det = d11 * d22 - d12 * d12;
    if (fabsf(det) < 1e-9f) return false;
    float dp1 = W % e1;
    float dp2 = W % e2;
    outS = (d22 * dp1 - d12 * dp2) / det;
    outT = (d11 * dp2 - d12 * dp1) / det;
    return true;
}

// Pick an MNMesh face under the cursor by triangulating each face and
// testing against the ray. Also returns the hit triangle's 3 object-space
// verts and 3 UVs on the requested map channel so the caller can do
// true screen-space cursor tracking.
static bool PickFaceMNMesh(MNMesh& mn, int channel, INode* node, HWND viewHwnd, const POINT& screenPt,
                           int& outFace, Point3 outTriP[3], UVVert outTriUV[3]) {
    Ray rayObj;
    if (!BuildPickRay(node, viewHwnd, screenPt, rayObj)) return false;

    MNMap* mp = mn.M(channel);
    if (!mp) return false;

    float bestT = 1e30f;
    int   bestFace = -1;
    int   bestI[3] = { 0, 1, 2 };
    Tab<int> tris;

    for (int f = 0; f < mn.numf; f++) {
        MNFace* face = mn.F(f);
        if (!face || face->GetFlag(MN_DEAD)) continue;
        if (face->deg < 3) continue;

        face->GetTriangles(tris);
        int numTris = tris.Count() / 3;
        for (int ti = 0; ti < numTris; ti++) {
            int i0 = tris[ti*3 + 0];
            int i1 = tris[ti*3 + 1];
            int i2 = tris[ti*3 + 2];
            if (i0 < 0 || i1 < 0 || i2 < 0) continue;
            const Point3& a = mn.P(face->vtx[i0]);
            const Point3& b = mn.P(face->vtx[i1]);
            const Point3& c = mn.P(face->vtx[i2]);
            float at;
            if (RayIntersectTri(rayObj, a, b, c, at) && at < bestT) {
                bestT = at;
                bestFace = f;
                bestI[0] = i0; bestI[1] = i1; bestI[2] = i2;
            }
        }
    }
    if (bestFace < 0) return false;

    MNFace* face = mn.F(bestFace);
    MNMapFace& mf = mp->f[bestFace];
    for (int k = 0; k < 3; k++) {
        outTriP[k]  = mn.P(face->vtx[bestI[k]]);
        outTriUV[k] = mp->v[mf.tv[bestI[k]]];
    }
    outFace = bestFace;
    return true;
}

// Cast a viewport ray and find the face index under the cursor.
static bool PickFaceUnderCursor(INode* node, HWND viewHwnd, const POINT& screenPt, int& outFace) {
    Interface* ip = GetCOREInterface();
    if (!ip || !node || !viewHwnd) return false;

    POINT clientPt = screenPt;
    ScreenToClient(viewHwnd, &clientPt);

    ViewExp& vpt = ip->GetViewExp(viewHwnd);
    Ray rayWorld;
    vpt.MapScreenToWorldRay((float)clientPt.x, (float)clientPt.y, rayWorld);

    TimeValue t = ip->GetTime();
    Matrix3 ntm = node->GetObjectTM(t);
    Matrix3 inv = Inverse(ntm);
    Ray rayObj;
    rayObj.p   = inv.PointTransform(rayWorld.p);
    rayObj.dir = inv.VectorTransform(rayWorld.dir);

    ObjectState os = node->EvalWorldState(t);
    if (!os.obj || !os.obj->CanConvertToType(Class_ID(TRIOBJ_CLASS_ID, 0)))
        return false;
    TriObject* tri = (TriObject*)os.obj->ConvertToType(t, Class_ID(TRIOBJ_CLASS_ID, 0));
    if (!tri) return false;
    bool needsDelete = (tri != (Object*)os.obj);

    Mesh& m = tri->GetMesh();
    float at; Point3 norm; DWORD fi = 0; Point3 bary;
    int hit = m.IntersectRay(rayObj, at, norm, fi, bary);

    if (needsDelete) tri->DeleteThis();
    if (!hit) return false;
    outFace = (int)fi;
    return true;
}

// Begin a UV grab: pick face, find island, cache originals + centroid.
static bool BeginUVGrab(INode* node, HWND viewHwnd, const POINT& screenPt) {
    if (!node || !viewHwnd) return false;
    Object* base = GetBaseObject(node);
    if (!base) return false;

    ResetUVDrag();
    s_uv.node       = node;
    s_uv.mapChannel = 1;
    s_uv.viewHwnd   = viewHwnd;
    s_uv.startPt    = screenPt;

    if (base->ClassID() == EPOLYOBJ_CLASS_ID) {
        s_uv.isPoly  = true;
        s_uv.polyObj = (PolyObject*)base;
        MNMesh& mn = s_uv.polyObj->GetMesh();
        int seedFace = -1;
        if (!PickFaceMNMesh(mn, 1, node, viewHwnd, screenPt, seedFace, s_uv.triP, s_uv.triUV)) {
            ResetUVDrag(); return false;
        }
        if (!BuildUVIslandFromMNMesh(mn, 1, seedFace, s_uv.uvVerts)) {
            ResetUVDrag(); return false;
        }
        MNMap* mp = mn.M(1);
        s_uv.origUVs.reserve(s_uv.uvVerts.size());
        UVVert sum(0.0f, 0.0f, 0.0f);
        for (int vi : s_uv.uvVerts) {
            UVVert v = mp->v[vi];
            s_uv.origUVs.push_back(v);
            sum += v;
        }
        s_uv.centroid = sum / (float)s_uv.uvVerts.size();
    }
    else if (base->ClassID() == Class_ID(EDITTRIOBJ_CLASS_ID, 0) ||
             base->ClassID() == Class_ID(TRIOBJ_CLASS_ID, 0)) {
        s_uv.isPoly = false;
        s_uv.triObj = (TriObject*)base;
        Mesh& m = s_uv.triObj->GetMesh();
        if (!m.mapSupport(1)) { ResetUVDrag(); return false; }
        int seedFace = -1;
        if (!PickFaceUnderCursor(node, viewHwnd, screenPt, seedFace)) {
            ResetUVDrag(); return false;
        }
        if (!BuildUVIslandFromMesh(m, 1, seedFace, s_uv.uvVerts)) {
            ResetUVDrag(); return false;
        }
        // Cache hit triangle's object-space verts + UVs for screen-space tracking.
        Face& face = m.faces[seedFace];
        TVFace& tf = m.mapFaces(1)[seedFace];
        UVVert* mv = m.mapVerts(1);
        for (int k = 0; k < 3; k++) {
            s_uv.triP[k]  = m.verts[face.v[k]];
            s_uv.triUV[k] = mv[tf.t[k]];
        }
        s_uv.origUVs.reserve(s_uv.uvVerts.size());
        UVVert sum(0.0f, 0.0f, 0.0f);
        for (int vi : s_uv.uvVerts) {
            UVVert v = mv[vi];
            s_uv.origUVs.push_back(v);
            sum += v;
        }
        s_uv.centroid = sum / (float)s_uv.uvVerts.size();
    }
    else {
        ResetUVDrag();
        return false;
    }

    // Compute an isotropic UV-per-pixel scale from the hit triangle by
    // comparing its UV area with its screen-projected area. Independent
    // of UV orientation → direction of drag is pure screen-aligned.
    Interface* ipNow = GetCOREInterface();
    if (ipNow) {
        ViewExp& vpt = ipNow->GetViewExp(s_uv.viewHwnd);
        GraphicsWindow* gw = vpt.getGW();
        if (gw) {
            Matrix3 ntm = node->GetObjectTM(ipNow->GetTime());
            Matrix3 identity;
            gw->setTransform(identity);
            Point3 sp[3];
            for (int k = 0; k < 3; k++) {
                Point3 world = ntm.PointTransform(s_uv.triP[k]);
                gw->transPoint(&world, &sp[k]);
            }
            float ds1x = sp[1].x - sp[0].x, ds1y = sp[1].y - sp[0].y;
            float ds2x = sp[2].x - sp[0].x, ds2y = sp[2].y - sp[0].y;
            float screenArea = fabsf(ds1x * ds2y - ds1y * ds2x);
            float du1 = s_uv.triUV[1].x - s_uv.triUV[0].x;
            float dv1 = s_uv.triUV[1].y - s_uv.triUV[0].y;
            float du2 = s_uv.triUV[2].x - s_uv.triUV[0].x;
            float dv2 = s_uv.triUV[2].y - s_uv.triUV[0].y;
            float uvArea = fabsf(du1 * dv2 - dv1 * du2);
            if (screenArea > 1e-4f && uvArea > 1e-10f) {
                s_uv.screenScale = sqrtf(uvArea / screenArea);
                s_uv.screenValid = true;
            }
        }
    }
    return true;

}

// Apply a transform from the cached originals based on screen delta + modifiers.
static void ApplyUVDrag(int dxPix, int dyPix, bool ctrl, bool shift) {
    if (s_uv.uvVerts.empty()) return;

    UVVert* base = nullptr;
    MNMesh* mn   = nullptr;
    Mesh*   me   = nullptr;
    if (s_uv.isPoly && s_uv.polyObj) {
        mn = &s_uv.polyObj->GetMesh();
        MNMap* mp = mn->M(s_uv.mapChannel);
        if (!mp) return;
        base = mp->v;
    }
    else if (!s_uv.isPoly && s_uv.triObj) {
        me = &s_uv.triObj->GetMesh();
        if (!me->mapSupport(s_uv.mapChannel)) return;
        base = me->mapVerts(s_uv.mapChannel);
    }
    if (!base) return;

    const UVVert c = s_uv.centroid;

    if (ctrl) {
        // Rotate around centroid: dx pixels → angle (radians)
        float angle = (float)dxPix * 0.01f;
        float cs = cosf(angle), sn = sinf(angle);
        for (size_t i = 0; i < s_uv.uvVerts.size(); i++) {
            const UVVert& o = s_uv.origUVs[i];
            float ox = o.x - c.x, oy = o.y - c.y;
            UVVert& dst = base[s_uv.uvVerts[i]];
            dst.x = c.x + ox * cs - oy * sn;
            dst.y = c.y + ox * sn + oy * cs;
        }
    }
    else if (shift) {
        // Scale around centroid: dx pixels → scale factor
        float k = 1.0f + (float)dxPix * 0.005f;
        if (k < 0.01f) k = 0.01f;
        for (size_t i = 0; i < s_uv.uvVerts.size(); i++) {
            const UVVert& o = s_uv.origUVs[i];
            UVVert& dst = base[s_uv.uvVerts[i]];
            dst.x = c.x + (o.x - c.x) * k;
            dst.y = c.y + (o.y - c.y) * k;
        }
    }
    else {
        // Pure screen-aligned UV translation — direction is entirely
        // determined by cursor, never by the UV mapping's orientation
        // on the triangle. Scale is isotropic, derived from the hit
        // triangle at drag start (UV area / screen area).
        // Invert the cursor delta so dragging follows the visible texture
        // motion in screen space instead of moving the UV island opposite it.
        float du = 0.0f, dv = 0.0f;
        if (s_uv.screenValid) {
            du = -(float)dxPix * s_uv.screenScale;
            dv =  (float)dyPix * s_uv.screenScale;
        }
        for (size_t i = 0; i < s_uv.uvVerts.size(); i++) {
            const UVVert& o = s_uv.origUVs[i];
            UVVert& dst = base[s_uv.uvVerts[i]];
            dst.x = o.x + du;
            dst.y = o.y + dv;
        }
    }

    // Invalidate caches and notify the dependency chain so the viewport
    // re-binds the texture against the new UVs.
    if (s_uv.isPoly && s_uv.polyObj) {
        s_uv.polyObj->FreeCaches();
        // EPoly::LocalDataChanged is the official invalidation hook —
        // without it the cached display mesh keeps the stale UVs.
        EPoly* iep = (EPoly*)s_uv.polyObj->GetInterface(EPOLY_INTERFACE);
        if (iep) {
            iep->LocalDataChanged(TEXMAP_CHANNEL);
            iep->RefreshScreen();
        }
        s_uv.polyObj->NotifyDependents(FOREVER, PART_TEXMAP, REFMSG_CHANGE);
    }
    else if (s_uv.triObj) {
        s_uv.triObj->mesh.InvalidateGeomCache();
        s_uv.triObj->NotifyDependents(FOREVER, PART_TEXMAP, REFMSG_CHANGE);
    }
    if (s_uv.node) {
        s_uv.node->NotifyDependents(FOREVER, PART_TEXMAP, REFMSG_CHANGE);
        Interface* ip = GetCOREInterface();
        if (ip) s_uv.node->InvalidateRect(ip->GetTime());
    }

    Interface* ip = GetCOREInterface();
    if (ip) ip->RedrawViews(ip->GetTime(), REDRAW_NORMAL);
}

static std::wstring GetSelBaseClass() {
    Interface* ip = GetCOREInterface();
    if (!ip || ip->GetSelNodeCount() == 0) return {};
    INode* nd = ip->GetSelNode(0);
    if (!nd) return {};
    Object* obj = nd->GetObjectRef();
    while (obj && obj->SuperClassID() == GEN_DERIVOB_CLASS_ID)
        obj = ((IDerivedObject*)obj)->GetObjRef();
    if (!obj) return {};
    MSTR cn; obj->GetClassName(cn, false);
    return (cn.data() && cn.data()[0]) ? std::wstring(cn.data()) : L"Object";
}

// Stash current active slots back into the map
static void StashXB1() {
    if (!g_xb1Class.empty()) {
        if (g_xb1V.Active() || g_xb1H.Active())
            g_xb1Map[g_xb1Class] = { g_xb1V.key, g_xb1H.key };
        else
            g_xb1Map.erase(g_xb1Class);
    }
}

// Load slots for the current selection's base class (keys only — resolve at drag time)
static std::wstring PrettyLabel(const std::wstring& raw, const std::wstring& groupTitle); // forward decl
static std::wstring LabelFromKey(const std::wstring& savedKey) {
    int ordinal = 0;
    const std::wstring key = DecodeFieldKey(savedKey, ordinal);
    size_t sep = key.find(L':');
    if (sep == std::wstring::npos) return key;
    std::wstring cls = key.substr(0, sep);
    std::wstring raw = key.substr(sep + 1);
    return PrettyLabel(raw, cls) + (ordinal > 0 ? L" [" + std::to_wstring(ordinal + 1) + L"]" : L"");
}

static void SyncXB1ToSelection() {
    std::wstring cls = GetSelBaseClass();
    if (cls == g_xb1Class) return; // no change
    StashXB1();
    g_xb1V.Clear(); g_xb1H.Clear();
    g_xb1Class = cls;
    auto it = g_xb1Map.find(cls);
    if (it != g_xb1Map.end()) {
        if (!it->second.vKey.empty()) {
            g_xb1V.key = it->second.vKey;
            g_xb1V.label = LabelFromKey(it->second.vKey);
        }
        if (!it->second.hKey.empty()) {
            g_xb1H.key = it->second.hKey;
            g_xb1H.label = LabelFromKey(it->second.hKey);
        }
    }
}

static void SaveXB1Assignment() {
    StashXB1();
    SaveSettings(); // XB1 data is now in [config] section of FlowState.cfg
}

// ── Fade animation (non-blocking, ease-out curve) ───────────────
constexpr UINT_PTR kFadeTimerId = 99;
constexpr int kFadeDurationMs = 80;   // total fade time
constexpr int kFadeIntervalMs = 10;   // timer tick

struct FadeState {
    HWND hwnd = nullptr;
    bool fadingIn = false;
    bool fadingOut = false;
    DWORD startTime = 0;
    POINT basePos = {};
    POINT compPos[4] = {};
    // Companion windows to fade alongside
    HWND companions[4] = {};
    int numCompanions = 0;
};
static FadeState g_fade;

static void FadeSetAlpha(BYTE alpha) {
    SetLayeredWindowAttributes(g_fade.hwnd, 0, alpha, LWA_ALPHA);
    for (int i = 0; i < g_fade.numCompanions; i++)
        if (g_fade.companions[i] && IsWindowVisible(g_fade.companions[i]))
            SetLayeredWindowAttributes(g_fade.companions[i], 0, alpha, LWA_ALPHA);
}

static void FadeSetPos(float curve) {
    // fadingIn: curve goes 0->1. offset goes 15->0. pos = base + offset (slides UP to base)
    // fadingOut: curve goes 0->1. offset goes 0->10. pos = base + offset (slides DOWN from base)
    int offset = g_fade.fadingIn ? (int)(15.0f * (1.0f - curve)) : (int)(10.0f * curve);
    
    SetWindowPos(g_fade.hwnd, nullptr, g_fade.basePos.x, g_fade.basePos.y + offset, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    for (int i = 0; i < g_fade.numCompanions; i++) {
        if (g_fade.companions[i] && IsWindowVisible(g_fade.companions[i])) {
            SetWindowPos(g_fade.companions[i], nullptr, g_fade.compPos[i].x, g_fade.compPos[i].y + offset, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
}

static void CALLBACK FadeTimerProc(HWND, UINT, UINT_PTR, DWORD) {
    float t = (float)(GetTickCount() - g_fade.startTime) / (float)kFadeDurationMs;
    if (t >= 1.0f) t = 1.0f;
    // Cubic ease-out: fast start, smooth settle for both alpha and pos
    float curve = g_fade.fadingIn ? (1.0f - (1.0f-t)*(1.0f-t)*(1.0f-t)) : (t*t*t);
    BYTE alpha = g_fade.fadingIn ? (BYTE)(curve * 255.0f) : (BYTE)((1.0f - curve) * 255.0f);
    FadeSetAlpha(alpha);
    FadeSetPos(curve);
    if (t >= 1.0f) {
        KillTimer(g_fade.hwnd, kFadeTimerId);
        if (g_fade.fadingOut) {
            ShowWindow(g_fade.hwnd, SW_HIDE);
            FadeSetAlpha(255); // reset for next show
            SetWindowPos(g_fade.hwnd, nullptr, g_fade.basePos.x, g_fade.basePos.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            for (int i = 0; i < g_fade.numCompanions; i++) {
                if (g_fade.companions[i]) SetWindowPos(g_fade.companions[i], nullptr, g_fade.compPos[i].x, g_fade.compPos[i].y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        } else {
            SetWindowPos(g_fade.hwnd, nullptr, g_fade.basePos.x, g_fade.basePos.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            for (int i = 0; i < g_fade.numCompanions; i++) {
                if (g_fade.companions[i]) SetWindowPos(g_fade.companions[i], nullptr, g_fade.compPos[i].x, g_fade.compPos[i].y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
        g_fade.fadingIn = g_fade.fadingOut = false;
    }
}

static void FadeIn(HWND hwnd, HWND* companions = nullptr, int numComp = 0) {
    g_fade.hwnd = hwnd;
    g_fade.fadingIn = true; g_fade.fadingOut = false;
    g_fade.startTime = GetTickCount();
    g_fade.numCompanions = std::min(numComp, 4);

    // Set alpha to 0 BEFORE showing anything — prevents flash
    SetLayeredWindowAttributes(hwnd, 0, 0, LWA_ALPHA);
    for (int i = 0; i < numComp && i < 4; i++) {
        g_fade.companions[i] = companions[i];
        if (companions[i])
            SetLayeredWindowAttributes(companions[i], 0, 0, LWA_ALPHA);
    }

    // Now show windows (invisible at alpha 0)
    ShowWindow(hwnd, SW_SHOWNA);
    RECT r; GetWindowRect(hwnd, &r); g_fade.basePos = {r.left, r.top};
    for (int i = 0; i < g_fade.numCompanions; i++) {
        if (g_fade.companions[i]) {
            ShowWindow(g_fade.companions[i], SW_SHOWNA);
            RECT cr; GetWindowRect(g_fade.companions[i], &cr);
            g_fade.compPos[i] = {cr.left, cr.top};
        }
    }

    // Apply initial offset position
    FadeSetPos(0.0f);

    SetTimer(hwnd, kFadeTimerId, kFadeIntervalMs, FadeTimerProc);
}

static void FadeOut(HWND hwnd) {
    if (!IsWindowVisible(hwnd)) return;
    g_fade.hwnd = hwnd;
    g_fade.fadingOut = true; g_fade.fadingIn = false;
    g_fade.startTime = GetTickCount();
    RECT r; GetWindowRect(hwnd, &r); g_fade.basePos = {r.left, r.top};
    for (int i = 0; i < g_fade.numCompanions; i++) {
        if (g_fade.companions[i]) {
            RECT cr; GetWindowRect(g_fade.companions[i], &cr);
            g_fade.compPos[i] = {cr.left, cr.top};
        }
    }
    SetTimer(hwnd, kFadeTimerId, kFadeIntervalMs, FadeTimerProc);
}

// Forward declarations (defined later in file)
static bool IsFloat(ParamType2 t);
static bool IsInt(ParamType2 t);
static int  ClampDragDelta(int delta);
static bool IsWritableParam(IParamBlock2* pb, ParamID pid);
static bool SetPB2FloatSafe(IParamBlock2* pb, ParamID pid, ParamType2 type, TimeValue t, float value);
static bool SetPB2IntSafe(IParamBlock2* pb, ParamID pid, ParamType2 type, TimeValue t, int value);
static bool SetPB2BoolSafe(IParamBlock2* pb, ParamID pid, TimeValue t, int value);
static bool TogglePB2BoolSafe(IParamBlock2* pb, ParamID pid, TimeValue t);
static std::wstring PropFromKey(const EditField& ef);
static bool FindParam(INode* node, const std::wstring& key,
                      IParamBlock2*& outPB, ParamID& outID, ParamType2& outType);

// Several selected nodes can share the very same parameter block.
struct PB2VisitSet {
    std::map<IParamBlock2*, std::set<ParamID>> visited;
    bool First(IParamBlock2* pb, ParamID id) { return visited[pb].insert(id).second; }
};

// PB1 objects (including Rectangle and the other SimpleShape primitives) are
// reflected through MAXScript.  `$` is a node for one selected object but an
// ObjectSet for multiple objects, so never use it as the read/schema anchor.
// Store only the path suffix and explicitly choose either selection[1] for
// display/schema reads or the current loop variable for per-object writes.
static std::wstring MsPathSuffix(const std::wstring& path) {
    if (path.empty()) return L".baseObject";
    if (path[0] == L'$') return path.substr(1);
    static const std::wstring firstPrefix = L"selection[1]";
    if (path.compare(0, firstPrefix.size(), firstPrefix) == 0)
        return path.substr(firstPrefix.size());
    return path[0] == L'.' ? path : L"." + path;
}

static std::wstring MsFirstSelectedPath(const std::wstring& path) {
    return L"selection[1]" + MsPathSuffix(path);
}

static std::wstring MsPerSelectedPath(const std::wstring& path) {
    return L"obj" + MsPathSuffix(path);
}

// Match FindParam's PB2 behavior: the first selected object defines the
// schema, and only selected targets with the same object/modifier class are
// edited.  This prevents a Rectangle width edit from leaking into an
// unrelated selected class that happens to expose a property with that name.
static std::wstring MsSameClassFilter(const std::wstring& path) {
    return L" where (try((classof " + MsPerSelectedPath(path) +
        L") == (classof " + MsFirstSelectedPath(path) + L"))catch(false))";
}

static std::wstring MsUniqueSelectedNodes(const std::wstring& path) {
    return L"(local nodes=#();local seen=#();for obj in selection" +
        MsSameClassFilter(path) + L" do (local target=" + MsPerSelectedPath(path) +
        L";if (findItem seen target)==0 do (append seen target;append nodes obj));nodes)";
}

static std::wstring MsPB1DragScale(bool coarse, bool fine) {
    std::wstring scale = L"(if (abs v)>0.001 then (abs v)*0.01 else 0.001)";
    if (coarse) scale += L"*10.0";
    if (fine)   scale += L"*0.1";
    return scale;
}

static void ShowOSD(const std::wstring& text) {
    HWND maxWnd = GetCOREInterface() ? GetCOREInterface()->GetMAXHWnd() : nullptr;
    if (!maxWnd) return;
    RECT wr; GetWindowRect(maxWnd, &wr);
    int cx = (wr.left + wr.right) / 2;
    int cy = (wr.top + wr.bottom) / 2;

    if (!g_osdWnd) {
        if (!g_osdClassRegistered) {
            WNDCLASSEX wc = { sizeof(wc) };
            wc.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
                if (m == WM_PAINT) {
                    PAINTSTRUCT ps; HDC hdc = BeginPaint(h, &ps);
                    RECT rc; GetClientRect(h, &rc);
                    HBRUSH bg = CreateSolidBrush(RGB(30, 30, 30));
                    FillRect(hdc, &rc, bg); DeleteObject(bg);
                    SetBkMode(hdc, TRANSPARENT);
                    SetTextColor(hdc, RGB(38, 148, 168));
                    HFONT f = CreateFont(-18, 0,0,0, FW_BOLD, 0,0,0, DEFAULT_CHARSET,
                        0,0,CLEARTYPE_QUALITY,0, _T("Segoe UI"));
                    HFONT old = (HFONT)SelectObject(hdc, f);
                    wchar_t buf[128] = {};
                    GetWindowTextW(h, buf, 128);
                    DrawTextW(hdc, buf, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    SelectObject(hdc, old); DeleteObject(f);
                    EndPaint(h, &ps);
                    return 0;
                }
                if (m == WM_TIMER) { ShowWindow(h, SW_HIDE); KillTimer(h, 1); return 0; }
                return DefWindowProc(h, m, w, l);
            };
            wc.hInstance = hInstance;
            wc.lpszClassName = _T("FlowStateOSD");
            g_osdClassRegistered = RegisterClassEx(&wc) != 0 ||
                GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
        }
        if (g_osdClassRegistered) {
            g_osdWnd = CreateWindowEx(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                _T("FlowStateOSD"), _T(""), WS_POPUP,
                0, 0, 280, 36, nullptr, nullptr, hInstance, nullptr);
        }
    }
    if (!g_osdWnd) return;
    SetWindowTextW(g_osdWnd, text.c_str());
    SetWindowPos(g_osdWnd, HWND_TOPMOST, cx - 140, cy - 18, 280, 36, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_osdWnd, nullptr, TRUE);
    SetTimer(g_osdWnd, 1, 1200, nullptr);
}

// Immediately hide the OSD and kill its auto-hide timer. Called at drag-start
// sites so a still-visible OSD from a recent action (slot assign, mode switch)
// doesn't linger into the drag — WM_TIMER can get starved by the high-frequency
// mouse-move/redraw pump during scrub, leaving the OSD apparently stuck.
static void HideOSD() {
    if (!g_osdWnd) return;
    KillTimer(g_osdWnd, 1);
    ShowWindow(g_osdWnd, SW_HIDE);
}

static std::wstring FmtFloat(float v) {
    wchar_t buf[32];
    float a = v < 0 ? -v : v;
    if (a >= 100.f)     swprintf(buf, 32, L"%.0f", v);
    else if (a >= 1.f)  swprintf(buf, 32, L"%.1f", v);
    else                swprintf(buf, 32, L"%.2f", v);
    return buf;
}

static std::wstring ReadSlotValue(const XB1Slot& slot) {
    if (!slot.Active()) return {};
    Interface* ip = GetCOREInterface();
    TimeValue t = ip ? ip->GetTime() : 0;
    if (slot.pb) {
        if (IsFloat(slot.type)) return FmtFloat(slot.pb->GetFloat(slot.pid, t));
        if (slot.type == TYPE_BOOL) return slot.pb->GetInt(slot.pid, t) ? L"On" : L"Off";
        return std::to_wstring(slot.pb->GetInt(slot.pid, t));
    }
    if (slot.spIdx >= 0) return FmtFloat(g_splineVals[slot.spIdx]);
    // PB1 — use tracked displayVal (set at drag start, updated per frame)
    if (slot.type == (ParamType2)TYPE_BOOL)
        return slot.displayVal != 0.0f ? L"On" : L"Off";
    return FmtFloat(slot.displayVal);
}

static HFONT g_tipFont = nullptr;
static HBRUSH g_tipBg  = nullptr;

static void ShowDragTip(const POINT& pt, const std::wstring& text) {
    PanelDpiScope dpiScope;
    if (!g_tipFont) g_tipFont = CreateFont(-UiPx(12), 0,0,0, FW_NORMAL, 0,0,0, DEFAULT_CHARSET,
        0,0,CLEARTYPE_QUALITY,0, _T("Segoe UI"));
    if (!g_tipBg) g_tipBg = CreateSolidBrush(RGB(30, 30, 30));

    if (!g_dragTip) {
        if (!g_dragTipClassRegistered) {
            WNDCLASSEX wc = { sizeof(wc) };
            wc.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
                if (m == WM_PAINT) {
                    PAINTSTRUCT ps; HDC hdc = BeginPaint(h, &ps);
                    RECT rc; GetClientRect(h, &rc);
                    FillRect(hdc, &rc, g_tipBg);
                    SetBkMode(hdc, TRANSPARENT);
                    SetTextColor(hdc, RGB(200, 220, 230));
                    HFONT old = (HFONT)SelectObject(hdc, g_tipFont);
                    wchar_t buf[128] = {};
                    GetWindowTextW(h, buf, 128);
                    DrawTextW(hdc, buf, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                    SelectObject(hdc, old);
                    EndPaint(h, &ps);
                    return 0;
                }
                return DefWindowProc(h, m, w, l);
            };
            wc.hInstance = hInstance;
            wc.lpszClassName = _T("FlowStateDragTip");
            g_dragTipClassRegistered = RegisterClassEx(&wc) != 0 ||
                GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
        }
        if (g_dragTipClassRegistered) {
            g_dragTip = CreateWindowEx(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                _T("FlowStateDragTip"), _T(""), WS_POPUP,
                0, 0, 1, 1, nullptr, nullptr, hInstance, nullptr);
        }
    }
    if (!g_dragTip) return;
    // Measure and position — no font alloc
    HDC hdc = GetDC(g_dragTip);
    HFONT old = (HFONT)SelectObject(hdc, g_tipFont);
    SIZE sz; GetTextExtentPoint32W(hdc, text.c_str(), (int)text.size(), &sz);
    SelectObject(hdc, old);
    ReleaseDC(g_dragTip, hdc);

    int w = sz.cx + UiPx(8), h = sz.cy + UiPx(4);
    SetWindowTextW(g_dragTip, text.c_str());
    SetWindowPos(g_dragTip, HWND_TOPMOST, pt.x + UiPx(16), pt.y + UiPx(16), w, h,
        SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_dragTip, nullptr, TRUE);
}

static void HideDragTip() {
    if (g_dragTip) ShowWindow(g_dragTip, SW_HIDE);
}

static int g_contentStartY = 0;  // where scrollable content begins

// Tool tip overlay (shows active EPoly tool name near cursor)
static HWND g_toolTip = nullptr;
static const TCHAR* kToolTipClass = _T("PPToolTip");

// Scroll
static int g_scrollY   = 0;
static int g_contentH  = 0;  // total content height
static int g_viewH     = 0;  // visible content area height


static std::vector<EditField>   g_edits;
static std::vector<ActionBtn>   g_actions;
static std::vector<GroupHeader> g_groups;
static std::wstring             g_nodeName;
static POINT                    g_panelPos = {0,0};
static bool                     g_freshOpen = false; // true during OpenPanel, prevents BuildLayout from overriding cursor pos

// ── Persistent settings ─────────────────────────────────────────
static std::set<std::wstring> g_collapsed;
static std::set<std::wstring> g_hidden;

// A group that starts closed is open only once the user opened it; that choice is kept in
// g_collapsed as "+<key>", so it is saved with the collapsed keys.
static bool IsGroupCollapsed(const GroupHeader& gh) {
    const std::wstring& key = GroupCollapseKey(gh);
    if (g_collapsed.count(key)) return true;
    return gh.defaultCollapsed && !g_collapsed.count(L"+" + key);
}

static void ToggleGroupCollapsed(const GroupHeader& gh) {
    const std::wstring key = GroupCollapseKey(gh);
    if (IsGroupCollapsed(gh)) {
        g_collapsed.erase(key);
        if (gh.defaultCollapsed) g_collapsed.insert(L"+" + key);
    } else {
        g_collapsed.insert(key);
        g_collapsed.erase(L"+" + key);
    }
}

// A rollout is not laid out while the stack entry it belongs to is collapsed.
static bool IsGroupHidden(const GroupHeader& gh) {
    return gh.sub && gh.parent >= 0 && gh.parent < (int)g_groups.size() &&
           IsGroupCollapsed(g_groups[gh.parent]);
}

// How far a rollout's heading and rows sit in from the stack entry's.
static int GroupIndent(const GroupHeader& gh) { return gh.sub ? UiPx(10) : 0; }

// Walks the groups that are laid out, top to bottom from `y`: a gap before every stack entry
// but the first, the heading line, then the rows of an open group. `visit(index, headingY)`
// returns false to stop. Returns the Y below the last group visited.
template <class Visit>
static int WalkGroups(int y, Visit&& visit) {
    for (size_t gi = 0; gi < g_groups.size(); ++gi) {
        const GroupHeader& gh = g_groups[gi];
        if (IsGroupHidden(gh)) continue;
        if (gi > 0 && !gh.sub) y += kGroupGap;
        if (!visit((int)gi, y)) return y;
        y += kLineH;
        if (!IsGroupCollapsed(gh)) y += gh.count * kLineH;
    }
    return y;
}

static std::wstring GetCfgPath() {
    Interface* ip = GetCOREInterface();
    if (!ip) return L"";
    MSTR dirStr = ip->GetDir(APP_PLUGCFG_DIR);
    const MCHAR* dir = dirStr.data();
    if (!dir || !dir[0]) return L"";
    return std::wstring(dir) + L"\\FlowState.cfg";
}

static void SaveSettings() {
    std::wstring path = GetCfgPath();
    if (path.empty()) return;
    // Per-process/thread staging avoids one Max instance truncating another
    // instance's in-progress config write.
    std::wstring tmpPath = path + L".tmp." + std::to_wstring(GetCurrentProcessId()) +
        L"." + std::to_wstring(GetCurrentThreadId());
    FILE* f = _wfopen(tmpPath.c_str(), L"w");
    if (!f) return;

    // [config] — module/input flags & XB1 assignments
    fwprintf(f, L"[config]\n");
    if (!g_enablePowerParams) fwprintf(f, L"PowerParams=0\n");
    if (!g_enablePowerShader) fwprintf(f, L"PowerShader=0\n");
    if (!g_enableSideKeys)    fwprintf(f, L"SideKeys=0\n");
    if (g_showSubObj)         fwprintf(f, L"SubObjToggles=1\n");
    if (!g_tabShader)         fwprintf(f, L"TabShader=0\n");
    if (g_lightTheme)         fwprintf(f, L"LightTheme=1\n");
    fwprintf(f, L"PanelScale=%d\n", g_panelScalePercent);
    for (auto& [cls, pair] : g_xb1Map) {
        if (pair.vKey.empty() && pair.hKey.empty()) continue;
        fwprintf(f, L"XB1:%s=%s|%s\n", cls.c_str(), pair.vKey.c_str(), pair.hKey.c_str());
    }
    // Keymap (only write non-defaults)
    if (g_kmGrab != 0)    fwprintf(f, L"Key:grab=%d\n", g_kmGrab);
    if (g_kmTime != 1)    fwprintf(f, L"Key:time=%d\n", g_kmTime);
    if (g_kmSlider != 2)  fwprintf(f, L"Key:slider=%d\n", g_kmSlider);
    if (g_kmOpacity != 3) fwprintf(f, L"Key:opacity=%d\n", g_kmOpacity);
    if (g_kmClear != 4)   fwprintf(f, L"Key:clear=%d\n", g_kmClear);
    if (g_kmUVGrab != 5)  fwprintf(f, L"Key:uvgrab=%d\n", g_kmUVGrab);
    // PowerShader view modes (PSTab / PSFavs / PSScene / PSShllRes)
    PowerShader::WriteConfigLines(f);

    // [params] — collapsed, hidden, favorites, quick mods
    fwprintf(f, L"[params]\n");
    for (auto& s : g_collapsed) fwprintf(f, L"C:%s\n", s.c_str());
    for (auto& s : g_hidden)    fwprintf(f, L"H:%s\n", s.c_str());
    for (auto& s : g_favorites) fwprintf(f, L"F:%s\n", s.c_str());
    for (auto& qm : g_quickMods)
        fwprintf(f, L"Q:%s|%s\n", qm.internalName.c_str(), qm.label.c_str());

    // [pins] and [bricks] — PowerShader data
    PowerShader::WritePinsSection(f);
    PowerShader::WriteBricksSection(f);

    bool writeOK = fflush(f) == 0 && ferror(f) == 0;
    if (fclose(f) != 0) writeOK = false;
    if (!writeOK || !MoveFileExW(tmpPath.c_str(), path.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        DeleteFileW(tmpPath.c_str());
}

// Non-static wrapper so powershader.cpp can trigger a full save
void FlowState_SaveSettings() { SaveSettings(); }

static void NormalizeKeymap() {
    bool used[8] = {};
    int* assignments[] = {
        &g_kmGrab, &g_kmTime, &g_kmSlider,
        &g_kmOpacity, &g_kmClear, &g_kmUVGrab
    };
    for (int* value : assignments) {
        if (*value < -1 || *value > 7) *value = -1;
        if (*value >= 0) {
            if (used[*value]) *value = -1;
            else used[*value] = true;
        }
    }
}

static void LoadSettings() {
    g_panelScalePercent = 100;
    g_enablePowerParams = true;
    g_enablePowerShader = true;
    g_enableSideKeys = true;
    g_showSubObj = false;
    g_tabShader = true;
    g_lightTheme = false;
    g_collapsed.clear(); g_hidden.clear(); g_favorites.clear(); g_quickMods.clear();
    g_xb1Map.clear();
    g_xb1V.Clear(); g_xb1H.Clear(); g_xb1Class.clear();
    PowerShader::ClearPersistent();
    g_kmGrab = 0; g_kmTime = 1; g_kmSlider = 2; g_kmOpacity = 3; g_kmClear = 4; g_kmUVGrab = 5;

    std::wstring path = GetCfgPath();
    if (path.empty()) { UpdateTheme(false); PowerShader::ReloadTheme(false); ModStack::ReloadTheme(false); return; }
    FILE* f = _wfopen(path.c_str(), L"r");
    if (!f) {
        // Try legacy files for migration
        std::wstring dir = path.substr(0, path.rfind(L'\\') + 1);
        f = _wfopen((dir + L"PowerParams.cfg").c_str(), L"r");
        if (f) {
            // Legacy format: no sections, just prefixed lines
            wchar_t line[512];
            while (fgetws(line, 512, f)) {
                size_t len = wcslen(line);
                while (len > 0 && (line[len-1]==L'\n'||line[len-1]==L'\r')) line[--len]=0;
                if (len < 3 || line[1] != L':') continue;
                std::wstring val(line + 2);
                switch (line[0]) {
                case L'C': g_collapsed.insert(val); break;
                case L'F': if (!val.empty() && val[0] != L':') g_favorites.insert(val); break;
                case L'H': g_hidden.insert(val); break;
                case L'Q': { size_t p = val.find(L'|'); if (p != std::wstring::npos) AddPowerParamsQuickModifier(val.substr(0,p), val.substr(p+1)); break; }
                }
            }
            fclose(f);
            SaveSettings(); // migrate to new unified file
            UpdateTheme(false); PowerShader::ReloadTheme(false); ModStack::ReloadTheme(false);
            return;
        }
        UpdateTheme(false); PowerShader::ReloadTheme(false); ModStack::ReloadTheme(false);
        return;
    }

    enum Section { SEC_NONE, SEC_CONFIG, SEC_PARAMS, SEC_PINS, SEC_BRICKS };
    Section sec = SEC_NONE;
    wchar_t line[512];
    while (fgetws(line, 512, f)) {
        size_t len = wcslen(line);
        while (len > 0 && (line[len-1]==L'\n'||line[len-1]==L'\r')) line[--len]=0;
        if (len == 0) continue;

        // Section headers
        if (wcscmp(line, L"[config]") == 0)  { sec = SEC_CONFIG; continue; }
        if (wcscmp(line, L"[params]") == 0)  { sec = SEC_PARAMS; continue; }
        if (wcscmp(line, L"[pins]") == 0)    { sec = SEC_PINS;   continue; }
        if (wcscmp(line, L"[bricks]") == 0)  { sec = SEC_BRICKS; continue; }
        if (len >= 2 && line[0] == L'[' && line[len - 1] == L']') {
            sec = SEC_NONE;
            continue;
        }

        std::wstring l(line);

        if (sec == SEC_CONFIG) {
            if (l == L"PowerParams=0")   g_enablePowerParams = false;
            if (l == L"PowerShader=0")   g_enablePowerShader = false;
            if (l == L"SideKeys=0")      g_enableSideKeys = false;
            if (l == L"SubObjToggles=1") g_showSubObj = true;
            if (l == L"TabShader=0")     g_tabShader = false;
            if (l == L"LightTheme=1")    g_lightTheme = true;
            if (l.compare(0, 11, L"PanelScale=") == 0) {
                const wchar_t* start = l.c_str() + 11;
                wchar_t* end = nullptr;
                errno = 0;
                long scale = wcstol(start, &end, 10);
                if (end != start && *end == 0 && errno != ERANGE)
                    g_panelScalePercent = (int)std::clamp(scale, (long)kMinPanelScale, (long)kMaxPanelScale);
            }
            if (l.compare(0, 4, L"XB1:") == 0) {
                size_t eq = l.find(L'=', 4);
                if (eq != std::wstring::npos) {
                    std::wstring cls = l.substr(4, eq - 4);
                    std::wstring val = l.substr(eq + 1);
                    size_t pipe = val.find(L'|');
                    if (pipe != std::wstring::npos)
                        g_xb1Map[cls] = { val.substr(0, pipe), val.substr(pipe + 1) };
                }
            }
            if (l.compare(0, 4, L"Key:") == 0) {
                size_t eq = l.find(L'=', 4);
                if (eq != std::wstring::npos) {
                    std::wstring act = l.substr(4, eq - 4);
                    int val = _wtoi(l.substr(eq + 1).c_str());
                    if (val >= -1 && val <= 7) {
                        if (act == L"grab")    g_kmGrab = val;
                        if (act == L"time")    g_kmTime = val;
                        if (act == L"slider")  g_kmSlider = val;
                        if (act == L"opacity") g_kmOpacity = val;
                        if (act == L"clear")   g_kmClear = val;
                        if (act == L"uvgrab")  g_kmUVGrab = val;
                    }
                }
            }
            if (l.compare(0, 2, L"PS") == 0) PowerShader::ReadConfigLine(l);
        }
        else if (sec == SEC_PARAMS) {
            if (len < 3 || line[1] != L':') continue;
            std::wstring val(line + 2);
            switch (line[0]) {
            case L'C': g_collapsed.insert(val); break;
            case L'F': if (!val.empty() && val[0] != L':') g_favorites.insert(val); break;
            case L'H': g_hidden.insert(val); break;
            case L'Q': { size_t p = val.find(L'|'); if (p != std::wstring::npos) AddPowerParamsQuickModifier(val.substr(0,p), val.substr(p+1)); break; }
            }
        }
        else if (sec == SEC_PINS) {
            PowerShader::ReadPinsLine(l);
        }
        else if (sec == SEC_BRICKS) {
            PowerShader::ReadBricksLine(l);
        }
    }
    fclose(f);
    NormalizeKeymap();
    UpdateTheme(g_lightTheme);
    PowerShader::ReloadTheme(g_lightTheme);
    ModStack::ReloadTheme(g_lightTheme);
}

// ── Material Editor detection ────────────────────────────────────
static bool IsMaterialEditorFocused() {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    // Check window title for material editor keywords
    TCHAR title[256] = {};
    GetWindowText(fg, title, 256);
    if (_tcsstr(title, _T("Material Editor"))) return true;
    if (_tcsstr(title, _T("Slate Material"))) return true;
    if (_tcsstr(title, _T("Material/Map Browser"))) return true;
    // Also check parent
    HWND parent = GetParent(fg);
    if (parent) {
        GetWindowText(parent, title, 256);
        if (_tcsstr(title, _T("Material Editor"))) return true;
        if (_tcsstr(title, _T("Slate Material"))) return true;
    }
    return false;
}

static const UINT WM_PP_SHADER   = WM_USER + 104;
static const UINT WM_FS_ORBIT_EVAL = WM_USER + 110;
static const UINT WM_PP_MODSTACK = WM_USER + 105;
static const UINT WM_PS_PREWARM  = WM_USER + 111;
static const UINT WM_FS_RETUNE_SETTLE = WM_USER + 112;
static const UINT WM_FS_WHEEL_STEP    = WM_USER + 113;

// Builds the PowerShader list once Max is live, so the first Tab opens as
// fast as later ones. Posted so the build runs after the startup broadcast.
static void StartupNotifyCB(void*, NotifyInfo*) {
    UnRegisterNotification(StartupNotifyCB, nullptr, NOTIFY_SYSTEM_STARTUP);
    if (g_panel) PostMessage(g_panel, WM_PS_PREWARM, 0, 0);
}

// ── Forward declarations ────────────────────────────────────────
static void TogglePanel();
static void ClosePanel();
static void KillActiveEdit(bool apply);
static void SpawnEditAt(int paramIdx);
static int  FindParamAtY(int clickY);
static LRESULT CALLBACK ModSearchEditProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
static void RefreshPB1ValueCache();
static bool HandleModifierWheel(const MOUSEHOOKSTRUCTEX* ms);
static std::wstring g_retuneGroupShown;  // the panel's operation group, or empty

// ── Mouse hook — Mouse5=panel, Mouse4=pin ───────────────────────
// Uses WH_MOUSE (thread-level) instead of WH_MOUSE_LL (system-wide)
// to avoid blocking the system input pipeline when Max is busy.
enum DragMode { DRAG_NONE, DRAG_TIME, DRAG_OPACITY, DRAG_UVGRAB };
static DragMode s_dragMode = DRAG_NONE;
static int   s_lastMouseX  = 0;
static int   s_lastMouseY  = 0;
static float s_dragFloat   = 0;
static bool  s_xb1Dragging = false;
static bool  s_xb1Changed  = false;
static bool  s_xb1BoolToggledV = false;
static bool  s_xb1BoolToggledH = false;
static bool  s_xb1OwnHold = false;
static bool  s_opacityChanged = false;
static bool  s_opacityOwnHold = false;
static bool  s_uvOwnHold = false;

// Another CloneTools tool that owns the viewport's input while it runs (Light Salvo, while it
// edits a light) says so with a property on 3ds Max's main window. flowstate's input controls
// stand down meanwhile: the side buttons in every combo, modifier + wheel tuning, and Tab. A drag
// of ours already running is not cut off: its release still ends it.
static const wchar_t kToolActiveProp[] = L"CloneTools.ToolActive";
static bool OtherToolActive() {
    Interface* ip = GetCOREInterface();
    HWND maxWnd = ip ? ip->GetMAXHWnd() : nullptr;
    return maxWnd && GetPropW(maxWnd, kToolActiveProp) != nullptr;
}

static LRESULT CALLBACK MouseHookProc(int nCode, WPARAM wp, LPARAM lp) {
    if (nCode < 0 || g_panelStackEditing) return CallNextHookEx(g_mouseHook, nCode, wp, lp);

    // Master opt-out: never consume or act on Mouse4 or Mouse5.
    // The mouse hook remains installed for panel outside-click handling.
    if (!g_enableSideKeys && (wp == WM_XBUTTONDOWN || wp == WM_XBUTTONUP))
        return CallNextHookEx(g_mouseHook, nCode, wp, lp);

    // Another tool owns the input (OtherToolActive): side buttons and the wheel pass on untouched,
    // unless a drag of ours is running.
    if ((wp == WM_XBUTTONDOWN || wp == WM_XBUTTONUP || wp == WM_XBUTTONDBLCLK || wp == WM_MOUSEWHEEL) &&
        !s_xb1Dragging && s_dragMode == DRAG_NONE && g_screenGrabState == SCREEN_GRAB_NONE && OtherToolActive())
        return CallNextHookEx(g_mouseHook, nCode, wp, lp);

    MOUSEHOOKSTRUCT* ms = (MOUSEHOOKSTRUCT*)lp;

    // Ctrl, Shift or Alt + wheel over a viewport steps the open caddy, or
    // retunes the Editable Poly operation that was just applied.
    if (wp == WM_MOUSEWHEEL && nCode == HC_ACTION &&
        HandleModifierWheel(reinterpret_cast<const MOUSEHOOKSTRUCTEX*>(lp)))
        return 1;

    // Click outside panel = instant close
    if (g_open && g_retuneGroupShown.empty() && !g_scaleMenuOpen &&
        (wp == WM_LBUTTONDOWN || wp == WM_RBUTTONDOWN || wp == WM_MBUTTONDOWN)) {
        if (ms->hwnd != g_panel && !IsChild(g_panel, ms->hwnd) &&
            ms->hwnd != g_btnLeft && ms->hwnd != g_btnRight &&
            ms->hwnd != g_favWnd && !IsChild(g_favWnd, ms->hwnd)) {
            PostMessage(g_panel, WM_USER + 101, 0, 0);
        }
    }

    // ── Mouse4 hold-drag tools ────────────────────────────────
    auto finishXB1Drag = [&]() {
        s_xb1Dragging = false;
        if (s_xb1OwnHold && theHold.Holding()) {
            if (s_xb1Changed) theHold.Accept(_T("Mouse4 Drag"));
            else theHold.Cancel();
        }
        s_xb1OwnHold = false;
        s_xb1Changed = false;
        s_xb1BoolToggledV = false;
        s_xb1BoolToggledH = false;
        QueuePanelRefresh(PANEL_REFRESH_VALUES);
        HideDragTip();
    };

    auto finishUVGrab = [&]() {
        if (s_dragMode != DRAG_UVGRAB) return;
        s_dragMode = DRAG_NONE;
        // Record before/after UVs so Undo rolls back the whole drag.
        bool changed = false;
        if (!s_uv.uvVerts.empty() && (s_uv.polyObj || s_uv.triObj)) {
            UVIslandRestore* r = new UVIslandRestore;
            r->obj     = s_uv.isPoly ? (Object*)s_uv.polyObj : (Object*)s_uv.triObj;
            r->node    = s_uv.node;
            r->isPoly  = s_uv.isPoly;
            r->mn      = s_uv.isPoly ? &s_uv.polyObj->GetMesh() : nullptr;
            r->mesh    = s_uv.isPoly ? nullptr : &s_uv.triObj->GetMesh();
            r->channel = s_uv.mapChannel;
            r->uvVerts = s_uv.uvVerts;
            r->beforeUVs = s_uv.origUVs;
            r->afterUVs.reserve(s_uv.uvVerts.size());
            if (s_uv.isPoly) {
                MNMap* mp = s_uv.polyObj->GetMesh().M(s_uv.mapChannel);
                if (mp) for (int vi : s_uv.uvVerts) {
                    if (vi < 0 || vi >= mp->numv) break;
                    r->afterUVs.push_back(mp->v[vi]);
                }
            } else {
                Mesh& mesh = s_uv.triObj->GetMesh();
                UVVert* mv = mesh.mapVerts(s_uv.mapChannel);
                int count = mesh.getNumMapVerts(s_uv.mapChannel);
                if (mv) for (int vi : s_uv.uvVerts) {
                    if (vi < 0 || vi >= count) break;
                    r->afterUVs.push_back(mv[vi]);
                }
            }
            if (r->afterUVs.size() == r->beforeUVs.size()) {
                for (size_t i = 0; i < r->afterUVs.size(); ++i) {
                    const UVVert& a = r->afterUVs[i];
                    const UVVert& b = r->beforeUVs[i];
                    if (a.x != b.x || a.y != b.y || a.z != b.z) {
                        changed = true;
                        break;
                    }
                }
            }
            if (changed && theHold.Holding()) {
                theHold.Put(r);
            } else {
                delete r;
            }
        }
        if (s_uvOwnHold && theHold.Holding()) {
            if (changed) theHold.Accept(_T("UV Grab"));
            else theHold.Cancel();
        }
        s_uvOwnHold = false;
        ResetUVDrag();
    };

    auto finishSimpleDrag = [&]() {
        if (s_dragMode == DRAG_OPACITY && s_opacityOwnHold && theHold.Holding()) {
            if (s_opacityChanged) theHold.Accept(_T("Opacity Slider"));
            else theHold.Cancel();
        }
        s_opacityChanged = false;
        s_opacityOwnHold = false;
        s_dragMode = DRAG_NONE;
    };

    if (s_xb1Dragging && wp == WM_MOUSEMOVE && !(GetAsyncKeyState(VK_XBUTTON1) & 0x8000)) {
        finishXB1Drag();
        return 1;
    }

    if ((s_dragMode != DRAG_NONE || g_screenGrabState != SCREEN_GRAB_NONE) &&
        wp == WM_MOUSEMOVE && !(GetAsyncKeyState(VK_XBUTTON1) & 0x8000)) {
        if (g_screenGrabState != SCREEN_GRAB_NONE) EndScreenGrab(true);
        else if (s_dragMode == DRAG_UVGRAB) finishUVGrab();
        else finishSimpleDrag();
        return 1;
    }

    // Mouse4 assigned param drag — uses cached data, works with panel closed
    if (s_xb1Dragging && wp == WM_MOUSEMOVE && (g_xb1V.Active() || g_xb1H.Active())) {
        MOUSEHOOKSTRUCT* ms2 = (MOUSEHOOKSTRUCT*)lp;
        int dy = ClampDragDelta(s_lastMouseY - ms2->pt.y);  // up = positive
        int dx = ClampDragDelta(ms2->pt.x - s_lastMouseX);  // right = positive
        s_lastMouseX = ms2->pt.x;
        s_lastMouseY = ms2->pt.y;

        Interface* ip = GetCOREInterface();
        TimeValue t = ip ? ip->GetTime() : 0;
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        bool alt   = (GetKeyState(VK_MENU) & 0x8000) != 0;
        bool changed = false;

        auto adjustSlot = [&](XB1Slot& slot, int delta, bool& boolToggled) {
            if (!slot.Active() || delta == 0) return;
            float step = (float)delta;

            if (slot.pb) {
                // PB2 — resolve and adjust on ALL selected nodes
                int selCount = ip ? ip->GetSelNodeCount() : 0;
                PB2VisitSet visited;
                for (int ni = 0; ni < selCount; ni++) {
                    INode* nd = ip->GetSelNode(ni);
                    if (!nd) continue;
                    IParamBlock2* pb = nullptr; ParamID pid = 0; ParamType2 pt = (ParamType2)0;
                    if (!FindParam(nd, slot.key, pb, pid, pt) || !visited.First(pb, pid)) continue;
                    if (!IsWritableParam(pb, pid)) continue;
                    if (IsFloat(pt)) {
                        float cur = pb->GetFloat(pid, t);
                        float a = cur<0?-cur:cur;
                        // Proportional: ~1% of value per pixel, min 0.001
                        float sc = a > 0.001f ? a * 0.01f : 0.001f;
                        if (shift) sc *= 10.0f; if (alt) sc *= 0.1f;
                        changed |= SetPB2FloatSafe(pb, pid, pt, t, cur + step * sc);
                    } else if (pt == TYPE_BOOL && !boolToggled) {
                        changed |= TogglePB2BoolSafe(pb, pid, t);
                    } else if (IsInt(pt)) {
                        // Ints: 1 per 3 pixels
                        int cur = pb->GetInt(pid, t);
                        int s = delta / 3;
                        if (s == 0) s = delta > 0 ? 1 : -1;
                        if (shift) s *= 10;
                        changed |= SetPB2IntSafe(pb, pid, pt, t, cur + s);
                    }
                }
                if (slot.type == TYPE_BOOL) boolToggled = true;
            } else if (slot.spIdx >= 0) {
                float a = g_splineVals[slot.spIdx]<0?-g_splineVals[slot.spIdx]:g_splineVals[slot.spIdx];
                float sc = a > 0.001f ? a * 0.01f : 0.001f;
                if (shift) sc *= 10.0f; if (alt) sc *= 0.1f;
                g_splineVals[slot.spIdx] += step * sc;
                slot.displayVal = g_splineVals[slot.spIdx];
                changed = true;
            } else {
                // PB1 — loop all selected objects via MaxScript
                int ordinal = 0;
                const std::wstring key = DecodeFieldKey(slot.key, ordinal);
                size_t sep = key.find(L':');
                if (sep != std::wstring::npos) {
                    std::wstring prop = key.substr(sep + 1);
                    std::wstring objPath = MsPerSelectedPath(slot.msPath);
                    std::wstring script;
                    float displayDelta = 0.0f;
                    if (slot.type == (ParamType2)TYPE_BOOL) {
                        if (!boolToggled) {
                            script = L"for obj in " + MsUniqueSelectedNodes(slot.msPath) +
                                L" do try(local o=" + objPath +
                                L";setProperty o #" + prop + L" (not (getProperty o #" + prop + L")))catch()";
                            boolToggled = true;
                            displayDelta = slot.displayVal != 0.0f ? -1.0f : 1.0f;
                        }
                    } else if (IsFloat(slot.type)) {
                        script = L"for obj in " + MsUniqueSelectedNodes(slot.msPath) +
                            L" do try(local o=" + objPath +
                            L";local v=getProperty o #" + prop +
                            L";setProperty o #" + prop + L" (v+" + std::to_wstring(step) +
                            L"*" + MsPB1DragScale(shift, alt) + L"))catch()";
                        float a = slot.displayVal < 0 ? -slot.displayVal : slot.displayVal;
                        float scale = a > 0.001f ? a * 0.01f : 0.001f;
                        if (shift) scale *= 10.0f;
                        if (alt) scale *= 0.1f;
                        displayDelta = step * scale;
                    } else if (IsInt(slot.type)) {
                        int intStep = delta / 3;
                        if (intStep == 0) intStep = delta > 0 ? 1 : -1;
                        if (shift) intStep *= 10;
                        script = L"for obj in " + MsUniqueSelectedNodes(slot.msPath) +
                            L" do try(local o=" + objPath +
                            L";local v=getProperty o #" + prop +
                            L";setProperty o #" + prop + L" (v+" + std::to_wstring(intStep) + L"))catch()";
                        displayDelta = (float)intStep;
                    }
                    if (!script.empty() && ExecuteMAXScriptScript(
                            script.c_str(), MAXScript::ScriptSource::Dynamic)) {
                        slot.displayVal += displayDelta;
                        changed = true;
                    }
                }
            }
        };

        adjustSlot(g_xb1V, dy, s_xb1BoolToggledV);
        adjustSlot(g_xb1H, dx, s_xb1BoolToggledH);
        s_xb1Changed |= changed;

        if (changed && ip) {
            for (int ni = 0; ni < ip->GetSelNodeCount(); ni++) {
                INode* nd = ip->GetSelNode(ni);
                if (nd) nd->NotifyDependents(FOREVER, PART_ALL, REFMSG_CHANGE);
            }
            ip->RedrawViews(t);

            // Cursor tooltip with live values
            std::wstring tip;
            if (g_xb1V.Active()) tip += g_xb1V.label + L": " + ReadSlotValue(g_xb1V);
            if (g_xb1V.Active() && g_xb1H.Active()) tip += L"  ";
            if (g_xb1H.Active()) tip += g_xb1H.label + L": " + ReadSlotValue(g_xb1H);
            ShowDragTip(ms2->pt, tip);
        }
        return 1;
    }
    if (s_xb1Dragging && wp == WM_XBUTTONUP) {
        finishXB1Drag();
        return 1;
    }

    if ((s_dragMode != DRAG_NONE || g_screenGrabState == SCREEN_GRAB_ACTIVE) && wp == WM_MOUSEMOVE) {
        MOUSEHOOKSTRUCT* ms2 = (MOUSEHOOKSTRUCT*)lp;
        int dx = ms2->pt.x - s_lastMouseX;
        int dy = ms2->pt.y - s_lastMouseY;
        s_lastMouseX = ms2->pt.x;
        s_lastMouseY = ms2->pt.y;

        Interface* ip = GetCOREInterface();

        if (g_screenGrabState == SCREEN_GRAB_ACTIVE) {
            if (!g_screenGrabViewHwnd || !IsWindow(g_screenGrabViewHwnd)) {
                EndScreenGrab(false);
                return 1;
            }
            if ((dx != 0 || dy != 0) && !ApplyScreenGrabDelta(ms2->pt)) {
                EndScreenGrab(false);
            }
        }
        else if (s_dragMode == DRAG_TIME && ip && dx != 0) {
            float speed = 1.0f;
            if (GetKeyState(VK_MENU) & 0x8000) speed = 0.2f;
            s_dragFloat += (float)dx / 10.0f * speed;
            Interval range = ip->GetAnimRange();
            float minF = (float)range.Start() / GetTicksPerFrame();
            float maxF = (float)range.End() / GetTicksPerFrame();
            if (s_dragFloat < minF) s_dragFloat = minF;
            if (s_dragFloat > maxF) s_dragFloat = maxF;
            ip->SetTime((TimeValue)(s_dragFloat * GetTicksPerFrame()), TRUE);
        }
        else if (s_dragMode == DRAG_OPACITY && ip && ip->GetSelNodeCount() > 0 && dx != 0) {
            s_dragFloat += (float)dx * 0.005f;
            if (s_dragFloat < 0.0f) s_dragFloat = 0.0f;
            if (s_dragFloat > 1.0f) s_dragFloat = 1.0f;
            for (int i = 0; i < ip->GetSelNodeCount(); i++) {
                INode* nd = ip->GetSelNode(i);
                if (nd) nd->SetVisibility(ip->GetTime(), s_dragFloat);
            }
            s_opacityChanged = true;
            ip->RedrawViews(ip->GetTime());
        }
        else if (s_dragMode == DRAG_UVGRAB) {
            int totalDx = ms2->pt.x - s_uv.startPt.x;
            int totalDy = ms2->pt.y - s_uv.startPt.y;
            bool ctrlNow  = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            bool shiftNow = (GetKeyState(VK_SHIFT)   & 0x8000) != 0;
            ApplyUVDrag(totalDx, totalDy, ctrlNow, shiftNow);
        }
        return 1;
    }

    if (wp == WM_XBUTTONDOWN || wp == WM_XBUTTONUP) {
        WORD xbutton = HIWORD(reinterpret_cast<MOUSEHOOKSTRUCTEX*>(lp)->mouseData);

        // Mouse4 combos — configurable via g_km* keymap globals
        // Combo indices: 0=bare, 1=Shift, 2=Ctrl, 3=Ctrl+Shift, 4=Ctrl+Alt+Shift,
        //                5=Alt, 6=Alt+Shift, 7=Ctrl+Alt
        if (xbutton == XBUTTON1) {
            if (wp == WM_XBUTTONDOWN) {
                bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                bool ctrl  = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                bool alt   = (GetKeyState(VK_MENU) & 0x8000) != 0;
                Interface* ip = GetCOREInterface();

                // Resolve modifier combo index
                int combo;
                if (ctrl && alt && shift)          combo = 4;
                else if (ctrl && alt && !shift)    combo = 7;
                else if (ctrl && shift && !alt)    combo = 3;
                else if (alt && shift && !ctrl)    combo = 6;
                else if (ctrl && !shift && !alt)   combo = 2;
                else if (alt && !ctrl && !shift)   combo = 5;
                else if (shift && !ctrl && !alt)   combo = 1;
                else                               combo = 0;

                // Clear all slider assignments
                if (combo == g_kmClear) {
                    SyncXB1ToSelection();
                    if (g_xb1V.Active() || g_xb1H.Active()) {
                        g_xb1V.Clear(); g_xb1H.Clear();
                        SaveXB1Assignment();
                        ShowOSD(L"Sliders cleared");
                    }
                    return 1;
                }

                // Time slider
                if (combo == g_kmTime && ip) {
                    s_dragMode = DRAG_TIME;
                    s_lastMouseX = ((MOUSEHOOKSTRUCT*)lp)->pt.x;
                    s_dragFloat = (float)ip->GetTime() / GetTicksPerFrame();
                    return 1;
                }

                // Opacity slider
                if (combo == g_kmOpacity && ip && ip->GetSelNodeCount() > 0) {
                    s_dragMode = DRAG_OPACITY;
                    s_lastMouseX = ((MOUSEHOOKSTRUCT*)lp)->pt.x;
                    s_dragFloat = ip->GetSelNode(0)->GetVisibility(ip->GetTime());
                    if (s_dragFloat < 0) s_dragFloat = 1.0f;
                    s_opacityChanged = false;
                    s_opacityOwnHold = !theHold.Holding();
                    if (s_opacityOwnHold) theHold.Begin();
                    return 1;
                }

                // Param slider drag (fav sliders)
                if (combo == g_kmSlider) {
                    // Dynamic assignment — check if cursor is over a favorite edit
                    if (g_open && g_favWnd && IsWindowVisible(g_favWnd)) {
                        POINT cp = ((MOUSEHOOKSTRUCT*)lp)->pt;
                        for (int fi = 0; fi < (int)g_favEdits.size(); fi++) {
                            if (!g_favEdits[fi].hwnd) continue;
                            RECT fr; GetWindowRect(g_favEdits[fi].hwnd, &fr);
                            fr.top -= kFavLabelH;
                            if (PtInRect(&fr, cp)) {
                                const std::wstring fkey = FieldKey(g_favEdits[fi]);
                                const std::wstring& flbl = g_favEdits[fi].label;
                                SyncXB1ToSelection();
                                if (g_xb1V.key == fkey) {
                                    g_xb1V.Clear();
                                    ShowOSD(L"\u2195 OFF" + (g_xb1H.Active() ? (L"  \u2194 " + g_xb1H.label) : L""));
                                } else if (g_xb1H.key == fkey) {
                                    g_xb1H.Clear();
                                    ShowOSD((g_xb1V.Active() ? (L"\u2195 " + g_xb1V.label + L"  ") : L"") + L"\u2194 OFF");
                                } else if (!g_xb1V.Active()) {
                                    g_xb1V.key = fkey; g_xb1V.label = flbl;
                                    ShowOSD(L"\u2195 " + flbl + (g_xb1H.Active() ? (L"  \u2194 " + g_xb1H.label) : L""));
                                } else if (!g_xb1H.Active()) {
                                    g_xb1H.key = fkey; g_xb1H.label = flbl;
                                    ShowOSD(L"\u2195 " + g_xb1V.label + L"  \u2194 " + flbl);
                                } else {
                                    g_xb1H.key = fkey; g_xb1H.label = flbl;
                                    ShowOSD(L"\u2195 " + g_xb1V.label + L"  \u2194 " + flbl);
                                }
                                SaveXB1Assignment();
                                return 1;
                            }
                        }
                    }
                    // Drag with existing assignment
                    SyncXB1ToSelection();
                    if (g_xb1V.Active() || g_xb1H.Active()) {
                        auto resolveSlot = [](XB1Slot& slot) {
                            if (!slot.Active()) return;
                            slot.pb = nullptr; slot.spIdx = -1;
                            slot.msPath.clear(); slot.type = (ParamType2)TYPE_FLOAT;
                            for (auto& ge : g_edits) {
                                if (FieldKey(ge) == slot.key) {
                                    slot.pb = ge.pb; slot.pid = ge.id;
                                    slot.type = ge.type; slot.msPath = ge.msPath;
                                    if (!ge.pb && (int)ge.id >= kSpSentinel && (int)ge.id < kSpSentinel + kSpCount)
                                        slot.spIdx = (int)ge.id - kSpSentinel;
                                    return;
                                }
                            }
                            Interface* ip2 = GetCOREInterface();
                            if (!ip2 || ip2->GetSelNodeCount() == 0) { slot.Clear(); return; }
                            INode* nd = ip2->GetSelNode(0);
                            IParamBlock2* pb = nullptr; ParamID pid = 0; ParamType2 pt = (ParamType2)0;
                            if (FindParam(nd, slot.key, pb, pid, pt)) {
                                slot.pb = pb; slot.pid = pid; slot.type = pt;
                            } else {
                                int ordinal = 0;
                                const std::wstring key = DecodeFieldKey(slot.key, ordinal);
                                size_t sep = key.find(L':');
                                if (sep == std::wstring::npos) { slot.Clear(); return; }
                                std::wstring cls = key.substr(0, sep);
                                Object* walk = nd->GetObjectRef();
                                int stackOffset = 0;
                                while (walk && walk->SuperClassID() == GEN_DERIVOB_CLASS_ID) {
                                    IDerivedObject* dv = static_cast<IDerivedObject*>(walk);
                                    for (int mi = 0; mi < dv->NumModifiers(); mi++) {
                                        Modifier* mod = dv->GetModifier(mi);
                                        if (!mod) continue;
                                        MSTR mcn; mod->GetClassName(mcn, false);
                                        if (mcn.data() && _wcsicmp(mcn.data(), cls.c_str()) == 0) {
                                            if (ordinal-- > 0) continue;
                                            slot.msPath = L".modifiers[" + std::to_wstring(stackOffset + mi + 1) + L"]";
                                            return;
                                        }
                                    }
                                    stackOffset += dv->NumModifiers();
                                    walk = dv->GetObjRef();
                                }
                                MSTR baseClass;
                                if (walk) walk->GetClassName(baseClass, false);
                                if (!walk || !baseClass.data() || cls != baseClass.data() || ordinal != 0) {
                                    slot.Clear(); return;
                                }
                                slot.msPath = L".baseObject";
                            }
                        };
                        resolveSlot(g_xb1V);
                        resolveSlot(g_xb1H);
                        auto initDisplayVal = [](XB1Slot& slot) {
                            if (!slot.Active()) return;
                            if (slot.pb) {
                                Interface* ip3 = GetCOREInterface();
                                TimeValue t3 = ip3 ? ip3->GetTime() : 0;
                                slot.displayVal = IsFloat(slot.type) ? slot.pb->GetFloat(slot.pid, t3) : (float)slot.pb->GetInt(slot.pid, t3);
                            } else if (slot.spIdx >= 0) {
                                slot.displayVal = g_splineVals[slot.spIdx];
                            } else {
                                int ordinal = 0;
                                const std::wstring key = DecodeFieldKey(slot.key, ordinal);
                                size_t sep = key.find(L':');
                                if (sep != std::wstring::npos) {
                                    std::wstring prop = key.substr(sep + 1);
                                    std::wstring path = MsFirstSelectedPath(slot.msPath);
                                    std::wstring s = L"try((getProperty " + path + L" #" + prop + L") as string)catch(\"0\")";
                                    FPValue r; ExecuteMAXScriptScript(s.c_str(), MAXScript::ScriptSource::Dynamic, TRUE, &r);
                                    if (r.type == TYPE_STRING && r.s) {
                                        if (slot.type == (ParamType2)TYPE_BOOL)
                                            slot.displayVal = (_wcsicmp(r.s, L"true") == 0 ||
                                                _wcsicmp(r.s, L"on") == 0 || wcscmp(r.s, L"1") == 0) ? 1.0f : 0.0f;
                                        else
                                            slot.displayVal = (float)_wtof(r.s);
                                    }
                                }
                            }
                        };
                        initDisplayVal(g_xb1V);
                        initDisplayVal(g_xb1H);
                        if (g_xb1V.Active() || g_xb1H.Active()) {
                            HideOSD();
                            s_lastMouseX = ((MOUSEHOOKSTRUCT*)lp)->pt.x;
                            s_lastMouseY = ((MOUSEHOOKSTRUCT*)lp)->pt.y;
                            s_xb1Dragging = true;
                            s_xb1Changed = false;
                            s_xb1BoolToggledV = false;
                            s_xb1BoolToggledH = false;
                            s_xb1OwnHold = !theHold.Holding();
                            if (s_xb1OwnHold) theHold.Begin();
                            return 1;
                        }
                    }
                    return 0;
                } // end param slider

                // Screen space grab
                if (combo == g_kmGrab && ip && ip->GetSelNodeCount() > 0) {
                    POINT screenPt = ((MOUSEHOOKSTRUCT*)lp)->pt;
                    HWND viewHwnd = nullptr;
                    if (!TryGetViewportFromScreenPoint(screenPt, viewHwnd, nullptr))
                        return 0;

                    g_screenGrabPendingStartPt = screenPt;
                    g_screenGrabLastScreenPt = screenPt;
                    g_screenGrabState = SCREEN_GRAB_PENDING;
                    s_lastMouseX = screenPt.x;
                    s_lastMouseY = screenPt.y;
                    PostMessage(g_panel, WM_PP_GRAB_START, 0, 0);
                    return 1;
                }

                // UV island grab
                if (combo == g_kmUVGrab && ip && ip->GetSelNodeCount() > 0) {
                    // UV undo uses a plugin RestoreObj. Never attach it to an
                    // unrelated transaction that could outlive this plugin.
                    if (theHold.Holding()) {
                        ShowOSD(L"UV grab: finish the current operation first");
                        return 1;
                    }
                    POINT screenPt = ((MOUSEHOOKSTRUCT*)lp)->pt;
                    HWND viewHwnd = nullptr;
                    if (!TryGetViewportFromScreenPoint(screenPt, viewHwnd, nullptr))
                        return 0;

                    INode* node = ip->GetSelNode(0);
                    if (!BeginUVGrab(node, viewHwnd, screenPt)) {
                        ShowOSD(L"UV grab: no island under cursor");
                        return 1;
                    }
                    s_dragMode = DRAG_UVGRAB;
                    s_lastMouseX = screenPt.x;
                    s_lastMouseY = screenPt.y;
                    s_uvOwnHold = !theHold.Holding();
                    if (s_uvOwnHold) theHold.Begin();
                    ShowOSD(L"UV grab");
                    return 1;
                }

                return 0;
            }
            if (wp == WM_XBUTTONUP) {
                if (g_screenGrabState == SCREEN_GRAB_PENDING || g_screenGrabState == SCREEN_GRAB_ACTIVE) {
                    EndScreenGrab(true);
                    return 1;
                }
                if (s_dragMode == DRAG_UVGRAB) {
                    finishUVGrab();
                    return 1;
                }
                if (s_dragMode != DRAG_NONE) {
                    finishSimpleDrag();
                    return 1;
                }
            }
        }

        if (xbutton == XBUTTON2 && wp == WM_XBUTTONDOWN) {
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            bool ctrl  = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            bool alt   = (GetKeyState(VK_MENU) & 0x8000) != 0;
            bool matEd = IsMaterialEditorFocused();
            if (ctrl && !shift && !alt) {
                CycleAutoOrbitMode();
                return 1;
            } else if (alt && shift && !ctrl) {
                // Alt+Shift+Mouse5 -> swap V/H slider assignments
                SyncXB1ToSelection();
                if (g_xb1V.Active() || g_xb1H.Active()) {
                    std::swap(g_xb1V, g_xb1H);
                    SaveXB1Assignment();
                    ShowOSD(L"\u2195 " + (g_xb1V.Active() ? g_xb1V.label : L"OFF") +
                            L"  \u2194 " + (g_xb1H.Active() ? g_xb1H.label : L"OFF"));
                }
                return 1;
            } else if (shift || matEd) {
                if (g_enablePowerShader) {
                    PostMessage(g_panel, WM_PP_SHADER, 0, 0);
                    return 1;
                }
            } else if (g_enablePowerParams) {
                PostMessage(g_panel, WM_PP_TOGGLE, 0, 0);
                return 1;
            }
        }
    }

    return CallNextHookEx(g_mouseHook, nCode, wp, lp);
}

static void RestoreActiveUVDrag() {
    if (s_uv.uvVerts.empty() || s_uv.origUVs.size() != s_uv.uvVerts.size()) return;
    UVIslandRestore restore;
    restore.obj = s_uv.isPoly ? static_cast<Object*>(s_uv.polyObj)
                              : static_cast<Object*>(s_uv.triObj);
    restore.node = s_uv.node;
    restore.isPoly = s_uv.isPoly;
    restore.mn = s_uv.isPoly && s_uv.polyObj ? &s_uv.polyObj->GetMesh() : nullptr;
    restore.mesh = !s_uv.isPoly && s_uv.triObj ? &s_uv.triObj->GetMesh() : nullptr;
    restore.channel = s_uv.mapChannel;
    restore.uvVerts = s_uv.uvVerts;
    restore.Apply(s_uv.origUVs);
}

static void CancelHookDrags() {
    if (g_screenGrabState != SCREEN_GRAB_NONE)
        EndScreenGrab(false);

    if (s_xb1Dragging) {
        s_xb1Dragging = false;
        if (s_xb1OwnHold && theHold.Holding()) theHold.Cancel();
    }
    s_xb1OwnHold = false;
    s_xb1Changed = false;
    s_xb1BoolToggledV = false;
    s_xb1BoolToggledH = false;

    if (s_dragMode == DRAG_UVGRAB) {
        RestoreActiveUVDrag();
        if (s_uvOwnHold && theHold.Holding()) theHold.Cancel();
        ResetUVDrag();
    } else if (s_dragMode == DRAG_OPACITY) {
        if (s_opacityOwnHold && theHold.Holding()) theHold.Cancel();
    }
    s_uvOwnHold = false;
    s_opacityOwnHold = false;
    s_opacityChanged = false;
    s_dragMode = DRAG_NONE;
    HideDragTip();
}

// ── Keyboard hook — Tab toggles PowerShader from SME or the palette ──
static LRESULT CALLBACK KbHookProc(int nCode, WPARAM wp, LPARAM lp) {
    if (nCode >= 0 && g_enablePowerShader && g_tabShader && g_panel &&
        wp == VK_TAB && !(lp & (1u << 31))) {
        // Key-down only (bit 31 = 0), ignore repeats (bit 30).
        // The palette answers Tab too, so the same key that opened it also
        // closes it once it has focus — nothing else in Max can see the key
        // while the palette is up.
        if (!(lp & (1u << 30)) && !OtherToolActive() &&
            (IsMaterialEditorFocused() || PowerShader::OwnsFocus())) {
            PostMessage(g_panel, WM_PP_SHADER, 0, 0);
            return 1; // eat the Tab
        }
    }
    if (nCode >= 0 && g_autoOrbitMode != AUTO_ORBIT_OFF && (lp & (1u << 31)) && g_panel) {
        // Key-up: defer eval so a hotkey-driven panel/level switch can complete
        // first. Skip while typing into our own value/favorite edit fields —
        // those keystrokes can't change orbit state, and the timer + selection
        // notifications already cover real scene changes.
        HWND focus = GetFocus();
        HWND root  = focus ? GetAncestor(focus, GA_ROOT) : nullptr;
        if (root != g_panel && root != g_favWnd)
            PostMessage(g_panel, WM_FS_ORBIT_EVAL, 0, 0);
    }
    return CallNextHookEx(g_kbHook, nCode, wp, lp);
}

// ── Param helpers ───────────────────────────────────────────────
static bool IsFloat(ParamType2 t) { return t==TYPE_FLOAT||t==TYPE_ANGLE||t==TYPE_PCNT_FRAC||t==TYPE_WORLD||t==TYPE_COLOR_CHANNEL; }
static bool IsInt(ParamType2 t)   { return t==TYPE_INT||t==TYPE_TIMEVALUE||t==TYPE_RADIOBTN_INDEX||t==TYPE_INDEX; }

// Angles are stored in radians and percentages as fractions; the panel shows and takes them
// as 3ds Max's own spinners do, in degrees and percent. Shown value = stored value * scale.
// Operation rows convert for themselves.
static float DisplayScale(const EditField& ef) {
    if (!ef.pb || ef.retune || !IsFloat(ef.type)) return 1.0f;
    const ParamDef& d = ef.pb->GetParamDef(ef.id);
    const int dim = d.dim ? (int)d.dim->DimensionType() : -1;
    if (dim == DIM_ANGLE || (dim < 0 && d.type == TYPE_ANGLE)) return RadToDeg(1.0f);
    if (dim == DIM_PERCENT || (dim < 0 && d.type == TYPE_PCNT_FRAC)) return 100.0f;
    if (dim == DIM_COLOR255 || (dim < 0 && d.type == TYPE_COLOR_CHANNEL)) return 255.0f;
    return 1.0f;
}

static int ClampDragDelta(int delta) {
    const int kMaxParamDragDelta = 120;
    if (delta >  kMaxParamDragDelta) return  kMaxParamDragDelta;
    if (delta < -kMaxParamDragDelta) return -kMaxParamDragDelta;
    return delta;
}

static bool IsWritableParam(IParamBlock2* pb, ParamID pid) {
    if (!pb) return false;
    const ParamDef& d = pb->GetParamDef(pid);
    return (d.flags & (P_READ_ONLY | P_OBSOLETE)) == 0;
}

static float ClampPB2Float(IParamBlock2* pb, ParamID pid, ParamType2 type, float value) {
    if (!pb) return value;
    const ParamDef& d = pb->GetParamDef(pid);
    if ((d.flags & P_HAS_RANGE) && IsFloat(type)) {
        float lo = d.range_low.f;
        float hi = d.range_high.f;
        if (lo <= hi) {
            if (value < lo) value = lo;
            if (value > hi) value = hi;
        }
    }
    return value;
}

static int ClampPB2Int(IParamBlock2* pb, ParamID pid, ParamType2 type, int value) {
    if (!pb) return value;
    const ParamDef& d = pb->GetParamDef(pid);
    if (d.flags & P_HAS_RANGE) {
        int lo = (type == TYPE_TIMEVALUE) ? d.range_low.t : d.range_low.i;
        int hi = (type == TYPE_TIMEVALUE) ? d.range_high.t : d.range_high.i;
        if (lo <= hi) {
            if (value < lo) value = lo;
            if (value > hi) value = hi;
        }
    }
    return value;
}

static bool SetPB2FloatSafe(IParamBlock2* pb, ParamID pid, ParamType2 type, TimeValue t, float value) {
    if (!IsWritableParam(pb, pid)) return false;
    pb->SetValue(pid, t, ClampPB2Float(pb, pid, type, value));
    return true;
}

static bool SetPB2IntSafe(IParamBlock2* pb, ParamID pid, ParamType2 type, TimeValue t, int value) {
    if (!IsWritableParam(pb, pid)) return false;
    pb->SetValue(pid, t, ClampPB2Int(pb, pid, type, value));
    return true;
}

static bool SetPB2BoolSafe(IParamBlock2* pb, ParamID pid, TimeValue t, int value) {
    if (!IsWritableParam(pb, pid)) return false;
    pb->SetValue(pid, t, value ? 1 : 0);
    return true;
}

static bool TogglePB2BoolSafe(IParamBlock2* pb, ParamID pid, TimeValue t) {
    if (!IsWritableParam(pb, pid)) return false;
    pb->SetValue(pid, t, pb->GetInt(pid, t) ? 0 : 1);
    return true;
}

struct ParsedParamValue {
    float real = 0.0f;
    int integer = 0;
    std::wstring scriptLiteral;
};

// Validate the entire entry before opening an undo hold or touching a value.
// In particular, wcstof/_wtoi alone accept a numeric prefix or turn junk into 0.
static bool ParseParamText(const TCHAR* text, ParamType2 type, ParsedParamValue& value) {
    if (!text) return false;
    std::wstring input(text);
    const size_t first = input.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) return false;
    input = input.substr(first, input.find_last_not_of(L" \t\r\n") - first + 1);
    if (type == TYPE_BOOL) {
        if (_wcsicmp(input.c_str(), L"on") == 0 || _wcsicmp(input.c_str(), L"true") == 0 || input == L"1")
            value.integer = 1;
        else if (_wcsicmp(input.c_str(), L"off") == 0 || _wcsicmp(input.c_str(), L"false") == 0 || input == L"0")
            value.integer = 0;
        else return false;
        value.scriptLiteral = value.integer ? L"true" : L"false";
        return true;
    }

    wchar_t* end = nullptr;
    errno = 0;
    if (IsFloat(type)) {
        // Limit entries to decimal notation, including scientific notation.
        if (input.find_first_not_of(L"0123456789+-.eE") != std::wstring::npos) return false;
        const double parsed = wcstod(input.c_str(), &end);
        if (end == input.c_str() || *end || errno == ERANGE ||
            !_finite(parsed) || parsed < -FLT_MAX || parsed > FLT_MAX) return false;
        value.real = (float)parsed;
        if (parsed != 0.0 && value.real == 0.0f) return false;
        wchar_t literal[64];
        swprintf(literal, 64, L"%.9g", value.real);
        value.scriptLiteral = literal;
    } else if (IsInt(type)) {
        const long long parsed = wcstoll(input.c_str(), &end, 10);
        if (end == input.c_str() || *end || errno == ERANGE || parsed < INT_MIN || parsed > INT_MAX)
            return false;
        value.integer = (int)parsed;
        value.scriptLiteral = std::to_wstring(value.integer);
    } else return false;
    return true;
}

static bool SetPB2ParsedValue(IParamBlock2* pb, ParamID pid, ParamType2 type,
                              TimeValue t, const ParsedParamValue& value) {
    if (IsFloat(type)) return SetPB2FloatSafe(pb, pid, type, t, value.real);
    if (type == TYPE_BOOL) return SetPB2BoolSafe(pb, pid, t, value.integer);
    return IsInt(type) && SetPB2IntSafe(pb, pid, type, t, value.integer);
}

static int GetNextKeyOrdinal(const std::wstring& key) {
    int ord = 0;
    for (const auto& ef : g_edits)
        if (ef.key == key) ++ord;
    return ord;
}

static bool HasEditKey(const std::wstring& key) {
    for (const auto& ef : g_edits)
        if (ef.key == key) return true;
    return false;
}

static void AddScriptedIntParam(const std::wstring& groupTitle,
                                const std::wstring& propName,
                                const std::wstring& label,
                                const std::wstring& msPath,
                                int& total) {
    if (total >= kMaxParams) return;
    std::wstring key = groupTitle + L":" + propName;
    if (HasEditKey(key)) return;
    if (!g_visEditMode && g_hidden.count(key)) return;

    EditField ef;
    ef.label = label;
    ef.key = key;
    ef.msPath = msPath;
    ef.keyOrdinal = GetNextKeyOrdinal(key);
    ef.pb = nullptr;
    ef.id = (ParamID)0;
    ef.type = (ParamType2)TYPE_INT;
    g_edits.push_back(ef);
    total++;
}

static void AddSplineShapeExtraParams(ReferenceTarget* obj,
                                      const std::wstring& groupTitle,
                                      int& total) {
    if (!obj || obj->ClassID() != splineShapeClassID) return;
    AddScriptedIntParam(groupTitle, L"steps", L"Interpolation", L".baseObject", total);
}

// Resolve ClassName:ParamName with an optional @occurrence suffix.
static bool FindParam(INode* node, const std::wstring& savedKey,
                      IParamBlock2*& outPB, ParamID& outID, ParamType2& outType) {
    if (!node) return false;
    int ordinal = 0;
    const std::wstring key = DecodeFieldKey(savedKey, ordinal);
    size_t sep = key.find(L':');
    if (sep == std::wstring::npos) return false;
    std::wstring wantClass = key.substr(0, sep);
    std::wstring wantParam = key.substr(sep + 1);
    auto search = [&](IParamBlock2* pb) -> bool {
        if (!pb) return false;
        for (int i = 0; i < pb->NumParams(); i++) {
            ParamID pid = pb->IndextoID(i);
            const ParamDef& d = pb->GetParamDef(pid);
            if ((d.type & TYPE_TAB) || (!IsFloat(d.type) && !IsInt(d.type) && d.type != TYPE_BOOL)) continue;
            if (d.int_name && std::wstring(d.int_name) == wantParam) {
                if (ordinal-- > 0) continue;
                outPB = pb; outID = pid; outType = d.type;
                return true;
            }
        }
        return false;
    };
    // Use the same PB2 enumeration order as CollectAllParams, without counting
    // a block twice when it is exposed through both APIs.
    auto searchObject = [&](ReferenceTarget* target) -> bool {
        int blocks = 0;
        for (int b = 0; b < target->NumParamBlocks(); ++b) {
            IParamBlock2* pb = target->GetParamBlock(b);
            if (!pb) continue;
            ++blocks;
            if (search(pb)) return true;
        }
        if (blocks == 0) {
            for (int r = 0; r < target->NumRefs(); ++r) {
                RefTargetHandle ref = target->GetReference(r);
                if (ref && ref->SuperClassID() == PARAMETER_BLOCK2_CLASS_ID &&
                    search(static_cast<IParamBlock2*>(ref))) return true;
            }
        }
        return false;
    };
    Object* obj = node->GetObjectRef();
    while (obj && obj->SuperClassID() == GEN_DERIVOB_CLASS_ID) {
        IDerivedObject* d = static_cast<IDerivedObject*>(obj);
        for (int m = 0; m < d->NumModifiers(); m++) {
            Modifier* mod = d->GetModifier(m);
            if (!mod) continue;
            MSTR cn; mod->GetClassName(cn, false);
            if (std::wstring(cn.data()) != wantClass) continue;
            if (searchObject(mod)) return true;
        }
        obj = d->GetObjRef();
    }
    if (obj) {
        MSTR cn; obj->GetClassName(cn, false);
        if (std::wstring(cn.data()) == wantClass) {
            if (searchObject(obj)) return true;
        }
    }
    return false;
}

// Apply pinned PB2 edits through the same per-node lookup used by the main
// parameter panel.  The EditField stores the first selected node's PB only for
// display; writing through that cached pointer would otherwise skip the rest
// of a multi-object selection.
static bool SetSelectedPB2Value(const EditField& ef, TimeValue t, const ParsedParamValue& value) {
    Interface* ip = GetCOREInterface();
    if (!ip) return false;

    bool changed = false;
    PB2VisitSet visited;
    for (int ni = 0; ni < ip->GetSelNodeCount(); ++ni) {
        INode* node = ip->GetSelNode(ni);
        if (!node) continue;
        IParamBlock2* pb = nullptr;
        ParamID pid = 0;
        ParamType2 type = (ParamType2)0;
        if (!FindParam(node, FieldKey(ef), pb, pid, type) || !visited.First(pb, pid)) continue;
        if (type == ef.type) changed |= SetPB2ParsedValue(pb, pid, type, t, value);
    }
    return changed;
}

static bool AdjustSelectedPB2ByWheel(const EditField& ef, TimeValue t, float step,
                                     bool shift, bool ctrl) {
    Interface* ip = GetCOREInterface();
    if (!ip) return false;

    int intStep = (int)step;
    if (shift) intStep *= 10;
    if (ctrl && intStep != 0) intStep = intStep > 0 ? 1 : -1;
    if (intStep == 0) intStep = step > 0 ? 1 : -1;

    bool changed = false;
    PB2VisitSet visited;
    for (int ni = 0; ni < ip->GetSelNodeCount(); ++ni) {
        INode* node = ip->GetSelNode(ni);
        if (!node) continue;
        IParamBlock2* pb = nullptr;
        ParamID pid = 0;
        ParamType2 type = (ParamType2)0;
        if (!FindParam(node, FieldKey(ef), pb, pid, type) || !visited.First(pb, pid)) continue;

        if (IsFloat(type)) {
            float cur = pb->GetFloat(pid, t);
            float a = cur < 0 ? -cur : cur;
            float scale = a > 100.f ? 10.f : a > 10.f ? 1.f : a > 1.f ? 0.1f : 0.01f;
            if (shift) scale *= 10.0f;
            if (ctrl) scale *= 0.1f;
            changed |= SetPB2FloatSafe(pb, pid, type, t, cur + step * scale);
        } else if (type == TYPE_BOOL) {
            changed |= TogglePB2BoolSafe(pb, pid, t);
        } else if (IsInt(type)) {
            changed |= SetPB2IntSafe(pb, pid, type, t, pb->GetInt(pid, t) + intStep);
        }
    }
    return changed;
}

static bool ScrubSelectedPB2(const EditField& ef, TimeValue t, int dx,
                             int& intAccum, bool& boolToggled,
                             bool shift, bool ctrl) {
    Interface* ip = GetCOREInterface();
    if (!ip) return false;

    int intStep = 0;
    if (IsInt(ef.type)) {
        intAccum += dx;
        intStep = intAccum / 3;
        if (intStep != 0) {
            intAccum -= intStep * 3;
            if (shift) intStep *= 10;
        }
    }

    bool changed = false;
    PB2VisitSet visited;
    for (int ni = 0; ni < ip->GetSelNodeCount(); ++ni) {
        INode* node = ip->GetSelNode(ni);
        if (!node) continue;
        IParamBlock2* pb = nullptr;
        ParamID pid = 0;
        ParamType2 type = (ParamType2)0;
        if (!FindParam(node, FieldKey(ef), pb, pid, type) || !visited.First(pb, pid)) continue;

        if (IsFloat(type)) {
            float cur = pb->GetFloat(pid, t);
            float a = cur < 0 ? -cur : cur;
            float scale = a > 0.001f ? a * 0.01f : 0.001f;
            if (shift) scale *= 10.0f;
            if (ctrl) scale *= 0.1f;
            changed |= SetPB2FloatSafe(pb, pid, type, t, cur + (float)dx * scale);
        } else if (type == TYPE_BOOL && !boolToggled) {
            changed |= TogglePB2BoolSafe(pb, pid, t);
        } else if (IsInt(type) && intStep != 0) {
            changed |= SetPB2IntSafe(pb, pid, type, t, pb->GetInt(pid, t) + intStep);
        }
    }
    if (ef.type == TYPE_BOOL) boolToggled = true;
    return changed;
}

// Clean up SDK internal names for display: "lightRadius" → "Radius", "edge_chamfer" → "Chamfer"
static std::wstring PrettyLabel(const std::wstring& raw, const std::wstring& groupTitle) {
    std::wstring s = raw;
    // Strip common class-name prefixes (case-insensitive)
    std::wstring lower = s;
    for (auto& c : lower) c = towlower(c);
    std::wstring groupLower = groupTitle;
    for (auto& c : groupLower) c = towlower(c);
    // Remove spaces from group name for prefix matching
    std::wstring gpx;
    for (auto c : groupLower) if (c != L' ') gpx += c;
    if (!gpx.empty() && lower.find(gpx) == 0 && s.size() > gpx.size() + 1) {
        // Only strip if remainder is a meaningful word (>1 char, starts with letter)
        wchar_t next = s[gpx.size()];
        if (iswalpha(next) || next == L'_')
            s = s.substr(gpx.size());
    }
    // Strip leading underscores
    while (!s.empty() && s[0] == L'_') s.erase(0, 1);
    // Replace underscores with spaces
    for (auto& c : s) if (c == L'_') c = L' ';
    // Insert spaces at camelCase boundaries: "myRadius" → "my Radius", "UVWMap" → "UVW Map"
    std::wstring out;
    for (size_t i = 0; i < s.size(); i++) {
        if (i > 0 && s[i-1] != L' ') {
            if (iswupper(s[i]) && !iswupper(s[i-1]))
                out += L' ';
            else if (i + 1 < s.size() && iswupper(s[i-1]) && iswupper(s[i]) && iswlower(s[i+1]))
                out += L' '; // "UVWMap" → "UVW Map"
        }
        out += s[i];
    }
    // Capitalize first letter
    if (!out.empty()) out[0] = towupper(out[0]);
    // Trim leading/trailing spaces
    while (!out.empty() && out[0] == L' ') out.erase(0, 1);
    while (!out.empty() && out.back() == L' ') out.pop_back();
    if (out.empty()) out = raw;
    return out;
}

static void CollectParams(IParamBlock2* pb, const std::wstring& groupTitle, int& total) {
    if (!pb) return;
    int n = pb->NumParams();
    for (int i = 0; i < n && total < kMaxParams; i++) {
        ParamID pid = pb->IndextoID(i);
        const ParamDef& d = pb->GetParamDef(pid);
        if (d.type & TYPE_TAB) continue;
        if (!IsFloat(d.type) && !IsInt(d.type) && d.type != TYPE_BOOL) continue;

        std::wstring rawName = d.int_name ? d.int_name : L"?";
        std::wstring key = groupTitle + L":" + rawName;

        if (!g_visEditMode && g_hidden.count(key)) continue;  // skip hidden

        EditField ef;
        ef.label = PrettyLabel(rawName, groupTitle);
        ef.key   = key;
        ef.keyOrdinal = GetNextKeyOrdinal(key);
        ef.pb    = pb;
        ef.id    = pid;
        ef.type  = d.type;
        g_edits.push_back(ef);
        total++;
    }
}



// Collect params from an object — tries NumParamBlocks first,
// falls back to scanning references for ParamBlock2,
// then falls back to IParamBlock (v1) for legacy shapes.
static void CollectAllParams(ReferenceTarget* obj, const std::wstring& groupTitle, int& tot) {
    if (!obj) return;
    int found = 0;
    // Primary: PB2 via NumParamBlocks API
    for (int b = 0; b < obj->NumParamBlocks(); b++) {
        IParamBlock2* pb = obj->GetParamBlock(b);
        if (pb) { CollectParams(pb, groupTitle, tot); found++; }
    }
    // Fallback 1: scan refs for PB2
    if (found == 0) {
        for (int r = 0; r < obj->NumRefs(); r++) {
            RefTargetHandle ref = obj->GetReference(r);
            if (ref && ref->SuperClassID() == PARAMETER_BLOCK2_CLASS_ID) {
                CollectParams(static_cast<IParamBlock2*>(ref), groupTitle, tot);
                found++;
            }
        }
    }
    // Fallback 2: legacy objects (PB1) — use MaxScript property enumeration
    if (found == 0 && tot < kMaxParams) {
        // Determine node-relative MaxScript path: modifier → .modifiers[N], base → .baseObject
        std::wstring msPath;
        if (obj->SuperClassID() == OSM_CLASS_ID || obj->SuperClassID() == WSM_CLASS_ID) {
            Interface* ipM = GetCOREInterface();
            if (ipM && ipM->GetSelNodeCount() > 0) {
                INode* nd = ipM->GetSelNode(0);
                Object* walk = nd ? nd->GetObjectRef() : nullptr;
                int stackOffset = 0;
                while (walk && walk->SuperClassID() == GEN_DERIVOB_CLASS_ID) {
                    IDerivedObject* d = static_cast<IDerivedObject*>(walk);
                    for (int mi = 0; mi < d->NumModifiers(); mi++)
                        if (d->GetModifier(mi) == (Modifier*)obj) {
                            msPath = L".modifiers[" + std::to_wstring(stackOffset + mi + 1) + L"]";
                            break;
                        }
                    if (!msPath.empty()) break;
                    stackOffset += d->NumModifiers();
                    walk = d->GetObjRef();
                }
            }
            if (msPath.empty()) return;
        } else {
            msPath = L".baseObject";
        }

        // Build a MaxScript that returns "propName|type|value\n" for each numeric property
        std::wstring script =
            L"try(local s=\"\"; local o=" + MsFirstSelectedPath(msPath) + L"; "
            L"for p in (getPropNames o) do ("
            L"try(local v=getProperty o p; local c=classof v; "
            L"if c==Float or c==Integer or c==BooleanClass do ("
            L"s+=p as string+\"|\"+(if c==Float then \"f\" else if c==Integer then \"i\" else \"b\")"
            L"+\"|\"+(v as string)+\"\\n\"))catch()); s)catch(\"\")";
        FPValue result;
        BOOL ok = ExecuteMAXScriptScript(script.c_str(), MAXScript::ScriptSource::Dynamic,
            TRUE, &result);
        if (ok && result.type == TYPE_STRING && result.s) {
            std::wstring data(result.s);
            size_t pos = 0;
            while (pos < data.size() && tot < kMaxParams) {
                size_t nl = data.find(L'\n', pos);
                if (nl == std::wstring::npos) nl = data.size();
                std::wstring line = data.substr(pos, nl - pos);
                pos = nl + 1;
                // Parse "propName|type|value"
                size_t sep1 = line.find(L'|');
                size_t sep2 = line.find(L'|', sep1 + 1);
                if (sep1 == std::wstring::npos || sep2 == std::wstring::npos) continue;
                std::wstring propName = line.substr(0, sep1);
                wchar_t typeChar = line[sep1 + 1];
                // Skip internal/duplicate meta params
                if (propName.find(L"typeIn") == 0 || propName.find(L"typein") == 0) continue;
                // Skip render_* and viewport_* alias duplicates (spline rendering props)
                if (propName.find(L"render_") == 0 || propName.find(L"viewport_") == 0) continue;

                std::wstring key = groupTitle + L":" + propName;
                if (!g_visEditMode && g_hidden.count(key)) continue;

                EditField ef;
                ef.label = PrettyLabel(propName, groupTitle);
                ef.key   = key;
                ef.msPath = msPath;
                ef.keyOrdinal = GetNextKeyOrdinal(key);
                ef.pb    = nullptr;
                ef.id    = (ParamID)0;
                ef.type  = (typeChar == L'f') ? (ParamType2)TYPE_FLOAT
                         : (typeChar == L'b') ? (ParamType2)TYPE_BOOL
                         : (ParamType2)TYPE_INT;
                g_pb1ValueCache[PB1CacheKey(ef)] =
                    NormalizePB1DisplayValue(line.substr(sep2 + 1), ef.type);
                g_edits.push_back(ef);
                tot++;
            }
        }
    }
    AddSplineShapeExtraParams(obj, groupTitle, tot);
}

// ── Stack entries described by the panel core ───────────────────
// The core (flowstate/abi.h) describes an entry as rollouts and rows. Rows it sends before any
// rollout sit directly in the entry's group; each rollout becomes a group of its own under it.
struct PanelSinkState {
    std::wstring entryTitle;        // class name: the first half of every row key
    std::wstring entryCollapseKey;
    int entryGroup = -1;            // index of the entry's group in g_groups
    int rows = 0;
};

static const int kMaxDescribedRows = 400;

static void PanelSinkSection(void* ctx, const FsSection* section) {
    PanelSinkState& state = *static_cast<PanelSinkState*>(ctx);
    if (!section) return;
    GroupHeader gh;
    gh.title = section->title ? section->title : L"";
    gh.collapseKey = state.entryCollapseKey + L"/" + (section->key ? section->key : L"");
    gh.startIdx = (int)g_edits.size();
    gh.sub = true;
    gh.parent = state.entryGroup;
    gh.defaultCollapsed = (section->flags & kFsSectionCollapsed) != 0;
    g_groups.push_back(gh);
}

static void PanelSinkRow(void* ctx, const FsRow* row) {
    PanelSinkState& state = *static_cast<PanelSinkState*>(ctx);
    if (!row || !row->block || state.rows >= kMaxDescribedRows) return;
    const std::wstring name = row->name ? row->name : L"?";
    const std::wstring key = state.entryTitle + L":" + name;
    if (!g_visEditMode && g_hidden.count(key)) return;

    EditField ef;
    ef.label = (row->label && row->label[0]) ? row->label : name;
    ef.key   = key;
    ef.keyOrdinal = GetNextKeyOrdinal(key);
    ef.pb    = static_cast<IParamBlock2*>(row->block);
    ef.id    = (ParamID)row->param;
    ef.type  = (ParamType2)row->type;
    ef.kind  = row->kind;
    ef.rowFlags = row->flags;
    for (int i = 0; i < row->choiceCount && row->choices; ++i) {
        ef.choiceLabels.push_back(row->choices[i].label ? row->choices[i].label : L"");
        ef.choiceValues.push_back(row->choices[i].value);
    }
    g_edits.push_back(ef);
    state.rows++;
}

// Sets the row count of every group from `firstGroup` on, and drops rollouts left without rows.
static void CloseEntryGroups(size_t firstGroup) {
    for (size_t gi = firstGroup; gi < g_groups.size(); ++gi) {
        const int end = gi + 1 < g_groups.size() ? g_groups[gi + 1].startIdx : (int)g_edits.size();
        g_groups[gi].count = end - g_groups[gi].startIdx;
    }
    for (size_t gi = g_groups.size(); gi-- > firstGroup + 1;)
        if (g_groups[gi].count == 0) g_groups.erase(g_groups.begin() + gi);
}

// Asks the core for `obj`'s rows and adds them under `entry`. False when no core is bound or
// it has no description: the caller lists the entry itself.
static bool DescribeEntry(ReferenceTarget* obj, const GroupHeader& entry) {
    const FsCoreApi* core = fsshell::Core();
    if (!core || !obj) return false;
    const size_t firstGroup = g_groups.size();
    const size_t firstEdit = g_edits.size();
    g_groups.push_back(entry);
    PanelSinkState state;
    state.entryTitle = entry.title;
    state.entryCollapseKey = GroupCollapseKey(entry);
    state.entryGroup = (int)firstGroup;
    const FsPanelSink sink = { &state, &PanelSinkSection, &PanelSinkRow };
    int described = 0;
    {
        fsshell::CoreCall call;
        described = core->describe(obj, sink);
    }
    if (described <= 0) {
        g_groups.resize(firstGroup);
        g_edits.resize(firstEdit);
        return false;
    }
    return true;
}

// ── Find EPoly on BASE OBJECT only (not modifiers) ──────────────
// Edit Poly modifier is a different SDK class that bugs out.
// Only Editable Poly base object works cleanly with our tools.
static EPoly* FindEPoly(INode* node) {
    if (!node) return nullptr;
    Object* obj = node->GetObjectRef();
    while (obj && obj->SuperClassID() == GEN_DERIVOB_CLASS_ID)
        obj = ((IDerivedObject*)obj)->GetObjRef();
    if (obj) return (EPoly*)obj->GetInterface(EPOLY_INTERFACE);
    return nullptr;
}

// Find SplineShape on BASE OBJECT only (not Edit Spline modifier).
// Edit Spline modifier is a different SDK class that bugs out.
// Only Editable Spline base object works cleanly with our tools.
static SplineShape* FindSplineShape(INode* node) {
    if (!node) return nullptr;
    Object* obj = node->GetObjectRef();
    while (obj && obj->SuperClassID() == GEN_DERIVOB_CLASS_ID)
        obj = ((IDerivedObject*)obj)->GetObjRef();
    if (obj && obj->ClassID() == splineShapeClassID)
        return static_cast<SplineShape*>(obj);
    return nullptr;
}

static bool IsSplineShapeActiveForOps(INode* node, SplineShape* spline) {
    if (!node || !spline) return false;
    Object* obj = node->GetObjectRef();
    if (!obj) return false;
    if (obj->SuperClassID() != GEN_DERIVOB_CLASS_ID) return true;

    std::wstring script =
        L"try(local ok=false;"
        L"if selection.count > 0 do "
        L"(ok=((modPanel.getCurrentObject()) == selection[1].baseObject));"
        L"if ok then \"1\" else \"0\")catch(\"0\")";
    FPValue result;
    BOOL ok = ExecuteMAXScriptScript(script.c_str(), MAXScript::ScriptSource::Dynamic,
        TRUE, &result);
    return ok && result.type == TYPE_STRING && result.s && wcscmp(result.s, L"1") == 0;
}

static bool IsSplineValueField(const EditField& ef, int* valueIdx = nullptr) {
    int idx = (int)ef.id - kSpSentinel;
    bool isSplineValue = !ef.pb && idx >= 0 && idx < kSpCount;
    if (isSplineValue && valueIdx) *valueIdx = idx;
    return isSplineValue;
}

static float SplineValueDragScale(float value, bool coarse, bool fine) {
    float amount = std::fabs(value);
    float scale = amount > 100.0f ? 10.0f :
                  amount > 10.0f  ? 1.0f  :
                  amount > 1.0f   ? 0.1f  : 0.01f;
    if (coarse) scale *= 10.0f;
    if (fine)   scale *= 0.1f;
    return scale;
}

static bool UpdateSplineFakeDrag(const EditField& ef, int dx,
                                 bool coarse, bool fine) {
    int idx = -1;
    if (!IsSplineValueField(ef, &idx) || dx == 0) return false;

    if (!g_splineFakeDrag.active) {
        g_splineFakeDrag.valueIdx = idx;
        g_splineFakeDrag.startValue = g_splineVals[idx];
        g_splineFakeDrag.active = true;
    } else if (g_splineFakeDrag.valueIdx != idx) {
        return false;
    }

    g_splineVals[idx] += (float)dx * SplineValueDragScale(
        g_splineVals[idx], coarse, fine);
    return true;
}

static bool FinishSplineFakeDrag(bool accept) {
    // Non-spline parameter drags use the caller's normal commit decision.
    if (!g_splineFakeDrag.active) return accept;

    int idx = g_splineFakeDrag.valueIdx;
    float startValue = g_splineFakeDrag.startValue;
    g_splineFakeDrag = {};
    if (idx < 0 || idx >= kSpCount) return false;

    if (!accept) {
        g_splineVals[idx] = startValue;
        return false;
    }

    Interface* ip = GetCOREInterface();
    if (!ip || ip->GetSelNodeCount() == 0) {
        g_splineVals[idx] = startValue;
        return false;
    }
    INode* node = ip->GetSelNode(0);
    SplineShape* spline = FindSplineShape(node);
    if (!spline || !IsSplineShapeActiveForOps(node, spline)) {
        g_splineVals[idx] = startValue;
        return false;
    }

    // Deliberately one-shot: never leave a spline move transaction open while
    // Windows is dispatching mouse messages. The drag above only edits the
    // local value, and the geometry operation happens once on release.
    TimeValue t = ip->GetTime();
    int spId = kSpSentinel + idx;
    if (spId == kSpFillet || spId == kSpChamfer) spline->SetFCLimit();
    if (spId == kSpFillet) {
        spline->BeginFilletMove(t);
        spline->FilletMove(t, g_splineVals[idx]);
        spline->EndFilletMove(t, TRUE);
    } else if (spId == kSpChamfer) {
        spline->BeginChamferMove(t);
        spline->ChamferMove(t, g_splineVals[idx]);
        spline->EndChamferMove(t, TRUE);
    } else if (spId == kSpOutline) {
        spline->BeginOutlineMove(t);
        spline->OutlineMove(t, g_splineVals[idx]);
        spline->EndOutlineMove(t, TRUE);
    } else if (spId == kSpWeld) {
        spline->SetEndPointAutoWeldThreshold(g_splineVals[idx]);
        spline->DoVertWeld();
    }

    spline->NotifyDependents(FOREVER, PART_ALL, REFMSG_CHANGE);
    ip->RedrawViews(t);
    return true;
}

// ── Caddy grips ─────────────────────────────────────────────────
// Max's caddies are grips. Modifier + wheel steps an open one through the
// same IBaseGrip calls Max's in-viewport caddy spinners use.
static IBaseGrip* ActiveCaddy() {
    IGripManager* gm = GetIGripManager();
    return gm ? gm->GetActiveGrip() : nullptr;
}

static TimeValue CaddyTime() {
    Interface* ip = GetCOREInterface();
    return ip ? ip->GetTime() : 0;
}

static void RedrawCaddy() {
    if (Interface* ip = GetCOREInterface()) ip->RedrawViews(ip->GetTime());
}

static IBaseGrip::GripValue EmptyGripValue() {
    IBaseGrip::GripValue value;
    value.mInt = 0;
    value.mFlag = 0;
    return value;
}

static bool IsCaddyFloat(IBaseGrip::Type type) {
    return type == IBaseGrip::eFloat || type == IBaseGrip::eUniverse;
}

// Grips may report success without filling an unranged bound, so the bounds
// start at the type's limits.
static bool GetGripRange(IBaseGrip* grip, int item, IBaseGrip::Type type,
                         IBaseGrip::GripValue& low, IBaseGrip::GripValue& high) {
    low = EmptyGripValue();
    high = EmptyGripValue();
    if (IsCaddyFloat(type)) {
        low.mFloat = -FLT_MAX;
        high.mFloat = FLT_MAX;
        return grip->GetRange(item, low, high) && low.mFloat <= high.mFloat;
    }
    low.mInt = INT_MIN;
    high.mInt = INT_MAX;
    return grip->GetRange(item, low, high) && low.mInt <= high.mInt;
}

static void ClampGripValue(IBaseGrip* grip, int item, IBaseGrip::Type type,
                           IBaseGrip::GripValue& value) {
    IBaseGrip::GripValue low, high;
    if (!grip || !GetGripRange(grip, item, type, low, high)) return;
    if (IsCaddyFloat(type))
        value.mFloat = std::clamp(value.mFloat, low.mFloat, high.mFloat);
    else if (type == IBaseGrip::eInt || type == IBaseGrip::eTime)
        value.mInt = std::clamp(value.mInt, low.mInt, high.mInt);
}

// ── Caddy wheel ─────────────────────────────────────────────────
// With a caddy open, Ctrl, Shift or Alt + wheel over a viewport steps one of
// its items, in the caddy's own item order: Ctrl the first whole-number item,
// Shift the first other number, Alt the one after it. Connect gets segments,
// pinch and slide; Chamfer segments, amount and tension (depth when mitering
// hides tension); Bridge segments, smooth or taper, and adjacent or bias.
enum CaddyWheelKey { kWheelCtrl, kWheelShift, kWheelAlt };

static bool IsViewportWindow(Interface* ip, HWND hwnd) {
    // GetViewExp falls back to the first viewport for any other window.
    for (HWND h = hwnd; h; h = GetParent(h))
        if (ip->GetViewExp(h).GetHWnd() == h) return true;
    return false;
}

static int CaddyWheelItem(IBaseGrip* grip, CaddyWheelKey key, IBaseGrip::Type& type) {
    IGripManager* gm = GetIGripManager();
    const int count = grip->GetNumGripItems();
    // Items a caddy hides or disables are skipped, unless it reports none
    // visible at all (its UI is not built), in which case all are candidates.
    bool anyVisible = false;
    for (int i = 0; i < count && !anyVisible; ++i)
        anyVisible = gm && gm->IsGripItemVisible(i);
    auto usable = [&](int i, IBaseGrip::Type t) {
        if (t != IBaseGrip::eInt && !IsCaddyFloat(t)) return false;
        return !anyVisible || (gm->IsGripItemVisible(i) && gm->IsGripItemActive(i));
    };

    int countItem = -1;
    for (int i = 0; i < count && countItem < 0; ++i)
        if (grip->GetType(i) == IBaseGrip::eInt && usable(i, IBaseGrip::eInt)) countItem = i;
    if (key == kWheelCtrl) {
        type = IBaseGrip::eInt;
        return countItem;
    }
    int skip = key == kWheelShift ? 0 : 1;
    for (int i = 0; i < count; ++i) {
        const IBaseGrip::Type t = grip->GetType(i);
        if (i == countItem || !usable(i, t)) continue;
        if (skip-- == 0) {
            type = t;
            return i;
        }
    }
    return -1;
}

// Counts step by one and signed whole numbers such as pinch by a fortieth of
// their range. Decimals with a range of at most 2 (tension, bias) step 0.05;
// others about 1% of their size, never below a tenth of the caddy's own step.
static bool StepCaddyItem(IBaseGrip* grip, int item, IBaseGrip::Type type, int notches) {
    const TimeValue t = CaddyTime();
    IBaseGrip::GripValue value = EmptyGripValue();
    if (!grip->GetValue(item, t, value)) return false;
    IBaseGrip::GripValue low, high, scale = EmptyGripValue();
    const bool ranged = GetGripRange(grip, item, type, low, high);
    const bool hasScale = grip->GetScale(item, scale);
    if (IsCaddyFloat(type)) {
        float step;
        if (ranged && low.mFloat > -FLT_MAX && high.mFloat < FLT_MAX &&
            high.mFloat - low.mFloat <= 2.0f) {
            step = 0.05f;
        } else {
            const float a = std::fabs(value.mFloat);
            step = a >= 100.f ? 10.f : a >= 10.f ? 1.f : a >= 1.f ? 0.1f : 0.01f;
            if (hasScale) step = std::max(step, std::fabs(scale.mFloat) * 0.1f);
        }
        value.mFloat += (float)notches * step;
    } else {
        int step = hasScale && scale.mInt > 0 ? scale.mInt : 1;
        if (ranged && low.mInt < 0 && low.mInt > INT_MIN && high.mInt < INT_MAX)
            step = std::max(step, (int)(((long long)high.mInt - low.mInt) / 40));
        value.mInt = (int)std::clamp((long long)value.mInt + (long long)notches * step,
                                     (long long)INT_MIN, (long long)INT_MAX);
    }
    ClampGripValue(grip, item, type, value);

    // The bracket Max's caddy spinners use: StartSetValue opens the undo hold
    // and the preview drag, EndSetValue accepts them and refreshes the preview.
    const bool started = grip->StartSetValue(item, t);
    const bool ownHold = !started && !theHold.Holding();
    if (ownHold) theHold.Begin();
    const bool changed = grip->SetValue(item, t, value);
    if (started) grip->EndSetValue(item, t, changed);
    if (ownHold) {
        if (changed) theHold.Accept(_T("Caddy Parameter"));
        else theHold.Cancel();
    }
    RedrawCaddy();
    return changed;
}

// Releasing Alt after a swallowed Alt + wheel looks like a lone Alt tap, which
// opens the menu bar. An unassigned key tap while Alt is down cancels that.
static void MaskAltMenu() {
    INPUT input[2] = {};
    input[0].type = input[1].type = INPUT_KEYBOARD;
    input[0].ki.wVk = input[1].ki.wVk = 0xE8;  // unassigned virtual key
    input[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, input, sizeof(INPUT));
}

// ── Last-operation retune ───────────────────────────────────────
// The Editable Poly operation just applied, by hotkey, button, drag or the
// panel's takeover, can be retuned: undo that one operation, change one of
// its parameters and apply it again. Modifier + wheel and the panel's
// operation group both do this. It acts only while the operation is still
// the newest undo entry: the selected object is watched, and nothing
// undoable may have been recorded since.
struct RetuneState {
    EPoly* ep = nullptr;  // compared by address; called only while it is edited
    int op = -1;          // operation that is the newest undo entry, or -1
    int puts = -1;        // global put count right after it
    // Object state at the last settle, to tell an operation from other edits.
    EPoly* seenEp = nullptr;
    int seenOp = -1, seenPuts = -1, seenVerts = -1, seenEdges = -1, seenFaces = -1;
};
static RetuneState g_retune;
static bool g_retuning = false;  // the retune's own undo must not clear it
static bool g_retuneUndone = false;  // that undo was carried out
static bool g_retuneSettlePosted = false;

static EPoly* EditedEPoly() {
    Interface* ip = GetCOREInterface();
    BaseObject* edited = ip ? ip->GetCurEditObject() : nullptr;
    return edited ? (EPoly*)edited->GetInterface(EPOLY_INTERFACE) : nullptr;
}

// EPoly keeps these accessors private; its function-publishing interface
// exposes them.
static int EPolyInt(EPoly* ep, FunctionID fn) {
    FPValue value;
    ep->Invoke(fn, value);
    return value.i;
}

static void RememberRetuneSeen(EPoly* ep, MNMesh* mesh, int op, int puts) {
    g_retune.seenEp = ep;
    g_retune.seenOp = op;
    g_retune.seenPuts = puts;
    g_retune.seenVerts = mesh->numv;
    g_retune.seenEdges = mesh->nume;
    g_retune.seenFaces = mesh->numf;
}

// The operation just applied to ep is the newest undo entry.
static void RecordRetuneOp(EPoly* ep) {
    MNMesh* mesh = ep->GetMeshPtr();
    g_retune.ep = ep;
    g_retune.op = EPolyInt(ep, epfn_get_last_operation);
    g_retune.puts = theHold.GetGlobalPutCount();
    if (mesh) RememberRetuneSeen(ep, mesh, g_retune.op, g_retune.puts);
}

struct RetuneRow { const wchar_t* label; int param; int key; };  // key: CaddyWheelKey or -1

// The parameters of each operation that can be retuned, at the current
// sub-object level, and the title the panel gives it. Ctrl, Shift and Alt +
// wheel step the keyed rows, after KeyHydra's defaults. Empty if the
// operation has none.
static std::wstring RetuneRows(EPoly* ep, int op, std::vector<RetuneRow>& rows) {
    rows.clear();
    const int level = EPolyInt(ep, epfn_get_epoly_sel_level);
    const bool vertex = level == EP_SL_VERTEX;
    const bool edge = level == EP_SL_EDGE || level == EP_SL_BORDER;
    auto add = [&rows](const wchar_t* label, int param, int key = -1) {
        rows.push_back({label, param, key});
    };
    switch (op) {
    case epop_connect_edges:
        add(L"Segments", ep_connect_edge_segments, kWheelCtrl);
        add(L"Pinch", ep_connect_edge_pinch, kWheelShift);
        add(L"Slide", ep_connect_edge_slide, kWheelAlt);
        return L"Connect";
    case epop_chamfer:
        if (vertex) {
            add(L"Amount", ep_vertex_chamfer, kWheelShift);
            add(L"Segments", ep_vertex_chamfer_num_segments, kWheelCtrl);
            add(L"Depth", ep_vertex_chamfer_depth, kWheelAlt);
            add(L"Open", ep_vertex_chamfer_open);
            return L"Chamfer Vertices";
        }
        add(L"Amount", ep_edge_chamfer, kWheelShift);
        add(L"Segments", ep_edge_chamfer_segments, kWheelCtrl);
        // Uniform, Radial and Patch mitering (2..4) shape with depth; Quad and
        // Tri with tension.
        if (ep->getParamBlock()->GetInt(ep_edge_chamfer_mitering_type) >= 2)
            add(L"Depth", ep_edge_chamfer_depth, kWheelAlt);
        else
            add(L"Tension", ep_edge_chamfer_tension, kWheelAlt);
        add(L"Open", ep_edge_chamfer_open);
        return L"Chamfer Edges";
    case epop_extrude:
        if (vertex) {
            add(L"Height", ep_vertex_extrude_height, kWheelShift);
            add(L"Width", ep_vertex_extrude_width, kWheelAlt);
            return L"Extrude Vertices";
        }
        if (edge) {
            add(L"Height", ep_edge_extrude_height, kWheelShift);
            add(L"Width", ep_edge_extrude_width, kWheelAlt);
            return L"Extrude Edges";
        }
        add(L"Height", ep_face_extrude_height, kWheelShift);
        return L"Extrude Polygons";
    case epop_bevel:
        add(L"Height", ep_bevel_height, kWheelShift);
        add(L"Outline", ep_bevel_outline, kWheelAlt);
        return L"Bevel";
    case epop_inset:
        add(L"Amount", ep_inset, kWheelShift);
        return L"Inset";
    case epop_outline:
        add(L"Amount", ep_outline, kWheelShift);
        return L"Outline";
    case epop_bridge_edge:
        add(L"Segments", ep_bridge_segments, kWheelCtrl);
        add(L"Smooth", ep_bridge_smooth_thresh, kWheelShift);
        add(L"Adjacent", ep_bridge_adjacent, kWheelAlt);
        return L"Bridge Edges";
    case epop_bridge_border:
    case epop_bridge_polygon:
        add(L"Segments", ep_bridge_segments, kWheelCtrl);
        add(L"Taper", ep_bridge_taper, kWheelShift);
        add(L"Bias", ep_bridge_bias, kWheelAlt);
        add(L"Smooth", ep_bridge_smooth_thresh);
        add(L"Twist 1", ep_bridge_twist_1);
        add(L"Twist 2", ep_bridge_twist_2);
        return L"Bridge";
    case epop_lift_from_edge:
        add(L"Angle", ep_lift_angle, kWheelShift);
        add(L"Segments", ep_lift_segments, kWheelCtrl);
        return L"Hinge";
    case epop_weld_sel:
        add(L"Threshold", vertex ? ep_weld_threshold : ep_edge_weld_threshold, kWheelShift);
        return L"Weld";
    case epop_relax:
        add(L"Amount", ep_relax_amount, kWheelShift);
        add(L"Iterations", ep_relax_iters, kWheelCtrl);
        return L"Relax";
    case epop_meshsmooth:
        add(L"Smoothness", ep_ms_smoothness, kWheelAlt);
        return L"MeshSmooth";
    case epop_tessellate:
        add(L"Tension", ep_tess_tension, kWheelAlt);
        return L"Tessellate";
    case epop_extrude_along_spline:
        add(L"Segments", ep_extrude_spline_segments, kWheelCtrl);
        add(L"Taper", ep_extrude_spline_taper, kWheelShift);
        add(L"Twist", ep_extrude_spline_twist, kWheelAlt);
        return L"Extrude Along Spline";
    default:
        return L"";
    }
}

// The Editable Poly whose last operation can be retuned now, or null.
static EPoly* RetuneCandidate() {
    EPoly* ep = EditedEPoly();
    if (!ep || ep != g_retune.ep || g_retune.op < 0 || theHold.Holding() ||
        g_retune.puts != theHold.GetGlobalPutCount() ||
        EPolyInt(ep, epfn_get_last_operation) != g_retune.op) return nullptr;
    FPValue previewOn;
    ep->Invoke(epfn_preview_on, previewOn);
    std::vector<RetuneRow> rows;
    return !previewOn.b && !RetuneRows(ep, g_retune.op, rows).empty() ? ep : nullptr;
}

// Identifies the operation group the panel would show now.
static std::wstring RetuneGroupSignature() {
    EPoly* ep = RetuneCandidate();
    if (!ep) return L"";
    std::vector<RetuneRow> rows;
    std::wstring signature = std::to_wstring((uintptr_t)ep) + L":" + RetuneRows(ep, g_retune.op, rows);
    for (const RetuneRow& row : rows) signature += L"|" + std::to_wstring(row.param);
    return signature;
}

static void NotifyRetuneGroup() {
    if (g_open && RetuneGroupSignature() != g_retuneGroupShown)
        QueuePanelRefresh(PANEL_REFRESH_STRUCTURE);
}

static void PostRetuneSettle() {
    if (g_retuneSettlePosted || !g_panel) return;
    g_retuneSettlePosted = PostMessage(g_panel, WM_FS_RETUNE_SETTLE, 0, 0) != FALSE;
}

// Posted, so it runs once the change that queued it has finished and an
// operation's undo entry is complete. A drag still holding its undo notifies
// again when it is released.
static void SettleRetune() {
    g_retuneSettlePosted = false;
    if (g_panelStackEditing || g_retuning) return;
    EPoly* ep = EditedEPoly();
    MNMesh* mesh = ep ? ep->GetMeshPtr() : nullptr;
    if (!mesh) {
        g_retune = RetuneState();
        NotifyRetuneGroup();
        return;
    }
    if (theHold.Holding()) return;
    const int puts = theHold.GetGlobalPutCount();
    const int op = EPolyInt(ep, epfn_get_last_operation);
    const bool sameObject = ep == g_retune.seenEp;
    // An operation records its own last-operation value; repeating the same
    // one is told apart by the topology it adds or removes.
    const bool opRan = sameObject &&
        (op != g_retune.seenOp || mesh->numv != g_retune.seenVerts ||
         mesh->nume != g_retune.seenEdges || mesh->numf != g_retune.seenFaces);
    if (!sameObject || puts != g_retune.seenPuts) {
        g_retune.ep = ep;
        g_retune.op = opRan ? op : -1;
        g_retune.puts = puts;
    }
    RememberRetuneSeen(ep, mesh, op, puts);
    NotifyRetuneGroup();
}

struct RetuneValue { ParamType2 type; float f; int i; };

static RetuneValue ReadRetuneValue(IParamBlock2* pb, ParamID id, TimeValue t) {
    RetuneValue value = { (ParamType2)pb->GetParamDef(id).type, 0.0f, 0 };
    if (IsFloat(value.type)) value.f = pb->GetFloat(id, t);
    else value.i = pb->GetInt(id, t);
    return value;
}

static void WriteRetuneValue(IParamBlock2* pb, ParamID id, TimeValue t, const RetuneValue& value) {
    if (IsFloat(value.type)) pb->SetValue(id, t, ClampPB2Float(pb, id, value.type, value.f));
    else if (value.type == TYPE_BOOL) pb->SetValue(id, t, value.i ? 1 : 0);
    else pb->SetValue(id, t, ClampPB2Int(pb, id, value.type, value.i));
}

// Undoes the operation, sets one of its parameters and applies it again.
// Changes nothing unless the operation is still the newest undo entry.
static bool ApplyRetune(ParamID id, const RetuneValue& value) {
    Interface* ip = GetCOREInterface();
    EPoly* ep = RetuneCandidate();
    IParamBlock2* pb = ep ? ep->getParamBlock() : nullptr;
    if (!ip || !pb) return false;
    const TimeValue t = ip->GetTime();
    const int op = g_retune.op;
    // Undoing an operation applied by a drag also restores the values the drag
    // set, so every parameter of the operation is carried across the undo.
    std::vector<RetuneRow> rows;
    RetuneRows(ep, op, rows);
    std::vector<RetuneValue> kept;
    for (const RetuneRow& row : rows) kept.push_back(ReadRetuneValue(pb, (ParamID)row.param, t));

    g_retuning = true;
    g_retuneUndone = false;
    ip->ExecuteMAXCommand(MAXCOM_EDIT_UNDO);
    // Max skips Undo while a mouse button is held; applying the operation
    // then would stack it on itself.
    const bool undone = g_retuneUndone;
    if (undone && EditedEPoly() == ep) {
        for (size_t i = 0; i < rows.size(); ++i) WriteRetuneValue(pb, (ParamID)rows[i].param, t, kept[i]);
        WriteRetuneValue(pb, id, t, value);
        FPValue result;
        FPParams opParam(1, TYPE_ENUM, op);
        ep->Invoke(epfn_button_op, result, &opParam);
    }
    g_retuning = false;

    // The reapplied operation is the newest undo entry; record that so the
    // settle its notifications queue sees no other change.
    if (EditedEPoly() == ep) RecordRetuneOp(ep);
    else g_retune = RetuneState();
    ip->RedrawViews(t);
    NotifyRetuneGroup();
    if (g_open) InvalidateRect(g_panel, nullptr, FALSE);
    return undone && EditedEPoly() == ep;
}

// Counts step by one and signed whole numbers such as pinch by a fortieth of
// their range. 0..1 values step 0.05, angles 5% but at least a degree, other
// amounts 5% of their size but at least 0.01. Switches flip.
static bool NextRetuneValue(IParamBlock2* pb, ParamID id, int notches, TimeValue t, RetuneValue& next) {
    const ParamDef& def = pb->GetParamDef(id);
    next = ReadRetuneValue(pb, id, t);
    if (IsFloat(next.type)) {
        const float value = next.f;
        float step;
        if (next.type == TYPE_ANGLE)
            step = std::max(std::fabs(value) * 0.05f, DegToRad(1.0f));
        else if ((def.flags & P_HAS_RANGE) && def.range_high.f - def.range_low.f <= 2.0f)
            step = 0.05f;
        else
            step = std::max(std::fabs(value) * 0.05f, 0.01f);
        next.f = ClampPB2Float(pb, id, next.type, value + (float)notches * step);
        return next.f != value;
    }
    if (next.type == TYPE_BOOL) {
        next.i = next.i ? 0 : 1;
        return true;
    }
    if (IsInt(next.type)) {
        const int value = next.i;
        int step = 1;
        if ((def.flags & P_HAS_RANGE) && def.range_low.i < 0)
            step = std::max(1, (def.range_high.i - def.range_low.i) / 40);
        next.i = ClampPB2Int(pb, id, next.type, value + notches * step);
        return next.i != value;
    }
    return false;
}

// The parameter a modifier key steps, or -1 unless the last operation can be
// retuned now.
static int RetuneTarget(CaddyWheelKey key, EPoly*& ep) {
    ep = RetuneCandidate();
    if (!ep) return -1;
    std::vector<RetuneRow> rows;
    RetuneRows(ep, g_retune.op, rows);
    for (const RetuneRow& row : rows)
        if (row.key == key) return row.param;
    return -1;
}

static void RunRetuneStep(CaddyWheelKey key, int notches) {
    EPoly* ep = nullptr;
    const int param = RetuneTarget(key, ep);
    RetuneValue next;
    if (param >= 0 && NextRetuneValue(ep->getParamBlock(), (ParamID)param, notches, CaddyTime(), next))
        ApplyRetune((ParamID)param, next);
}

// ── Operation takeover ──────────────────────────────────────────
// Opening the panel takes over an Editable Poly operation still in progress,
// whatever Max shows for it: a caddy or settings dialog is accepted as its OK
// would, and a tool drag is applied with the values it reached. The panel's
// operation group then retunes the result.

// The operation a tool is dragging, or -1. Extrude, bevel, inset and chamfer
// drags hold a super hold from the first click to the last; the outline drag
// is a preview instead.
static int ToolDragOperation(EPoly* ep) {
    const bool dragging = theHold.GetSuperBeginDepth() > 0;
    switch (ep->EpActionGetCommandMode()) {
    case epmode_chamfer_vertex:
    case epmode_chamfer_edge:  return dragging ? epop_chamfer : -1;
    case epmode_extrude_vertex:
    case epmode_extrude_edge:
    case epmode_extrude_face:  return dragging ? epop_extrude : -1;
    case epmode_bevel:         return dragging ? epop_bevel : -1;
    case epmode_inset_face:    return dragging ? epop_inset : -1;
    case epmode_outline: {
        FPValue previewOn;
        ep->Invoke(epfn_preview_on, previewOn);
        return previewOn.b ? epop_outline : -1;
    }
    default:
        return -1;
    }
}

static void TakeOverOperation() {
    Interface* ip = GetCOREInterface();
    EPoly* ep = EditedEPoly();
    IParamBlock2* pb = ep ? ep->getParamBlock() : nullptr;
    if (!ip || !pb) return;
    const TimeValue t = ip->GetTime();
    FPValue result;
    const int dragOp = ToolDragOperation(ep);
    if (dragOp >= 0) {
        // Exiting the tool aborts its drag, which restores the values the drag
        // set; they are put back before the operation is applied with them.
        std::vector<RetuneRow> rows;
        RetuneRows(ep, dragOp, rows);
        std::vector<RetuneValue> reached;
        for (const RetuneRow& row : rows) reached.push_back(ReadRetuneValue(pb, (ParamID)row.param, t));
        ep->Invoke(epfn_exit_command_modes, result);
        for (size_t i = 0; i < rows.size(); ++i) WriteRetuneValue(pb, (ParamID)rows[i].param, t, reached[i]);
        FPParams opParam(1, TYPE_ENUM, dragOp);
        ep->Invoke(epfn_button_op, result, &opParam);
    } else {
        FPValue previewOn;
        ep->Invoke(epfn_preview_on, previewOn);
        if (!previewOn.b) return;
        if (IBaseGrip* grip = ActiveCaddy()) {
            grip->Okay(t);
        } else {
            // A settings dialog: accepting first keeps closing it from cancelling.
            ep->Invoke(epfn_preview_accept, result);
            ep->Invoke(epfn_close_popup_dialog, result);
        }
    }
    RecordRetuneOp(ep);
    ip->RedrawViews(t);
}

// ── Panel operation group ───────────────────────────────────────
// The panel's first group shows the parameters of the operation that can be
// retuned. Every edit undoes the operation and applies it again, so the
// group needs no preview, caddy or dialog and never leaves one open.

static void AddRetuneGroup() {
    g_retuneGroupShown = RetuneGroupSignature();
    EPoly* ep = g_retuneGroupShown.empty() ? nullptr : RetuneCandidate();
    if (!ep) return;
    IParamBlock2* pb = ep->getParamBlock();
    std::vector<RetuneRow> rows;
    GroupHeader gh;
    gh.title = RetuneRows(ep, g_retune.op, rows);
    gh.collapseKey = L"retune:" + gh.title;  // never collapsed or saved
    gh.retune = true;
    gh.startIdx = (int)g_edits.size();
    gh.actionStart = (int)g_actions.size();
    g_actions.push_back({L"\x2717", nullptr, (FunctionID)0, 0});  // remove the operation
    gh.actionCount = 1;
    for (const RetuneRow& row : rows) {
        EditField ef;
        ef.label = row.label;
        ef.pb = pb;
        ef.id = (ParamID)row.param;
        ef.type = (ParamType2)pb->GetParamDef(ef.id).type;
        ef.retune = true;
        g_edits.push_back(std::move(ef));
    }
    gh.count = (int)g_edits.size() - gh.startIdx;
    g_groups.push_back(gh);
}

// The group's ✗ removes the operation, like Ctrl+Z.
static void UndoRetuneOp() {
    Interface* ip = GetCOREInterface();
    if (ip && RetuneCandidate()) ip->ExecuteMAXCommand(MAXCOM_EDIT_UNDO);
}

static IParamBlock2* RetuneRowBlock(const EditField& ef) {
    EPoly* ep = ef.retune ? RetuneCandidate() : nullptr;
    IParamBlock2* pb = ep ? ep->getParamBlock() : nullptr;
    return pb == ef.pb ? pb : nullptr;
}

// Clicks, drags and typing that change a parameter wait for the mouse
// buttons to be released, as Max skips Undo while one is held. Until then the
// row shows the value that will be applied.
struct RetunePending { bool active = false; ParamID id = 0; RetuneValue value = {}; };
static RetunePending g_retunePending;

static void QueueRetuneSet(ParamID id, const RetuneValue& value) {
    g_retunePending.active = true;
    g_retunePending.id = id;
    g_retunePending.value = value;
    if (g_panel) SetTimer(g_panel, kRetuneSetTimerId, 15, nullptr);
    if (g_open) InvalidateRect(g_panel, nullptr, FALSE);
}

static void RunRetuneSet() {
    const bool buttonDown = GetAsyncKeyState(VK_LBUTTON) < 0 ||
        GetAsyncKeyState(VK_RBUTTON) < 0 || GetAsyncKeyState(VK_MBUTTON) < 0;
    if (g_retunePending.active && (buttonDown || g_panelStackEditing)) return;
    KillTimer(g_panel, kRetuneSetTimerId);
    if (!g_retunePending.active) return;
    const RetunePending pending = g_retunePending;
    g_retunePending = RetunePending();
    ApplyRetune(pending.id, pending.value);
}

static bool PendingRetuneValue(const EditField& ef, RetuneValue& value) {
    if (!ef.retune || !g_retunePending.active || g_retunePending.id != ef.id) return false;
    value = g_retunePending.value;
    return true;
}

// The value a row edit starts from: the one waiting to be applied, if any.
static RetuneValue CurrentRetuneValue(IParamBlock2* pb, const EditField& ef) {
    RetuneValue value;
    return PendingRetuneValue(ef, value) ? value : ReadRetuneValue(pb, ef.id, CaddyTime());
}

// Typed values are in degrees for angles, like Max's own spinners.
static void TypeRetuneRow(const EditField& ef, const ParsedParamValue& parsed) {
    IParamBlock2* pb = RetuneRowBlock(ef);
    if (!pb) return;
    RetuneValue value = ReadRetuneValue(pb, ef.id, CaddyTime());
    if (value.type == TYPE_ANGLE) value.f = DegToRad(parsed.real);
    else if (IsFloat(value.type)) value.f = parsed.real;
    else value.i = parsed.integer;
    QueueRetuneSet(ef.id, value);
}

static void WheelRetuneRow(const EditField& ef, float step) {
    IParamBlock2* pb = RetuneRowBlock(ef);
    const int notches = step > 0 ? std::max(1, (int)step) : std::min(-1, (int)step);
    RetuneValue next;
    if (pb && NextRetuneValue(pb, ef.id, notches, CaddyTime(), next)) ApplyRetune(ef.id, next);
}

static void ToggleRetuneRow(const EditField& ef) {
    IParamBlock2* pb = RetuneRowBlock(ef);
    if (!pb) return;
    RetuneValue value = CurrentRetuneValue(pb, ef);
    value.i = value.i ? 0 : 1;
    QueueRetuneSet(ef.id, value);
}

// Right-click resets a parameter to its default, as on Max's spinners.
static void ResetRetuneRow(const EditField& ef) {
    IParamBlock2* pb = RetuneRowBlock(ef);
    if (!pb) return;
    const ParamDef& def = pb->GetParamDef(ef.id);
    RetuneValue value = ReadRetuneValue(pb, ef.id, CaddyTime());
    if (IsFloat(value.type)) value.f = def.def.f;
    else value.i = def.def.i;
    QueueRetuneSet(ef.id, value);
}

// Scrubbing measures from the value at the press, 1% of its size per pixel
// (at least 0.001, or 0.5 degrees for angles), whole numbers every 3 pixels.
struct RetuneScrub { bool active = false; ParamID id = 0; RetuneValue start = {}; int pixels = 0; };
static RetuneScrub g_retuneScrub;

static void BeginRetuneScrub(const EditField& ef) {
    IParamBlock2* pb = RetuneRowBlock(ef);
    g_retuneScrub = RetuneScrub();
    if (!pb) return;
    g_retuneScrub.active = true;
    g_retuneScrub.id = ef.id;
    g_retuneScrub.start = CurrentRetuneValue(pb, ef);
}

static bool ScrubRetuneRow(const EditField& ef, int dx, bool shift, bool ctrl) {
    IParamBlock2* pb = RetuneRowBlock(ef);
    if (!pb || !g_retuneScrub.active || g_retuneScrub.id != ef.id) return false;
    g_retuneScrub.pixels += dx;
    const RetuneValue& start = g_retuneScrub.start;
    RetuneValue next = start;
    if (IsFloat(start.type)) {
        const float floor = start.type == TYPE_ANGLE ? DegToRad(0.5f) : 0.001f;
        float scale = std::max(std::fabs(start.f) * 0.01f, floor);
        if (shift) scale *= 10.0f;
        if (ctrl) scale *= 0.1f;
        next.f = ClampPB2Float(pb, ef.id, start.type, start.f + (float)g_retuneScrub.pixels * scale);
    } else if (IsInt(start.type)) {
        next.i = ClampPB2Int(pb, ef.id, start.type,
                             start.i + g_retuneScrub.pixels / 3 * (shift ? 10 : 1));
    } else {
        return false;
    }
    QueueRetuneSet(ef.id, next);
    return IsFloat(start.type) ? next.f != start.f : next.i != start.i;
}

// ── Creation wheel ──────────────────────────────────────────────
// While an object is created from the Create panel, and until another is
// created or the panel changes, Ctrl, Shift or Alt + wheel steps its
// segments, after KeyHydra's defaults. Names are MAXScript properties, which
// cover ParamBlock2 primitives and legacy ones such as Gengon alike.
struct CreateWheelProp { const wchar_t* name; double low, high, step; };
struct CreateWheelClass { Class_ID cid; CreateWheelProp keys[3]; };  // by CaddyWheelKey

static const CreateWheelClass kCreateWheel[] = {
    { Class_ID(BOXOBJ_CLASS_ID, 0),
      {{L"widthsegs", 1, 100, 1}, {L"heightsegs", 1, 100, 1}, {L"lengthsegs", 1, 100, 1}} },
    { PLANE_CLASS_ID,
      {{L"widthsegs", 1, 100, 1}, {}, {L"lengthsegs", 1, 100, 1}} },
    { Class_ID(CYLINDER_CLASS_ID, 0),
      {{L"sides", 3, 100, 1}, {L"heightsegs", 1, 100, 1}, {L"capsegs", 1, 20, 1}} },
    { Class_ID(TUBE_CLASS_ID, 0),
      {{L"sides", 3, 100, 1}, {L"heightsegs", 1, 100, 1}, {L"capsegs", 1, 20, 1}} },
    { Class_ID(SPHERE_CLASS_ID, 0),
      {{L"segs", 4, 200, 1}, {L"hemisphere", 0, 1, 0.05}, {}} },
    { Class_ID(0x49bf599f, 0x35f945ab),  // Gengon (extended primitives)
      {{L"sides", 3, 100, 1}, {L"height_segments", 1, 100, 1}, {}} },
    { Class_ID(NGON_CLASS_ID, 0),
      {{L"nsides", 3, 100, 1}, {}, {}} },
    { Class_ID(POINTHELP_CLASS_ID, 0),
      {{}, {L"size", 0, 1e6, 0.2}, {}} },
};

static ULONG g_createdNode = 0;  // handle of the node created last

static const CreateWheelProp* CreateWheelTarget(CaddyWheelKey key, ULONG& handle) {
    Interface* ip = GetCOREInterface();
    if (!ip || ip->GetCommandPanelTaskMode() != TASK_MODE_CREATE || ip->GetSelNodeCount() != 1)
        return nullptr;
    INode* node = ip->GetSelNode(0);
    Object* ref = node ? node->GetObjectRef() : nullptr;
    Object* base = ref ? ref->FindBaseObject() : nullptr;
    if (!base || node->GetHandle() != g_createdNode) return nullptr;
    for (const CreateWheelClass& entry : kCreateWheel) {
        if (entry.cid != base->ClassID()) continue;
        handle = g_createdNode;
        return entry.keys[key].name ? &entry.keys[key] : nullptr;
    }
    return nullptr;
}

// Counts step by one, decimals by their step or 5% of their size. A value
// already past a limit is never pulled back to it.
static void RunCreateStep(CaddyWheelKey key, int notches) {
    ULONG handle = 0;
    const CreateWheelProp* prop = CreateWheelTarget(key, handle);
    if (!prop) return;
    const std::wstring path =
        L"(maxOps.getNodeByHandle " + std::to_wstring(handle) + L").baseObject." + prop->name;
    FPValue current;
    const std::wstring read = L"try(" + path + L")catch(undefined)";
    if (!ExecuteMAXScriptScript(read.c_str(), MAXScript::ScriptSource::Dynamic, TRUE, &current))
        return;
    const bool isInt = current.type == TYPE_INT;
    if (!isInt && current.type != TYPE_FLOAT) return;
    const double value = isInt ? current.i : current.f;
    const double step = isInt ? prop->step : std::max(prop->step, std::fabs(value) * 0.05);
    double next = value + notches * step;
    if (notches > 0 && next > prop->high) next = std::max(value, prop->high);
    if (notches < 0 && next < prop->low) next = std::min(value, prop->low);
    if (next == value) return;

    wchar_t literal[64];
    if (isInt) swprintf(literal, 64, L"%d", (int)std::lround(next));
    else swprintf(literal, 64, L"%.9g", next);
    const std::wstring write = L"try(" + path + L" = " + literal + L")catch()";
    ExecuteMAXScriptScript(write.c_str(), MAXScript::ScriptSource::Dynamic, TRUE);
    if (Interface* ip = GetCOREInterface()) ip->RedrawViews(ip->GetTime());
}

// Wheel steps run outside the mouse hook, folding fast scrolls together.
enum WheelTarget { kWheelRetune, kWheelCreate };
static bool g_wheelStepPosted = false;
static WheelTarget g_wheelTarget = kWheelRetune;
static CaddyWheelKey g_wheelKey = kWheelCtrl;
static int g_wheelNotches = 0;

static void QueueWheelStep(WheelTarget target, CaddyWheelKey key, int notches) {
    if (target != g_wheelTarget || key != g_wheelKey) g_wheelNotches = 0;
    g_wheelTarget = target;
    g_wheelKey = key;
    g_wheelNotches += notches;
    if (!g_wheelStepPosted && g_panel)
        g_wheelStepPosted = PostMessage(g_panel, WM_FS_WHEEL_STEP, 0, 0) != FALSE;
}

static void RunWheelStep() {
    g_wheelStepPosted = false;
    const int notches = g_wheelNotches;
    g_wheelNotches = 0;
    if (!notches || g_panelStackEditing) return;
    if (g_wheelTarget == kWheelRetune) RunRetuneStep(g_wheelKey, notches);
    else RunCreateStep(g_wheelKey, notches);
}

class RetuneWatcher final : public SingleRefMaker {
public:
    void GetClassName(MSTR& s, bool localized = true) const override {
        UNUSED_PARAM(localized);
        s = _T("FlowStateRetuneWatcher");
    }

    RefResult NotifyRefChanged(const Interval& changeInt, RefTargetHandle hTarget,
                               PartID& partID, RefMessage message, BOOL propagate) override {
        if (message == REFMSG_CHANGE && partID != PART_TM) PostRetuneSettle();
        return SingleRefMaker::NotifyRefChanged(changeInt, hTarget, partID, message, propagate);
    }
};
static RetuneWatcher* g_retuneWatcher = nullptr;

static void WatchRetuneNode() {
    Interface* ip = GetCOREInterface();
    INode* node = ip && ip->GetSelNodeCount() == 1 ? ip->GetSelNode(0) : nullptr;
    if (!g_retuneWatcher) g_retuneWatcher = new RetuneWatcher();
    if (g_retuneWatcher->GetRef() != node) g_retuneWatcher->SetRef(node);
    PostRetuneSettle();
}

static void RetuneNotifyCB(void*, NotifyInfo* info) {
    if (!info) return;
    switch (info->intcode) {
    case NOTIFY_SCENE_UNDO:
    case NOTIFY_SCENE_REDO:
        if (g_retuning) {
            g_retuneUndone = info->intcode == NOTIFY_SCENE_UNDO;
            return;
        }
        // Undo and redo record no puts, so the newest entry changes unseen.
        g_retune = RetuneState();
        PostRetuneSettle();
        return;
    case NOTIFY_NODE_CREATED: {
#if MAX_VERSION_MAJOR >= 27  // typed notification params are 2025+
        INode* node = GetNotifyParam<NOTIFY_NODE_CREATED>(info);
#else
        INode* node = static_cast<INode*>(info->callParam);
#endif
        g_createdNode = node ? node->GetHandle() : 0;
        return;
    }
    case NOTIFY_SYSTEM_PRE_RESET:
    case NOTIFY_SYSTEM_PRE_NEW:
    case NOTIFY_FILE_PRE_OPEN:
        g_retune = RetuneState();
        g_createdNode = 0;
        if (g_retuneWatcher) g_retuneWatcher->SetRef(nullptr);
        return;
    default:
        WatchRetuneNode();
        return;
    }
}

static const int kRetuneNotifications[] = {
    NOTIFY_SELECTIONSET_CHANGED, NOTIFY_MODPANEL_SEL_CHANGED,
    NOTIFY_MODPANEL_SUBOBJECTLEVEL_CHANGED, NOTIFY_SCENE_UNDO, NOTIFY_SCENE_REDO,
    NOTIFY_SYSTEM_PRE_RESET, NOTIFY_SYSTEM_POST_RESET, NOTIFY_SYSTEM_PRE_NEW,
    NOTIFY_SYSTEM_POST_NEW, NOTIFY_FILE_PRE_OPEN, NOTIFY_FILE_POST_OPEN, NOTIFY_NODE_CREATED,
};

static void StartRetune() {
    for (int code : kRetuneNotifications) RegisterNotification(RetuneNotifyCB, nullptr, code);
    WatchRetuneNode();
}

static void StopRetune() {
    for (int code : kRetuneNotifications) UnRegisterNotification(RetuneNotifyCB, nullptr, code);
    if (g_retuneWatcher) {
        g_retuneWatcher->SetRef(nullptr);
        g_retuneWatcher->DeleteThis();
        g_retuneWatcher = nullptr;
    }
    g_retune = RetuneState();
}

static bool HandleModifierWheel(const MOUSEHOOKSTRUCTEX* ms) {
    static bool busy = false;
    static int remainder = 0;
    if (!ms || busy) return false;
    const bool ctrl = GetKeyState(VK_CONTROL) < 0;
    const bool shift = GetKeyState(VK_SHIFT) < 0;
    const bool alt = GetKeyState(VK_MENU) < 0;
    if (ctrl + shift + alt != 1) return false;
    const CaddyWheelKey key = ctrl ? kWheelCtrl : shift ? kWheelShift : kWheelAlt;

    Interface* ip = GetCOREInterface();
    if (!ip || !IsViewportWindow(ip, WindowFromPoint(ms->pt))) return false;
    // An open caddy owns its operation; otherwise the last Editable Poly
    // operation is retuned, or the object being created is edited.
    IBaseGrip* grip = ActiveCaddy();
    IBaseGrip::Type type = IBaseGrip::eInvalid;
    const int item = grip ? CaddyWheelItem(grip, key, type) : -1;
    EPoly* ep = nullptr;
    ULONG created = 0;
    WheelTarget target = kWheelRetune;
    if (item < 0) {
        if (grip) return false;
        if (RetuneTarget(key, ep) < 0) {
            if (!CreateWheelTarget(key, created)) return false;
            target = kWheelCreate;
        }
    }

    // High-resolution wheels send fractions of a notch.
    remainder += (short)HIWORD(ms->mouseData);
    const int notches = remainder / WHEEL_DELTA;
    remainder -= notches * WHEEL_DELTA;
    if (notches != 0 && item >= 0) {
        busy = true;
        StepCaddyItem(grip, item, type, notches);
        busy = false;
    } else if (notches != 0) {
        QueueWheelStep(target, key, notches);
    }
    if (alt) MaskAltMenu();
    return true;
}

// ── Gather params ───────────────────────────────────────────────
static void GatherParams() {
    const ULONG previousNodeHandle = g_nodeHandle;
    const int previousScrollY = g_scrollY;
    g_groups.clear();
    g_edits.clear();
    g_actions.clear();
    g_pb1ValueCache.clear();
    g_nodeName.clear();
    g_nodeHandle = 0;
    g_retuneGroupShown.clear();
    g_ctx = CTX_NONE;
    g_epolyForButtons = nullptr;
    g_splineForButtons = nullptr;
    g_scrollY = 0;

    Interface* ip = GetCOREInterface();
    if (!ip || ip->GetSelNodeCount() == 0) return;
    INode* node = ip->GetSelNode(0);
    if (!node) return;
    const MCHAR* nn = node->GetName();
    g_nodeName = nn ? nn : L"";
    g_nodeHandle = node->GetHandle();
    // Parameter commits and notifications rebuild this list. Keep the current
    // view on the same object; BuildLayout clamps it if the content shrinks.
    if (g_open && g_nodeHandle == previousNodeHandle)
        g_scrollY = previousScrollY;

    Object* obj = node->GetObjectRef();
    if (!obj) return;

    AddRetuneGroup();

    // ── EPoly detection (sub-object buttons and tool tooltip) ──
    if (EPoly* ep = FindEPoly(node)) {
        g_ctx = CTX_EPOLY;
        g_epolyForButtons = (FPInterface*)ep;
    }

    // ── Spline detection — base Editable Spline only (not Edit Spline modifier)
    if (g_ctx == CTX_NONE) {
        SplineShape* ss = FindSplineShape(node);
        if (ss && IsSplineShapeActiveForOps(node, ss)) {
            g_ctx = CTX_SPLINE;
            g_splineForButtons = ss;

            // Spline op values — stored locally, applied via Begin/Move/End
            GroupHeader gh;
            gh.title = L"SplineCmd";
            gh.startIdx = (int)g_edits.size();
            gh.actionStart = (int)g_actions.size();
            g_actions.push_back({L"ATT", nullptr, (FunctionID)ScmAttach, 0});
            g_actions.push_back({L"DET", nullptr, (FunctionID)(kSplineButtonOpBase + SopDetach), 0});
            gh.actionCount = 2;
            for (int si = 0; si < kSpCount; si++) {
                std::wstring key = L"SplineShape:" + std::wstring(kSpLabels[si]);
                if (!g_visEditMode && g_hidden.count(key)) continue;
                EditField ef;
                ef.label = kSpLabels[si];
                ef.key   = key;
                ef.pb    = nullptr;
                ef.id    = (ParamID)(kSpSentinel + si);
                ef.type  = (ParamType2)TYPE_FLOAT;
                g_edits.push_back(ef);
            }
            gh.count = (int)g_edits.size() - gh.startIdx;
            if (gh.count > 0) g_groups.push_back(gh);
        }
    }

    // ── Full modifier stack — everything, no skipping ───────────
    Object* walkObj = node->GetObjectRef();
    std::map<std::wstring, int> modifierOccurrences;
    while (walkObj && walkObj->SuperClassID() == GEN_DERIVOB_CLASS_ID) {
        IDerivedObject* d = static_cast<IDerivedObject*>(walkObj);
        for (int m = 0; m < d->NumModifiers(); m++) {
            Modifier* mod = d->GetModifier(m);
            if (!mod) continue;
            GroupHeader gh;
            MSTR cn; mod->GetClassName(cn, false);
            const MCHAR* p = cn.data();
            gh.title    = (p && p[0]) ? p : L"Modifier";
            // Preserve the existing saved key for the first occurrence. Later
            // copies need independent state; the display title stays unchanged.
            const int occurrence = modifierOccurrences[gh.title]++;
            gh.collapseKey = occurrence > 0
                ? gh.title + L"@" + std::to_wstring(occurrence) : gh.title;
            gh.startIdx = (int)g_edits.size();
            gh.mod      = mod;
            const size_t firstGroup = g_groups.size();
            if (DescribeEntry(mod, gh)) {
                CloseEntryGroups(firstGroup);
                // Every row hidden by the user: no entry, as when the shell lists it.
                if (g_groups.size() == firstGroup + 1 && g_groups[firstGroup].count == 0)
                    g_groups.pop_back();
            } else {
                int tot = 0;
                CollectAllParams(mod, gh.title, tot);
                gh.count = (int)g_edits.size() - gh.startIdx;
                if (gh.count > 0) g_groups.push_back(gh);
            }
        }
        walkObj = d->GetObjRef();
    }

    // ── Base object — everything, including EPoly ───────────────
    if (walkObj) {
        GroupHeader gh;
        MSTR cn; walkObj->GetClassName(cn, false);
        const MCHAR* p = cn.data();
        gh.title    = (p && p[0]) ? p : L"Object";
        gh.startIdx = (int)g_edits.size();
        int tot = 0;
        const size_t firstGroup = g_groups.size();
        const bool described = DescribeEntry(walkObj, gh);
        if (!described) CollectAllParams(walkObj, gh.title, tot);
        // Also collect EPoly-specific param block if present
        EPoly* ep = (EPoly*)walkObj->GetInterface(EPOLY_INTERFACE);
        if (ep) {
            IParamBlock2* epPB = ep->getParamBlock();
            if (epPB) {
                // Check if already collected
                bool found = false;
                for (auto& ef : g_edits)
                    if (ef.pb == epPB) { found = true; break; }
                if (!found) CollectParams(epPB, gh.title, tot);
            }
        }
        if (described) {
            CloseEntryGroups(firstGroup);
            if (g_groups.size() == firstGroup + 1 && g_groups[firstGroup].count == 0)
                g_groups.pop_back();
        } else {
            gh.count = (int)g_edits.size() - gh.startIdx;
            if (gh.count > 0) g_groups.push_back(gh);
        }
    }

    // PB1 enumeration already returns initial values. A few scripted extras
    // are added outside that enumeration, so fill only if any cache entry is
    // still missing before the first paint.
    for (const EditField& ef : g_edits) {
        if (!ef.pb && !ef.msPath.empty() &&
            g_pb1ValueCache.find(PB1CacheKey(ef)) == g_pb1ValueCache.end()) {
            RefreshPB1ValueCache();
            break;
        }
    }

}


// Extract property name from key "ClassName:propName"
static std::wstring PropFromKey(const EditField& ef) {
    size_t sep = ef.key.find(L':');
    return (sep != std::wstring::npos) ? ef.key.substr(sep + 1) : ef.key;
}

static bool IsPB1Field(const EditField& ef) {
    return !ef.pb && !ef.msPath.empty();
}

static void StorePB1Value(const EditField& ef, const std::wstring& raw) {
    if (!IsPB1Field(ef)) return;
    g_pb1ValueCache[PB1CacheKey(ef)] = NormalizePB1DisplayValue(raw, ef.type);
}

static bool RefreshPB1ValueNow(const EditField& ef) {
    if (!IsPB1Field(ef)) return false;
    const std::wstring prop = PropFromKey(ef);
    const std::wstring script = L"try((getProperty " +
        MsFirstSelectedPath(ef.msPath) + L" #" + prop +
        L") as string)catch(\"--\")";
    FPValue result;
    const BOOL ok = ExecuteMAXScriptScript(script.c_str(),
        MAXScript::ScriptSource::Dynamic, TRUE, &result);
    if (!ok || result.type != TYPE_STRING || !result.s) return false;
    StorePB1Value(ef, result.s);
    return true;
}

static void RefreshPB1ValueCache() {
    struct BatchEntry {
        std::wstring cacheKey;
        std::wstring path;
        std::wstring prop;
        ParamType2 type;
    };

    std::vector<BatchEntry> entries;
    std::set<std::wstring> seen;
    auto addField = [&](const EditField& ef) {
        if (!IsPB1Field(ef)) return;
        const std::wstring cacheKey = PB1CacheKey(ef);
        if (!seen.insert(cacheKey).second) return;
        entries.push_back({ cacheKey, MsFirstSelectedPath(ef.msPath),
                            PropFromKey(ef), ef.type });
    };
    for (const EditField& ef : g_edits) addField(ef);
    for (const EditField& ef : g_favEdits) addField(ef);
    if (entries.empty()) return;

    // One MAXScript boundary for every legacy field. Paint and brick refreshes
    // only consume this cache and never execute script themselves.
    std::wstring script = L"(local s=\"\";";
    for (size_t i = 0; i < entries.size(); ++i) {
        const std::wstring index = std::to_wstring(i);
        script += L"try(s+=\"" + index + L"|\"+((getProperty " +
            entries[i].path + L" #" + entries[i].prop +
            L") as string)+\"\\n\")catch(s+=\"" + index + L"|--\\n\");";
    }
    script += L"s)";

    FPValue result;
    const BOOL ok = ExecuteMAXScriptScript(script.c_str(),
        MAXScript::ScriptSource::Dynamic, TRUE, &result);
    if (!ok || result.type != TYPE_STRING || !result.s) return;

    std::wstring data(result.s);
    size_t pos = 0;
    while (pos < data.size()) {
        size_t nl = data.find(L'\n', pos);
        if (nl == std::wstring::npos) nl = data.size();
        const std::wstring line = data.substr(pos, nl - pos);
        pos = nl + 1;
        const size_t sep = line.find(L'|');
        if (sep == std::wstring::npos) continue;
        const int index = _wtoi(line.substr(0, sep).c_str());
        if (index < 0 || index >= (int)entries.size()) continue;
        g_pb1ValueCache[entries[index].cacheKey] =
            NormalizePB1DisplayValue(line.substr(sep + 1), entries[index].type);
    }
}

static bool HasPB1Fields() {
    for (const EditField& ef : g_edits)
        if (IsPB1Field(ef)) return true;
    for (const EditField& ef : g_favEdits)
        if (IsPB1Field(ef)) return true;
    return false;
}

static void UpdatePB1FallbackTimer() {
    if (!g_panel) return;
    KillTimer(g_panel, kPB1FallbackTimerId);
    if (g_open && HasPB1Fields())
        SetTimer(g_panel, kPB1FallbackTimerId, kPB1FallbackMs, nullptr);
}

static void FormatValue(const EditField& ef, TimeValue t, TCHAR* buf, int len) {
    // Operation rows show a value waiting for the mouse release, and angles
    // in degrees, like Max's own spinners.
    RetuneValue pending;
    if (PendingRetuneValue(ef, pending)) {
        if (pending.type == TYPE_ANGLE) swprintf(buf, len, _T("%.4g"), RadToDeg(pending.f));
        else if (IsFloat(pending.type)) swprintf(buf, len, _T("%.4g"), pending.f);
        else if (pending.type == TYPE_BOOL) swprintf(buf, len, _T("%s"), pending.i ? _T("On") : _T("Off"));
        else swprintf(buf, len, _T("%d"), pending.i);
        return;
    }
    if (ef.retune && ef.type == TYPE_ANGLE && ef.pb) {
        swprintf(buf, len, _T("%.4g"), RadToDeg(ef.pb->GetFloat(ef.id, t)));
        return;
    }
    // Spline op values — read from local storage (sentinel-marked IDs)
    if (!ef.pb && (int)ef.id >= kSpSentinel && (int)ef.id < kSpSentinel + kSpCount) {
        swprintf(buf, len, _T("%.4g"), g_splineVals[(int)ef.id - kSpSentinel]);
        return;
    }
    // Legacy PB1 values are populated in a single batched read when the
    // selected node reports a change. Never execute MAXScript from WM_PAINT.
    if (!ef.pb) {
        const auto it = g_pb1ValueCache.find(PB1CacheKey(ef));
        swprintf(buf, len, _T("%s"),
            it != g_pb1ValueCache.end() ? it->second.c_str() : _T("--"));
        return;
    }
    if (ef.kind == kFsRowChoice) {
        // A radio group shows the name of the button that is on.
        const int current = ef.pb->GetInt(ef.id, t);
        for (size_t i = 0; i < ef.choiceValues.size() && i < ef.choiceLabels.size(); ++i) {
            if (ef.choiceValues[i] != current) continue;
            swprintf(buf, len, _T("%s"), ef.choiceLabels[i].c_str());
            return;
        }
    }
    if (IsFloat(ef.type))      swprintf(buf, len, _T("%.4g"), ef.pb->GetFloat(ef.id, t) * DisplayScale(ef));
    else if (ef.type==TYPE_BOOL || ef.kind == kFsRowToggle)
                               swprintf(buf, len, _T("%s"), ef.pb->GetInt(ef.id, t)?_T("On"):_T("Off"));
    else                       swprintf(buf, len, _T("%d"), ef.pb->GetInt(ef.id, t));
}

// A value typed into a row is in the row's display unit: bring it back to the stored one.
static void ToStoredUnit(const EditField& ef, ParsedParamValue& value) {
    if (IsFloat(ef.type)) value.real /= DisplayScale(ef);
}


static void NotifyParamChanged() {
    Interface* ip = GetCOREInterface();
    if (!ip) return;
    for (int ni = 0; ni < ip->GetSelNodeCount(); ++ni) {
        INode* node = ip->GetSelNode(ni);
        if (node) { node->InvalidateWS(); node->NotifyDependents(FOREVER, PART_ALL, REFMSG_CHANGE); }
    }
    ip->RedrawViews(ip->GetTime());
}

// ── Mod search edit subclass ─────────────────────────────────────
static LRESULT CALLBACK ModSearchEditProc(HWND h, UINT m, WPARAM w, LPARAM l,
                                          UINT_PTR, DWORD_PTR) {
    if (m == WM_MOUSEWHEEL) {
        PostMessage(g_panel, m, w, l);
        return 0;
    }
    if (m == WM_KEYDOWN) {
        if (w == VK_RETURN) {
            ExitModSearch(!ApplyModSearchResult());
            GatherParams(); BuildLayout();
            return 0;
        }
        if (w == VK_ESCAPE) { ExitModSearch(true); InvalidateRect(g_panel, nullptr, FALSE); return 0; }
        if (w == VK_DOWN) {
            if (g_modSearchSel < (int)g_modSearchResults.size() - 1) g_modSearchSel++;
            InvalidateRect(g_panel, nullptr, FALSE); return 0;
        }
        if (w == VK_UP) {
            if (g_modSearchSel > 0) g_modSearchSel--;
            InvalidateRect(g_panel, nullptr, FALSE); return 0;
        }
    }
    if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE)) return 0;
    return DefSubclassProc(h, m, w, l);
}

// ── Edit subclass (for the single active edit) ──────────────────
static LRESULT CALLBACK EditProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_KEYDOWN:
        if (wp == VK_RETURN) {
            KillActiveEdit(true);  // apply + destroy
            InvalidateRect(g_panel, nullptr, FALSE);
            return 0;
        }
        if (wp == VK_ESCAPE) {
            KillActiveEdit(false); // discard
            InvalidateRect(g_panel, nullptr, FALSE);
            return 0;
        }
        if (wp == VK_TAB) {
            // Move to next/prev param
            int dir = (GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1;
            int next = g_editParam + dir;
            if (next >= 0 && next < (int)g_edits.size()) {
                KillActiveEdit(true);
                SpawnEditAt(next);
            }
            return 0;
        }
        break;
    case WM_CHAR:
        if (wp == VK_RETURN || wp == VK_ESCAPE) return 0;
        break;
    case WM_MOUSEWHEEL:
        PostMessage(g_panel, msg, wp, lp);
        return 0;
    }
    return CallWindowProc(g_origEdit, h, msg, wp, lp);
}

// ── Favorites edit subclass ──────────────────────────────────────
static LRESULT CALLBACK FavEditProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_panelStackEditing) return CallWindowProc(g_origEdit, h, msg, wp, lp);
    EditField* ef = (EditField*)GetProp(h, _T("WF"));
    switch (msg) {
    case WM_KEYDOWN:
        if (wp == VK_RETURN && ef) {
            TCHAR txt[256]; GetWindowText(h, txt, 256);
            ParsedParamValue value;
            if (!ParseParamText(txt, ef->type, value)) {
                MessageBeep(MB_ICONWARNING);
                SendMessage(h, EM_SETSEL, 0, -1);
                return 0;
            }
            if (!ef->pb && (int)ef->id >= kSpSentinel && (int)ef->id < kSpSentinel + kSpCount) {
                // Spline op favorite — apply via Begin/Move/End
                int idx = (int)ef->id - kSpSentinel;
                g_splineVals[idx] = value.real;
                Interface* ip = GetCOREInterface();
                if (ip && ip->GetSelNodeCount() > 0 && g_splineForButtons &&
                    IsSplineShapeActiveForOps(ip->GetSelNode(0), g_splineForButtons) &&
                    g_splineVals[idx] != 0.0f) {
                    TimeValue t = ip->GetTime();
                    SplineShape* ss = g_splineForButtons;
                    const bool ownHold = !theHold.Holding();
                    if (ownHold) theHold.Begin();
                    ss->SetFCLimit();
                    int spId = idx + kSpSentinel;
                    if (spId == kSpFillet)       { ss->BeginFilletMove(t); ss->FilletMove(t, g_splineVals[idx]); ss->EndFilletMove(t, TRUE); }
                    else if (spId == kSpChamfer) { ss->BeginChamferMove(t); ss->ChamferMove(t, g_splineVals[idx]); ss->EndChamferMove(t, TRUE); }
                    else if (spId == kSpOutline) { ss->BeginOutlineMove(t); ss->OutlineMove(t, g_splineVals[idx]); ss->EndOutlineMove(t, TRUE); }
                    else if (spId == kSpWeld)    { ss->SetEndPointAutoWeldThreshold(g_splineVals[idx]); ss->DoVertWeld(); }
                    if (ownHold) theHold.Accept(_T("Spline Op"));
                    ip->RedrawViews(t);
                }
            } else if (ef->pb) {
                Interface* ip = GetCOREInterface();
                TimeValue t = ip ? ip->GetTime() : 0;
                const bool ownHold = !theHold.Holding();
                if (ownHold) theHold.Begin();
                ToStoredUnit(*ef, value);
                bool changed = SetSelectedPB2Value(*ef, t, value);
                if (ownHold) {
                    if (changed) theHold.Accept(_T("Set Pinned Parameter"));
                    else theHold.Cancel();
                }
            } else {
                std::wstring prop = PropFromKey(*ef);
                const std::wstring& val = value.scriptLiteral;
                std::wstring objPath = MsPerSelectedPath(ef->msPath);
                std::wstring s = L"for obj in " + MsUniqueSelectedNodes(ef->msPath) +
                    L" do try(setProperty (" + objPath +
                    L") #" + prop + L" " + val + L")catch()";
                const bool ownHold = !theHold.Holding();
                if (ownHold) theHold.Begin();
                BOOL ok = ExecuteMAXScriptScript(s.c_str(), MAXScript::ScriptSource::Dynamic);
                if (ownHold) {
                    if (ok) theHold.Accept(_T("Set Pinned Parameter"));
                    else theHold.Cancel();
                }
                if (ok) RefreshPB1ValueNow(*ef);
            }
            NotifyParamChanged();
            InvalidateRect(g_panel, nullptr, FALSE);
            return 0;
        }
        if (wp == VK_ESCAPE) { SetFocus(g_panel); return 0; }
        break;
    case WM_CHAR:
        if (wp == VK_RETURN || wp == VK_ESCAPE) return 0;
        break;
    case WM_MOUSEWHEEL: {
        if (!ef) break;
        float step = (float)GET_WHEEL_DELTA_WPARAM(wp) / 120.0f;
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        bool ctrl  = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        Interface* ip = GetCOREInterface();
        TimeValue t = ip ? ip->GetTime() : 0;
        if (ef->pb) {
            const bool ownHold = !theHold.Holding();
            if (ownHold) theHold.Begin();
            bool changed = AdjustSelectedPB2ByWheel(*ef, t, step, shift, ctrl);
            if (ownHold) {
                if (changed) theHold.Accept(_T("Adjust Pinned Parameter"));
                else theHold.Cancel();
            }
        } else if (!ef->pb && (int)ef->id >= kSpSentinel && (int)ef->id < kSpSentinel + kSpCount) {
            // Spline op favorite — wheel adjust
            int idx = (int)ef->id - kSpSentinel;
            float a = g_splineVals[idx] < 0 ? -g_splineVals[idx] : g_splineVals[idx];
            float sc = a>100.f?10.f:a>10.f?1.f:a>1.f?0.1f:0.01f;
            if (shift) sc *= 10.0f; if (ctrl) sc *= 0.1f;
            g_splineVals[idx] += step * sc;
        } else {
            // PB1 MaxScript path
            std::wstring prop = PropFromKey(*ef);
            std::wstring objPath = MsPerSelectedPath(ef->msPath);
            std::wstring script;
            if (ef->type == (ParamType2)TYPE_BOOL) {
                script = L"for obj in " + MsUniqueSelectedNodes(ef->msPath) +
                    L" do try(local o=" + objPath +
                    L";setProperty o #" + prop + L" (not (getProperty o #" + prop + L")))catch()";
            } else if (IsFloat(ef->type)) {
                script = L"for obj in " + MsUniqueSelectedNodes(ef->msPath) +
                    L" do try(local o=" + objPath +
                    L";local v=getProperty o #" + prop +
                    L";setProperty o #" + prop + L" (v+" +
                    std::to_wstring(step) + L"*(if(abs v)>100 then 10 else if(abs v)>10 then 1 else if(abs v)>1 then 0.1 else 0.01)" +
                    (shift?L"*10":L"") + (ctrl?L"*0.1":L"") + L"))catch()";
            } else {
                int s = (int)step;
                if (shift) s *= 10; if (ctrl && s != 0) s = s>0?1:-1;
                if (s == 0) s = step>0?1:-1;
                script = L"for obj in " + MsUniqueSelectedNodes(ef->msPath) +
                    L" do try(local o=" + objPath +
                    L";local v=getProperty o #" + prop +
                    L";setProperty o #" + prop + L" (v+" + std::to_wstring(s) + L"))catch()";
            }
            const bool ownHold = !theHold.Holding();
            if (ownHold) theHold.Begin();
            BOOL ok = ExecuteMAXScriptScript(script.c_str(), MAXScript::ScriptSource::Dynamic);
            if (ownHold) {
                if (ok) theHold.Accept(_T("Adjust Pinned Parameter"));
                else theHold.Cancel();
            }
            if (ok) RefreshPB1ValueNow(*ef);
        }
        NotifyParamChanged();
        TCHAR buf[64]; FormatValue(*ef, t, buf, 64);
        SetWindowText(h, buf);
        return 0;
    }
    }
    return CallWindowProc(g_origEdit, h, msg, wp, lp);
}

// Fav strip drag state (drag on label area, not on edit controls)
static bool  g_favDragging = false;
static int   g_favDragIdx  = -1;
static int   g_favDragStartX = 0;
static int   g_favDragAccum = 0;
static bool  g_favDragChanged = false;
static bool  g_favBoolToggled = false;
static bool  g_favDragOwnHold = false;

// ── Tool name overlay near cursor ────────────────────────────────
static const TCHAR* GetCommandModeName(int mode) {
    switch (mode) {
    case epmode_extrude_vertex: case epmode_extrude_edge: case epmode_extrude_face: return _T("Extrude");
    case epmode_chamfer_vertex: case epmode_chamfer_edge: return _T("Chamfer");
    case epmode_bevel: return _T("Bevel");
    case epmode_inset_face: return _T("Inset");
    case epmode_outline: return _T("Outline");
    case epmode_cut_vertex: case epmode_cut_edge: case epmode_cut_face: return _T("Cut");
    case epmode_divide_edge: case epmode_divide_face: return _T("Divide");
    case epmode_bridge_border: case epmode_bridge_polygon: case epmode_bridge_edge: return _T("Bridge");
    case epmode_weld: return _T("Weld");
    case epmode_create_vertex: return _T("Create Vertex");
    case epmode_create_edge: return _T("Create Edge");
    case epmode_create_face: return _T("Create Face");
    default: return _T("Tool Active");
    }
}

static LRESULT CALLBACK ToolTipProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(kBg); FillRect(hdc, &rc, bg); DeleteObject(bg);
        HPEN bp = CreatePen(PS_SOLID, 1, kAccent);
        HPEN oldP = (HPEN)SelectObject(hdc, bp);
        HBRUSH oldB = (HBRUSH)SelectObject(hdc, (HBRUSH)GetStockObject(NULL_BRUSH));
        Rectangle(hdc, 0, 0, rc.right, rc.bottom);
        SetBkMode(hdc, TRANSPARENT); SetTextColor(hdc, kAccent);
        HFONT oldF = (HFONT)SelectObject(hdc, g_fontBold);
        TCHAR txt[64]; GetWindowText(hwnd, txt, 64);
        RECT tr = { UiPx(6), UiPx(3), rc.right - UiPx(6), rc.bottom };
        DrawText(hdc, txt, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdc, oldF);
        SelectObject(hdc, oldB);
        SelectObject(hdc, oldP);
        DeleteObject(bp);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_ERASEBKGND: return 1;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

static void UpdateToolTip() {
    if (!g_open || g_ctx != CTX_EPOLY || !g_epolyForButtons) {
        if (g_toolTip) ShowWindow(g_toolTip, SW_HIDE);
        return;
    }
    FPValue modeVal;
    g_epolyForButtons->Invoke(epfn_get_command_mode, modeVal);
    if (modeVal.i < 0) {
        if (g_toolTip) ShowWindow(g_toolTip, SW_HIDE);
        return;
    }
    const TCHAR* name = GetCommandModeName(modeVal.i);
    if (!g_toolTip) return;

    SetWindowText(g_toolTip, name);
    HDC hdc = GetDC(g_toolTip);
    HFONT oldFont = (HFONT)SelectObject(hdc, g_fontBold);
    SIZE sz; GetTextExtentPoint32(hdc, name, (int)_tcslen(name), &sz);
    SelectObject(hdc, oldFont);
    ReleaseDC(g_toolTip, hdc);

    POINT pt; GetCursorPos(&pt);
    int w = sz.cx + UiPx(16), h = sz.cy + UiPx(8);
    SetWindowPos(g_toolTip, HWND_TOPMOST, pt.x + UiPx(18), pt.y - UiPx(8), w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_toolTip, nullptr, FALSE);
}

// ── Paint helper: draw a vertical button column ─────────────────
// Draw a horizontal button strip
static int BtnStripColumns(int count, int width) {
    return std::max(1, std::min(count, (width - UiPx(4) + kBtnGap) / (kBtnW + kBtnGap)));
}

static RECT BtnStripRect(int index, int count, int width) {
    const int cols = BtnStripColumns(count, width);
    const int bw = (width - UiPx(4) - (cols - 1) * kBtnGap) / cols;
    const int x = UiPx(2) + (index % cols) * (bw + kBtnGap);
    const int y = UiPx(2) + (index / cols) * (kBtnH + kBtnGap);
    return { x, y, x + bw, y + kBtnH };
}

static void DrawBtnStrip(HDC mem, const BtnDef* btns, int count,
                         int activeID, HFONT font, int w, int h) {
    RECT rc = {0, 0, w, h};
    HBRUSH bgBr = CreateSolidBrush(kBg);
    FillRect(mem, &rc, bgBr); DeleteObject(bgBr);
    HPEN penB = CreatePen(PS_SOLID, 1, kBorder);
    HPEN oldP = (HPEN)SelectObject(mem, penB);
    SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, 0, 0, w, h);
    SelectObject(mem, oldP); DeleteObject(penB);

    SetBkMode(mem, TRANSPARENT);
    SelectObject(mem, font);
    for (int i = 0; i < count; i++) {
        RECT br = BtnStripRect(i, count, w);
        bool active = (btns[i].id == activeID);
        bool hover  = (btns[i].id == g_hoverBtn);
        COLORREF bg = active ? kBtnAct : hover ? kBtnHov : kBtnBg;
        HBRUSH bb = CreateSolidBrush(bg); FillRect(mem, &br, bb); DeleteObject(bb);
        SetTextColor(mem, (active || hover) ? RGB(255,255,255) : kLabelClr);
        DrawText(mem, btns[i].label, -1, &br, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

// Hit test for horizontal button strip (local coords)
static int HitBtnStrip(const BtnDef* btns, int count, int stripW, POINT pt) {
    for (int i = 0; i < count; i++) {
        RECT br = BtnStripRect(i, count, stripW);
        if (PtInRect(&br, pt)) return btns[i].id;
    }
    return -1;
}

static int BtnStripW(int count) { return UiPx(4) + count * (kBtnW + kBtnGap) - kBtnGap; }
static int BtnStripH(int count, int width) {
    const int cols = BtnStripColumns(count, width);
    const int rows = (count + cols - 1) / cols;
    return UiPx(4) + rows * kBtnH + (rows - 1) * kBtnGap;
}

static bool IsModifyMode() {
    Interface* ip = GetCOREInterface();
    return ip && ip->GetCommandPanelTaskMode() == TASK_MODE_MODIFY;
}

struct PanelButtonLayout {
    int leftW = 0, leftH = 0, rightW = 0, rightH = 0, height = 0;
};

static PanelButtonLayout PanelButtons(int panelW) {
    PanelButtonLayout layout;
    if (g_ctx != CTX_NONE && g_showSubObj && IsModifyMode()) {
        const int count = g_ctx == CTX_EPOLY ? 5 : 3;
        layout.leftW = std::min(panelW, BtnStripW(count));
        layout.leftH = BtnStripH(count, layout.leftW);
    }
    if (!g_quickMods.empty()) {
        const int count = (int)g_quickMods.size();
        layout.rightW = std::min(panelW, BtnStripW(count));
        layout.rightH = BtnStripH(count, layout.rightW);
    }
    layout.height = std::max(layout.leftH, layout.rightH);
    if (layout.leftW && layout.rightW && layout.leftW + layout.rightW + kSideGap > panelW)
        layout.height = layout.leftH + kSideGap + layout.rightH;
    return layout;
}

static void PositionBtnStrips() {
    if (!g_panel || !g_open) return;
    RECT pr; GetWindowRect(g_panel, &pr);
    const auto layout = PanelButtons(pr.right - pr.left);
    UINT flags = SWP_NOACTIVATE | (g_freshOpen ? 0 : SWP_SHOWWINDOW);
    if (layout.rightW) {
        SetWindowPos(g_btnRight, HWND_TOPMOST, pr.right - layout.rightW,
            pr.top - layout.height - kSideGap, layout.rightW, layout.rightH, flags);
        InvalidateRect(g_btnRight, nullptr, FALSE);
    } else if (g_btnRight) ShowWindow(g_btnRight, SW_HIDE);
    if (layout.leftW) {
        SetWindowPos(g_btnLeft, HWND_TOPMOST, pr.left, pr.top - layout.leftH - kSideGap,
            layout.leftW, layout.leftH, flags);
        InvalidateRect(g_btnLeft, nullptr, FALSE);
    } else if (g_btnLeft) ShowWindow(g_btnLeft, SW_HIDE);
}

// ── Paint helper: draw a button row ─────────────────────────────
static void DrawBtnRow(HDC mem, const BtnDef* btns, int count, int x, int y, int w,
                       int activeID, HFONT font) {
    int bw = (w - (count - 1) * kBtnGap) / count;
    SelectObject(mem, font);
    for (int i = 0; i < count; i++) {
        RECT br = { x + i * (bw + kBtnGap), y, x + i * (bw + kBtnGap) + bw, y + kBtnH };
        COLORREF bg = (btns[i].id == activeID) ? kBtnAct : kBtnBg;
        HBRUSH bb = CreateSolidBrush(bg); FillRect(mem, &br, bb); DeleteObject(bb);
        SetTextColor(mem, (btns[i].id == activeID) ? RGB(255,255,255) : kLabelClr);
        DrawText(mem, btns[i].label, -1, &br, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static RECT GroupActionRect(const GroupHeader& gh, int actionIdx, int headerY, int rightEdge) {
    const int bw = UiPx(34);
    const int gap = UiPx(2);
    int totalW = gh.actionCount * bw + std::max(0, gh.actionCount - 1) * gap;
    int left = rightEdge - totalW;
    int x = left + actionIdx * (bw + gap);
    return { x, headerY + UiPx(2), x + bw, headerY + kLineH - UiPx(3) };
}

static void DrawGroupActions(HDC mem, const GroupHeader& gh, int headerY, int rightEdge) {
    if (gh.actionCount <= 0 || gh.actionStart < 0 ||
        gh.actionStart + gh.actionCount > (int)g_actions.size()) return;

    SelectObject(mem, g_font);
    for (int ai = 0; ai < gh.actionCount; ++ai) {
        const ActionBtn& ab = g_actions[gh.actionStart + ai];
        RECT br = GroupActionRect(gh, ai, headerY, rightEdge);
        bool hover = false; // Header buttons are compact; keep hover state reserved for strip buttons.
        HBRUSH bb = CreateSolidBrush(hover ? kBtnHov : kBtnBg);
        FillRect(mem, &br, bb);
        DeleteObject(bb);
        HPEN pen = CreatePen(PS_SOLID, 1, kBorder);
        HPEN old = (HPEN)SelectObject(mem, pen);
        SelectObject(mem, GetStockObject(NULL_BRUSH));
        Rectangle(mem, br.left, br.top, br.right, br.bottom);
        SelectObject(mem, old);
        DeleteObject(pen);
        SetTextColor(mem, kLabelClr);
        DrawText(mem, ab.label.c_str(), -1, &br, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static int HitGroupAction(const GroupHeader& gh, int headerY, int rightEdge, POINT pt) {
    if (gh.actionCount <= 0 || gh.actionStart < 0 ||
        gh.actionStart + gh.actionCount > (int)g_actions.size()) return -1;
    for (int ai = 0; ai < gh.actionCount; ++ai) {
        RECT br = GroupActionRect(gh, ai, headerY, rightEdge);
        if (PtInRect(&br, pt)) return ai;
    }
    return -1;
}

static int GroupHeaderY(int groupIdx) {
    int found = -99999;
    WalkGroups(g_contentStartY - g_scrollY, [&](int gi, int y) {
        if (gi != groupIdx) return true;
        found = y;
        return false;
    });
    return found;
}

static bool RunSplineHeaderAction(const ActionBtn& action) {
    if (!g_splineForButtons) return false;
    Interface* ip = GetCOREInterface();
    if (!ip || ip->GetSelNodeCount() == 0 ||
        !IsSplineShapeActiveForOps(ip->GetSelNode(0), g_splineForButtons)) {
        ShowOSD(L"Spline command unavailable on current stack item");
        return false;
    }
    ISplineOps* ops = (ISplineOps*)g_splineForButtons->GetInterface(I_SPLINEOPS);
    if (!ops) return false;

    ip->SetCommandPanelTaskMode(TASK_MODE_MODIFY);

    int id = (int)action.fnId;
    if (id >= kSplineButtonOpBase) {
        splineButtonOp op = (splineButtonOp)(id - kSplineButtonOpBase);
        const bool ownHold = !theHold.Holding();
        if (ownHold) theHold.Begin();
        ops->ButtonOp(op);
        if (ownHold) theHold.Accept(_T("Spline Op"));
        if (ip) ip->RedrawViews(ip->GetTime());
    } else {
        ops->StartCommandMode((splineCommandMode)id);
    }
    return true;
}

// ── Paint ───────────────────────────────────────────────────────
static void PaintPanel(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc; GetClientRect(hwnd, &rc);
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    HBITMAP oldBmp = (HBITMAP)SelectObject(mem, bmp);

    // Shared GDI objects — created once, properly cleaned up
    HPEN penBorder = CreatePen(PS_SOLID, 1, kBorder);
    HPEN penAccent = CreatePen(PS_SOLID, 1, kAccent);
    HPEN origPen   = (HPEN)SelectObject(mem, penBorder);
    HFONT origFont = (HFONT)SelectObject(mem, g_fontBold);
    HBRUSH origBr  = (HBRUSH)SelectObject(mem, GetStockObject(NULL_BRUSH));

    // Background
    { HBRUSH b = CreateSolidBrush(kBg); FillRect(mem, &rc, b); DeleteObject(b); }
    // Border
    Rectangle(mem, 0, 0, rc.right, rc.bottom);

    SetBkMode(mem, TRANSPARENT);
    int x = kPad, rEdge = rc.right - kPad;

    // Header
    int y = kPad + UiPx(2);
    // Header text is replaced by the search bar EDIT control

    // UI scale selector
    {
        COLORREF mbg = g_hoverScale ? kBtnHov : kBtnBg;
        HBRUSH mb = CreateSolidBrush(mbg); FillRect(mem, &g_scaleRect, mb); DeleteObject(mb);
        HPEN mp = CreatePen(PS_SOLID, 1, kBorder);
        HPEN mpo = (HPEN)SelectObject(mem, mp);
        SelectObject(mem, GetStockObject(NULL_BRUSH));
        Rectangle(mem, g_scaleRect.left, g_scaleRect.top, g_scaleRect.right, g_scaleRect.bottom);
        SelectObject(mem, mpo); DeleteObject(mp);
        SetTextColor(mem, kValueClr);
        RECT mr = g_scaleRect;
        const std::wstring label = std::to_wstring(g_uiScalePercent) + L"%";
        DrawText(mem, label.c_str(), -1, &mr, DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    }

    // Visibility edit button (eye icon)
    {
        bool hasHidden = !g_hidden.empty();
        COLORREF vbg = g_visEditMode ? kAccent : (g_hoverVisBtn ? kBtnHov : kBtnBg);
        HBRUSH vb = CreateSolidBrush(vbg); FillRect(mem, &g_visBtnRect, vb); DeleteObject(vb);
        HPEN vp = CreatePen(PS_SOLID, 1, kBorder);
        HPEN vpo = (HPEN)SelectObject(mem, vp);
        SelectObject(mem, GetStockObject(NULL_BRUSH));
        Rectangle(mem, g_visBtnRect.left, g_visBtnRect.top, g_visBtnRect.right, g_visBtnRect.bottom);
        SelectObject(mem, vpo); DeleteObject(vp);
        // Show dot when there are hidden params (visual hint)
        SetTextColor(mem, g_visEditMode ? RGB(255,255,255) : (hasHidden ? kAccent : kValueClr));
        RECT vr = g_visBtnRect;
        DrawText(mem, hasHidden ? _T("\u25C9") : _T("\u25CB"), 1, &vr, DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    }

    // Close button
    if (g_hoverClose) {
        HBRUSH hov = CreateSolidBrush(kCloseHov); FillRect(mem, &g_closeRect, hov); DeleteObject(hov);
    }
    SetTextColor(mem, kValueClr);
    RECT cr = g_closeRect;
    DrawText(mem, _T("\u00D7"), 1, &cr, DT_CENTER|DT_VCENTER|DT_SINGLELINE);

    y = g_contentStartY - UiPx(5);
    MoveToEx(mem, x, y, nullptr); LineTo(mem, rEdge, y);
    y += UiPx(4);


    // Rows are drawn by the panel core when one is bound (flowstate/abi.h).
    const FsCoreApi* core = fsshell::Core();
    const FsTheme theme = { (uint32_t)kBg, (uint32_t)kLabelClr, (uint32_t)kValueClr, (uint32_t)kAccent,
                            (uint32_t)kBorder, (uint32_t)kEditBg, (uint32_t)kEditFocus,
                            g_font, g_fontBold, UiPx(100) };

    // Clip to content area
    HRGN clipRgn = CreateRectRgn(0, g_contentStartY, rc.right, rc.bottom - 1);
    SelectClipRgn(mem, clipRgn);

    // ── Modifier search mode ────────────────────────────────────
    if (g_modSearch) {
        SelectObject(mem, g_font);
        int sy = g_contentStartY - g_modSearchScrollY;
        for (int ri = 0; ri < (int)g_modSearchResults.size() && ri < 200; ri++) {
            int idx = g_modSearchResults[ri];
            if (idx < 0 || idx >= (int)g_modCache.size()) continue;
            auto& mc = g_modCache[idx];
            bool sel = (ri == g_modSearchSel);
            if (sel) {
                RECT sr = { 0, sy, rc.right, sy + kLineH };
                HBRUSH selBr = CreateSolidBrush(kAccent);
                FillRect(mem, &sr, selBr); DeleteObject(selBr);
            }
            SetTextColor(mem, sel ? RGB(255,255,255) : kLabelClr);
            RECT labelRect = { x + UiPx(8), sy, rEdge, sy + kLineH };
            DrawText(mem, mc.label.c_str(), -1, &labelRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            sy += kLineH;
        }
        // Skip normal content
        goto paint_done;
    }

    // Groups + params (scrolled)
    y = g_contentStartY - g_scrollY;
    HWND focused = GetFocus();
    for (size_t gi = 0; gi < g_groups.size(); gi++) {
        const auto& gh = g_groups[gi];
        if (IsGroupHidden(gh)) continue;
        if (gi > 0 && !gh.sub) y += kGroupGap;
        bool collapsed = IsGroupCollapsed(gh);
        const int indent = GroupIndent(gh);

        SelectObject(mem, gh.sub ? g_font : g_fontBold);
        bool modEnabled = gh.mod ? gh.mod->IsEnabled() : true;
        bool modActive = false;
        if (gh.mod) modActive = gh.mod->TestAFlag(A_MOD_BEING_EDITED);

        // Title — dim if disabled, accent if active; a rollout's is quieter than its entry's
        COLORREF titleClr = gh.retune ? kAccent
                          : !modEnabled ? RGB(100, 100, 100)
                          : modActive ? kAccent
                          : gh.sub ? kLabelClr
                          : kGroupClr;
        SetTextColor(mem, titleClr);
        std::wstring hdr = gh.retune ? gh.title
            : (collapsed ? L"\x25B8 " : L"\x25BE ") + gh.title;
        if (!modEnabled) hdr += L"  [OFF]";
        int titleRight = rEdge;
        if (gh.mod) titleRight -= UiPx(16) * 4 + UiPx(1) * 3 + UiPx(4);
        else if (gh.actionCount > 0) titleRight = GroupActionRect(gh, 0, y, rEdge).left - UiPx(4);
        RECT titleRect = { x + indent, y, titleRight, y + kLineH };
        DrawText(mem, hdr.c_str(), -1, &titleRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        DrawGroupActions(mem, gh, y, rEdge);

        // Draw [●][▲][▼][×] buttons for modifier groups
        if (gh.mod) {
            int bw = UiPx(16), gap = UiPx(1), bh = kLineH - UiPx(4);
            int bx = rEdge - bw * 4 - gap * 3;
            RECT enR   = { bx,            y + UiPx(2), bx + bw,       y + UiPx(2) + bh };
            RECT upR   = { bx + bw + gap,   y + UiPx(2), bx + bw*2+gap,  y + UiPx(2) + bh };
            RECT dnR   = { bx + bw*2 + gap*2, y + UiPx(2), bx + bw*3+gap*2,  y + UiPx(2) + bh };
            RECT delR  = { bx + bw*3 + gap*3, y + UiPx(2), bx + bw*4+gap*3,  y + UiPx(2) + bh };

            HBRUSH bbg = CreateSolidBrush(kBtnBg);
            FillRect(mem, &enR, bbg); FillRect(mem, &upR, bbg); FillRect(mem, &dnR, bbg);
            DeleteObject(bbg);
            HBRUSH dbg = CreateSolidBrush(RGB(80, 50, 50));
            FillRect(mem, &delR, dbg); DeleteObject(dbg);

            // Enable toggle — filled = on, empty = off
            SetTextColor(mem, modEnabled ? kAccent : RGB(100, 100, 100));
            DrawText(mem, modEnabled ? _T("\u25CF") : _T("\u25CB"), 1, &enR, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SetTextColor(mem, kLabelClr);
            DrawText(mem, _T("\u25B2"), 1, &upR, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            DrawText(mem, _T("\u25BC"), 1, &dnR, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SetTextColor(mem, RGB(200, 100, 100));
            DrawText(mem, _T("\u00D7"), 1, &delR, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        y += kLineH;

        if (!collapsed) {
            Interface* ipv = GetCOREInterface();
            TimeValue tv = ipv ? ipv->GetTime() : 0;
            int editX = rEdge - kEditW;
            for (int fi = gh.startIdx; fi < gh.startIdx + gh.count; fi++) {
                auto& ef = g_edits[fi];
                bool isFav = g_favorites.count(FieldKey(ef)) > 0;
                bool isHover = (fi == g_hoverParam);
                bool isEditing = (fi == g_editParam && g_editHwnd);
                bool isHidden = !ef.retune && g_visEditMode && g_hidden.count(ef.key) > 0;

                if (core) {
                    TCHAR text[64] = _T("");
                    if (!isEditing && !isHidden) FormatValue(ef, tv, text, 64);
                    FsRowPaint row = {};
                    row.dc = mem;
                    row.left = x + indent;  row.top = y;
                    row.right = rEdge;      row.bottom = y + kLineH;
                    row.fieldLeft = editX;  row.fieldTop = y + UiPx(1);
                    row.fieldRight = rEdge; row.fieldBottom = y + kEditH + UiPx(1);
                    row.kind = ef.kind;
                    row.flags = ef.rowFlags;
                    row.state = (isHover ? kFsPaintHover : 0) | (isEditing ? kFsPaintEditing : 0) |
                                (isFav ? kFsPaintFavorite : 0) | (isHidden ? kFsPaintHidden : 0) |
                                ((g_visEditMode && !ef.retune) ? kFsPaintVisibilityMode : 0);
                    row.label = ef.label.c_str();
                    row.value = text;
                    row.on = (ef.kind == kFsRowToggle && ef.pb) ? (ef.pb->GetInt(ef.id, tv) != 0) : 0;
                    row.theme = &theme;
                    int drawn = 0;
                    {
                        fsshell::CoreCall call;
                        drawn = core->paintRow(&row);
                    }
                    if (drawn) { y += kLineH; continue; }
                }

                // In vis edit mode: dim hidden params, show eye indicator
                COLORREF lblClr = isHidden ? RGB(80, 80, 80) : kLabelClr;
                COLORREF valClr = isHidden ? RGB(60, 60, 60) : kValueClr;

                // Label
                SelectObject(mem, g_font);
                if (g_visEditMode && !ef.retune) {
                    // Eye icon: open for visible, closed for hidden
                    SetTextColor(mem, isHidden ? RGB(100, 50, 50) : RGB(50, 100, 50));
                    TextOut(mem, x, y + UiPx(3), isHidden ? _T("\u25CB") : _T("\u25C9"), 1);
                } else if (isFav) {
                    SetTextColor(mem, kAccent); TextOut(mem, x, y + UiPx(3), _T("\u2605"), 1);
                }
                SetTextColor(mem, lblClr);
                RECT labelRect = { x + UiPx(((g_visEditMode && !ef.retune) || isFav) ? 14 : 8), y,
                    editX - UiPx(6), y + kLineH };
                DrawText(mem, ef.label.c_str(), -1, &labelRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

                // Value box (painted, not a child window)
                RECT vr = { editX, y + UiPx(1), rEdge, y + kEditH + UiPx(1) };
                COLORREF vbg = isHidden ? kBg : (isEditing ? kEditFocus : isHover ? kEditFocus : kEditBg);
                HBRUSH vb = CreateSolidBrush(vbg); FillRect(mem, &vr, vb); DeleteObject(vb);
                SelectObject(mem, isHover || isEditing ? penAccent : penBorder);
                if (!isHidden) Rectangle(mem, vr.left - 1, vr.top - 1, vr.right + 1, vr.bottom + 1);

                // Draw value text (skip if active edit control is on top)
                if (!isEditing && !isHidden) {
                    TCHAR buf[64]; FormatValue(ef, tv, buf, 64);
                    SelectObject(mem, g_fontBold);
                    SetTextColor(mem, valClr);
                    DrawText(mem, buf, -1, &vr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }
                y += kLineH;
            }
        }
    }

paint_done:
    SelectClipRgn(mem, nullptr);
    DeleteObject(clipRgn);

    // Restore border pen for scroll indicator frame
    SelectObject(mem, penBorder);

    // Scroll indicator (thin bar on right if scrollable)
    if (g_contentH > g_viewH && g_viewH > 0) {
        int trackH = rc.bottom - g_contentStartY - UiPx(2);
        int thumbH = (g_viewH * trackH) / g_contentH;
        thumbH = std::min(trackH, std::max(thumbH, UiPx(20)));
        int thumbY = g_contentStartY + (g_scrollY * (trackH - thumbH)) / (g_contentH - g_viewH);
        RECT thumb = { rc.right - UiPx(4), thumbY, rc.right - 1, thumbY + thumbH };
        HBRUSH tb = CreateSolidBrush(kAccent); FillRect(mem, &thumb, tb); DeleteObject(tb);
    }

    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);

    // Clean up — deselect all, then delete
    SelectObject(mem, origPen);
    SelectObject(mem, origFont);
    SelectObject(mem, origBr);
    DeleteObject(penBorder);
    DeleteObject(penAccent);
    SelectObject(mem, oldBmp); DeleteObject(bmp); DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

// ── Build / Rebuild layout ──────────────────────────────────────
// ── Single active edit control ───────────────────────────────────
static void KillActiveEdit(bool apply) {
    HWND editHwnd = g_editHwnd;
    int editParam = g_editParam;
    if (!editHwnd) return;

    // Destroying a focused edit can synchronously emit EN_KILLFOCUS. Detach
    // global state first so that notification cannot re-enter and apply twice.
    g_editHwnd = nullptr;
    g_editParam = -1;

    if (apply && editParam >= 0 && editParam < (int)g_edits.size()) {
        TCHAR txt[256]; GetWindowText(editHwnd, txt, 256);
        auto& ef = g_edits[editParam];
        ParsedParamValue value;
        if (!ParseParamText(txt, ef.type, value)) {
            MessageBeep(MB_ICONWARNING);
            DestroyWindow(editHwnd);
            EnableAccelerators();
            return;
        }
        if (ef.retune) {
            TypeRetuneRow(ef, value);
        } else if (!ef.pb && (int)ef.id >= kSpSentinel && (int)ef.id < kSpSentinel + kSpCount) {
            // Spline op values (sentinel-marked IDs)
            int idx = (int)ef.id - kSpSentinel;
            {
                g_splineVals[idx] = value.real;
                // Apply fillet/chamfer/outline
                Interface* ip = GetCOREInterface();
                if (ip && ip->GetSelNodeCount() > 0 && g_splineVals[idx] != 0.0f) {
                    SplineShape* ss = FindSplineShape(ip->GetSelNode(0));
                    if (ss && IsSplineShapeActiveForOps(ip->GetSelNode(0), ss)) {
                        TimeValue t = ip->GetTime();
                        int spId = idx + kSpSentinel;
                        if (spId == kSpFillet || spId == kSpChamfer) ss->SetFCLimit();
                        const bool ownHold = !theHold.Holding();
                        if (ownHold) theHold.Begin();
                        if (spId == kSpFillet)       { ss->BeginFilletMove(t); ss->FilletMove(t, g_splineVals[idx]); ss->EndFilletMove(t, TRUE); }
                        else if (spId == kSpChamfer) { ss->BeginChamferMove(t); ss->ChamferMove(t, g_splineVals[idx]); ss->EndChamferMove(t, TRUE); }
                        else if (spId == kSpOutline) { ss->BeginOutlineMove(t); ss->OutlineMove(t, g_splineVals[idx]); ss->EndOutlineMove(t, TRUE); }
                        else if (spId == kSpWeld)    { ss->SetEndPointAutoWeldThreshold(g_splineVals[idx]); ss->DoVertWeld(); }
                        if (ownHold) theHold.Accept(_T("Spline Op"));
                        ss->NotifyDependents(FOREVER, PART_ALL, REFMSG_CHANGE);
                        ip->RedrawViews(t);
                    }
                }
            }
        } else if (ef.pb) {
            Interface* ip = GetCOREInterface();
            TimeValue t = ip ? ip->GetTime() : 0;
            const bool ownHold = !theHold.Holding();
            if (ownHold) theHold.Begin();
            ToStoredUnit(ef, value);
            const bool changed = SetSelectedPB2Value(ef, t, value);
            if (ownHold) {
                if (changed) theHold.Accept(_T("Set Parameter"));
                else theHold.Cancel();
            }
            NotifyParamChanged();
        } else {
            // MaxScript-based params — apply to all selected
            std::wstring prop = PropFromKey(ef);
            const std::wstring& val = value.scriptLiteral;
            std::wstring objPath = MsPerSelectedPath(ef.msPath);
            std::wstring script = L"for obj in " + MsUniqueSelectedNodes(ef.msPath) +
                L" do try(setProperty (" + objPath + L") #" + prop + L" " + val + L")catch()";
            const bool ownHold = !theHold.Holding();
            if (ownHold) theHold.Begin();
            BOOL ok = ExecuteMAXScriptScript(script.c_str(), MAXScript::ScriptSource::Dynamic);
            if (ownHold) {
                if (ok) theHold.Accept(_T("Set Parameter"));
                else theHold.Cancel();
            }
            if (ok) RefreshPB1ValueNow(ef);
            NotifyParamChanged();
        }
    }
    DestroyWindow(editHwnd);
    EnableAccelerators();
}

static void SpawnEditAt(int paramIdx) {
    KillActiveEdit(true);
    if (paramIdx < 0 || paramIdx >= (int)g_edits.size()) return;
    auto& ef = g_edits[paramIdx];

    RECT wr; GetWindowRect(g_panel, &wr);
    int panelW = wr.right - wr.left;
    int editX = panelW - kPad - kEditW;
    int screenY = ef.logY - g_scrollY;
    if (screenY + kEditH <= g_contentStartY || screenY >= g_contentStartY + g_viewH) return;

    DWORD style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_CENTER;
    g_editHwnd = CreateWindowEx(0, _T("EDIT"), _T(""),
        style, editX, screenY + UiPx(1), kEditW, kEditH,
        g_panel, nullptr, hInstance, nullptr);
    SendMessage(g_editHwnd, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
    if (!g_origEdit) g_origEdit = (WNDPROC)GetWindowLongPtr(g_editHwnd, GWLP_WNDPROC);
    SetWindowLongPtr(g_editHwnd, GWLP_WNDPROC, (LONG_PTR)EditProc);
    SetProp(g_editHwnd, _T("WF"), (HANDLE)&ef);
    g_editParam = paramIdx;

    // Fill with current value
    Interface* ip = GetCOREInterface();
    TimeValue t = ip ? ip->GetTime() : 0;
    if (IsPB1Field(ef)) RefreshPB1ValueNow(ef);
    TCHAR buf[64]; FormatValue(ef, t, buf, 64);
    SetWindowText(g_editHwnd, buf);
    SetFocus(g_editHwnd);
    SendMessage(g_editHwnd, EM_SETSEL, 0, -1);
    DisableAccelerators();
}

// Find which param index is at a screen Y coordinate
static int FindParamAtY(int clickY) {
    for (size_t i = 0; i < g_edits.size(); i++) {
        int screenY = g_edits[i].logY - g_scrollY;
        if (clickY >= screenY && clickY < screenY + kLineH) return (int)i;
    }
    return -1;
}

// The same grid calculation is used for edit windows, labels and hit testing.
static int FavColumns(int width) {
    return std::max(1, (width - UiPx(8) + kFavGap) / (kFavCellW + kFavGap));
}

static int FavStripHeight(int width) {
    if (g_favEdits.empty()) return 0;
    const int cols = FavColumns(width);
    const int rows = ((int)g_favEdits.size() + cols - 1) / cols;
    return UiPx(8) + rows * kFavCellH + (rows - 1) * kFavGap;
}

// Keep the header, two content rows and the active companions reachable.
// Use conservative font bounds here; actual rows are measured when fonts change.
static int MaxPanelScaleForMonitor(UINT dpi) {
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfo(MonitorFromWindow(g_panel, MONITOR_DEFAULTTONEAREST), &mi);
    const int screenW = mi.rcWork.right - mi.rcWork.left;
    const int screenH = mi.rcWork.bottom - mi.rcWork.top;
    for (int scale = kMaxPanelScale; scale > kMinPanelScale; scale -= 25) {
        auto px = [dpi, scale](int dip) { return (dip * (int)dpi * scale + 9599) / 9600; };
        const int width = px(320);
        if (width > screenW) continue;
        const int favCount = (int)g_favEdits.size();
        const int favCols = std::max(1, (width - px(8) + px(3)) / (px(72) + px(3)));
        const int favRows = (favCount + favCols - 1) / favCols;
        const int favH = favRows ? px(12) + favRows * px(42) + (favRows - 1) * px(3) : 0;
        const int quickCount = (int)g_quickMods.size();
        const int quickCols = std::max(1, (width - px(4) + px(2)) / (px(30) + px(2)));
        const int quickRows = (quickCount + quickCols - 1) / quickCols;
        int buttonH = quickRows ? px(8) + quickRows * px(22) + (quickRows - 1) * px(2) : 0;
        if (g_showSubObj && g_ctx != CTX_NONE && IsModifyMode()) buttonH += px(30);
        if (px(116) + favH + buttonH <= screenH) return scale;
    }
    return kMinPanelScale;
}

static void ClampModSearchScroll() {
    g_modSearchScrollY = std::clamp(g_modSearchScrollY, 0,
        std::max(0, std::min(200, (int)g_modSearchResults.size()) * kLineH - g_viewH));
}

// Re-filters an open search after the stack item or stack changed, keeping the
// highlighted modifier when it can still be inserted.
static void RefreshModSearchForStack() {
    if (!g_modSearch || !g_modSearchEdit) return;
    const int selIdx = (g_modSearchSel >= 0 && g_modSearchSel < (int)g_modSearchResults.size())
        ? g_modSearchResults[g_modSearchSel] : -1;
    const int scrollY = g_modSearchScrollY;
    RefreshModSearchValidity();
    TCHAR buf[256]; GetWindowText(g_modSearchEdit, buf, 256);
    FilterModSearch(buf);
    auto it = std::find(g_modSearchResults.begin(), g_modSearchResults.end(), selIdx);
    if (it != g_modSearchResults.end()) {
        g_modSearchSel = (int)(it - g_modSearchResults.begin());
        g_modSearchScrollY = scrollY;
        ClampModSearchScroll();
    }
    InvalidateRect(g_panel, nullptr, FALSE);
}

static void BuildLayout(bool preserveEdit) {
    PanelDpiScope dpiScope;
    const int scaleLimit = MaxPanelScaleForMonitor(g_panelDpi);
    if (!g_scalingPanel && g_panelScalePercent > scaleLimit) {
        g_panelScalePercent = scaleLimit;
        if (RefreshPanelScale(g_panelDpi)) { SaveSettings(); return; }
    }
    bool isVisible = IsWindowVisible(g_panel) && !g_freshOpen;
    if (isVisible) SendMessage(g_panel, WM_SETREDRAW, FALSE, 0);
    if (!g_freshOpen) {
        RECT cur; GetWindowRect(g_panel, &cur);
        if (cur.right - cur.left > 1) g_panelPos = { cur.left, cur.top };
    }
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfo(g_freshOpen ? MonitorFromPoint(g_panelPos, MONITOR_DEFAULTTONEAREST) :
        MonitorFromWindow(g_panel, MONITOR_DEFAULTTONEAREST), &mi);
    const int screenW = mi.rcWork.right - mi.rcWork.left;
    const int screenH = mi.rcWork.bottom - mi.rcWork.top;

    HDC hdc = GetDC(g_panel);
    HFONT oldFont = (HFONT)SelectObject(hdc, g_font);
    int maxLbl = 0;
    for (auto& ef : g_edits) {
        SIZE sz; GetTextExtentPoint32(hdc, ef.label.c_str(), (int)ef.label.length(), &sz);
        maxLbl = std::max(maxLbl, (int)sz.cx);
    }
    SelectObject(hdc, g_fontBold);
    int maxTitle = 0;
    int maxIndent = 0;
    for (auto& gh : g_groups) {
        std::wstring hdr = L"\u25BE " + gh.title;
        SIZE sz; GetTextExtentPoint32(hdc, hdr.c_str(), (int)hdr.length(), &sz);
        const int buttons = gh.mod ? UiPx(16) * 4 + UiPx(1) * 3 :
            gh.actionCount * UiPx(36);
        maxTitle = std::max(maxTitle, (int)sz.cx + buttons + UiPx(8) + GroupIndent(gh));
        maxIndent = std::max(maxIndent, GroupIndent(gh));
    }
    SelectObject(hdc, oldFont);
    ReleaseDC(g_panel, hdc);

    const int contentW = std::max(maxLbl + UiPx(36) + kEditW + maxIndent, maxTitle);
    int panelW = std::clamp(contentW + kPad * 2 + UiPx(8), kMinW, UiPx(500));
    if (g_modSearch) panelW = std::max(panelW, UiPx(360));
    panelW = std::min(panelW, screenW);
    LayoutPanelHeader(panelW);
    g_contentStartY = kPad + kEditH + UiPx(10);

    // The same walk as WalkGroups, placing every field on the way.
    int contentY = g_contentStartY;
    for (size_t gi = 0; gi < g_groups.size(); gi++) {
        auto& gh = g_groups[gi];
        const bool hidden = IsGroupHidden(gh);
        const bool collapsed = hidden || IsGroupCollapsed(gh);
        if (!hidden) {
            if (gi > 0 && !gh.sub) contentY += kGroupGap;
            contentY += kLineH;
        }
        for (int fi = gh.startIdx; fi < gh.startIdx + gh.count; fi++) {
            // Collapsed fields must never hit-test.
            g_edits[fi].logY = collapsed ? -99999 : contentY;
            if (!collapsed) contentY += kLineH;
        }
    }
    g_contentH = contentY - g_contentStartY;

    // Reserve room for companions, then move the whole panel onto the monitor.
    const int buttonH = PanelButtons(panelW).height;
    const int topSpace = buttonH > 0 ? buttonH + kSideGap : 0;
    const int favH = FavStripHeight(panelW);
    const int bottomSpace = favH > 0 ? favH + kSideGap : 0;
    const int maxH = std::max(1, std::min(kMaxPanelH, screenH - topSpace - bottomSpace));
    int panelH = std::max(UiPx(60), g_contentStartY + g_contentH + kPad);
    if (g_modSearch) panelH = std::max(panelH, UiPx(400));
    panelH = std::min(panelH, maxH);
    g_viewH = std::max(0, panelH - g_contentStartY - kPad);
    g_scrollY = std::clamp(g_scrollY, 0, std::max(0, g_contentH - g_viewH));
    if (preserveEdit && g_editHwnd && g_editParam >= 0 && g_editParam < (int)g_edits.size() &&
        g_viewH >= kLineH) {
        const int editTop = g_edits[g_editParam].logY - g_contentStartY;
        if (editTop >= 0) {
            if (editTop < g_scrollY) g_scrollY = editTop;
            else if (editTop + kLineH > g_scrollY + g_viewH)
                g_scrollY = editTop + kLineH - g_viewH;
        }
    }
    ClampModSearchScroll();

    if (!preserveEdit) KillActiveEdit(false);
    g_hoverParam = -1;
    g_panelPos.x = std::clamp((int)g_panelPos.x, (int)mi.rcWork.left, (int)mi.rcWork.right - panelW);
    const int minY = mi.rcWork.top + topSpace;
    const int maxY = std::max(minY, (int)mi.rcWork.bottom - panelH - bottomSpace);
    g_panelPos.y = std::clamp((int)g_panelPos.y, minY, maxY);

    UINT swpFlags = SWP_NOACTIVATE;
    if (!isVisible) swpFlags |= SWP_NOREDRAW;
    SetWindowPos(g_panel, HWND_TOPMOST, g_panelPos.x, g_panelPos.y, panelW, panelH, swpFlags);
    if (g_editHwnd && g_editParam >= 0 && g_editParam < (int)g_edits.size()) {
        const int y = g_edits[g_editParam].logY - g_scrollY;
        SetWindowPos(g_editHwnd, nullptr, panelW - kPad - kEditW, y + UiPx(1),
            kEditW, kEditH, SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(g_editHwnd, y >= g_contentStartY && y + kEditH <= panelH - kPad ? SW_SHOWNA : SW_HIDE);
    }
    if (isVisible) {
        SendMessage(g_panel, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(g_panel, nullptr, FALSE);
    }
    PositionBtnStrips();
}

// ── Button hit test ─────────────────────────────────────────────
static int HitBtnRow(const BtnDef* btns, int count, int rowY, int panelW, POINT pt) {
    int x = kPad, w = panelW - kPad * 2;
    int bw = (w - (count - 1) * kBtnGap) / count;
    if (pt.y < rowY || pt.y >= rowY + kBtnH) return -1;
    for (int i = 0; i < count; i++) {
        int bx = x + i * (bw + kBtnGap);
        if (pt.x >= bx && pt.x < bx + bw) return btns[i].id;
    }
    return -1;
}


// ── Find which param the mouse is over ──────────────────────────

// ── Find which group header the click is on ─────────────────────
static int FindGroupAtY(int clickY) {
    int hit = -1;
    WalkGroups(g_contentStartY - g_scrollY, [&](int gi, int y) {
        if (clickY < y || clickY >= y + kLineH) return true;
        hit = gi;
        return false;
    });
    return hit;
}

// ── Button strip window proc ────────────────────────────────────
static LRESULT CALLBACK BtnStripProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_panelStackEditing) return DefWindowProc(hwnd, msg, wp, lp);
    bool isLeft = (hwnd == g_btnLeft);
    RECT client; GetClientRect(hwnd, &client);
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HBITMAP oldBmp = (HBITMAP)SelectObject(mem, bmp);

        int curLevel = 0;
        Interface* ip = GetCOREInterface();
        if (ip) curLevel = ip->GetSubObjectLevel();

        // Only left strip (sub-object toggles)
        if (isLeft) {
            if (g_ctx == CTX_EPOLY)  DrawBtnStrip(mem, kEPolySubObj, 5, curLevel, g_font, rc.right, rc.bottom);
            if (g_ctx == CTX_SPLINE) DrawBtnStrip(mem, kSplineSubObj, 3, curLevel, g_font, rc.right, rc.bottom);
        } else {
            // Right strip (quick access modifiers)
            if (!g_quickMods.empty()) {
                std::vector<BtnDef> qBtns;
                for (int i = 0; i < (int)g_quickMods.size(); ++i) {
                    qBtns.push_back({g_quickMods[i].shortLabel.c_str(), i});
                }
                DrawBtnStrip(mem, qBtns.data(), (int)qBtns.size(), -1, g_font, rc.right, rc.bottom);
            }
        }

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldBmp); DeleteObject(bmp); DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;

    case WM_LBUTTONDOWN: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (isLeft) {
            int hit = -1;
            if (g_ctx == CTX_EPOLY)  hit = HitBtnStrip(kEPolySubObj, 5, client.right, pt);
            if (g_ctx == CTX_SPLINE) hit = HitBtnStrip(kSplineSubObj, 3, client.right, pt);
            if (hit >= 0 && IsModifyMode()) {
                Interface* ip = GetCOREInterface();
                if (ip) ip->SetSubObjectLevel(ip->GetSubObjectLevel() == hit ? 0 : hit);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        } else {
            int count = (int)g_quickMods.size();
            if (count > 0) {
                int hit = -1;
                std::vector<BtnDef> qBtns;
                for (int i = 0; i < count; ++i) qBtns.push_back({g_quickMods[i].shortLabel.c_str(), i});
                hit = HitBtnStrip(qBtns.data(), count, client.right, pt);
                if (hit >= 0 && hit < count) {
                    const ModCacheEntry* mc = FindModCacheEntry(g_quickMods[hit].internalName);
                    if (!mc) mc = FindModCacheEntry(g_quickMods[hit].label);
                    bool added = mc && AddModifierViaModPanelScript(mc->sid, mc->cid);
                    if (added) {
                        // An open search must not switch the panel back after this add.
                        g_modSearchPrevTaskMode = -1;
                        GatherParams(); BuildLayout();
                    } else {
                        ShowOSD(L"Could not add " + g_quickMods[hit].label);
                    }
                    if (auto* ip = GetCOREInterface()) ip->RedrawViews(ip->GetTime());
                    return 0;
                }
            }
        }
        break;
    }
    case WM_MOUSEMOVE: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int hit = -1;
        if (isLeft) {
            if (g_ctx == CTX_EPOLY)  hit = HitBtnStrip(kEPolySubObj, 5, client.right, pt);
            if (g_ctx == CTX_SPLINE) hit = HitBtnStrip(kSplineSubObj, 3, client.right, pt);
        } else {
            int count = (int)g_quickMods.size();
            if (count > 0) {
                std::vector<BtnDef> qBtns;
                for (int i = 0; i < count; ++i) qBtns.push_back({g_quickMods[i].shortLabel.c_str(), i});
                hit = HitBtnStrip(qBtns.data(), count, client.right, pt);
            }
        }
        if (hit != g_hoverBtn) { g_hoverBtn = hit; InvalidateRect(hwnd, nullptr, FALSE); }
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_hoverBtn != -1) { g_hoverBtn = -1; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

// ── Favorites strip ─────────────────────────────────────────────
static void DestroyFavEdits() {
    for (auto& ef : g_favEdits)
        if (ef.hwnd) { DestroyWindow(ef.hwnd); ef.hwnd = nullptr; }
    g_favEdits.clear();
}

static void LayoutFavoriteEdits() {
    if (!g_favWnd || !g_panel) return;
    RECT pr; GetWindowRect(g_panel, &pr);
    const int cols = FavColumns(pr.right - pr.left);
    for (int i = 0; i < (int)g_favEdits.size(); i++) {
        auto& ef = g_favEdits[i];
        const int x = UiPx(4) + (i % cols) * (kFavCellW + kFavGap);
        const int y = UiPx(4) + (i / cols) * (kFavCellH + kFavGap) + kFavLabelH;
        if (!ef.hwnd) {
            ef.hwnd = CreateWindowEx(0, _T("EDIT"), _T(""),
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_CENTER,
                x, y, kFavCellW, kEditH, g_favWnd, nullptr, hInstance, nullptr);
            if (!g_origEdit) g_origEdit = (WNDPROC)GetWindowLongPtr(ef.hwnd, GWLP_WNDPROC);
            SetWindowLongPtr(ef.hwnd, GWLP_WNDPROC, (LONG_PTR)FavEditProc);
            SetProp(ef.hwnd, _T("WF"), (HANDLE)&ef);
        } else {
            SetWindowPos(ef.hwnd, nullptr, x, y, kFavCellW, kEditH, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        SendMessage(ef.hwnd, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
    }
}

static void BuildFavorites() {
    DestroyFavEdits();
    if (g_favorites.empty() || !g_favWnd) return;

    Interface* ip = GetCOREInterface();
    if (!ip || ip->GetSelNodeCount() == 0) return;
    INode* node = ip->GetSelNode(0);
    if (!node) return;

    // First pass: collect valid favorites into the vector (no HWND yet)
    for (const auto& savedKey : g_favorites) {
        int ordinal = 0;
        const std::wstring key = DecodeFieldKey(savedKey, ordinal);
        if ((int)g_favEdits.size() >= kFavMaxParams) break;
        IParamBlock2* pb = nullptr; ParamID pid = 0; ParamType2 ptype = (ParamType2)0;
        if (FindParam(node, savedKey, pb, pid, ptype)) {
            if (ptype & TYPE_TAB) continue;
            if (!IsFloat(ptype) && !IsInt(ptype) && ptype != TYPE_BOOL) continue;
            size_t sep = key.find(L':');
            std::wstring cls = (sep != std::wstring::npos) ? key.substr(0, sep) : L"";
            std::wstring raw = (sep != std::wstring::npos) ? key.substr(sep + 1) : key;
            // Try to find a pretty label from g_edits first (already formatted)
            std::wstring label;
            for (auto& ge : g_edits) {
                if (FieldKey(ge) == savedKey) { label = ge.label; break; }
            }
            if (label.empty()) label = PrettyLabel(raw, cls);
            EditField ef;
            ef.label = label + (ordinal > 0 ? L" [" + std::to_wstring(ordinal + 1) + L"]" : L"");
            ef.key = key; ef.keyOrdinal = ordinal; ef.pb = pb; ef.id = pid; ef.type = ptype; ef.hwnd = nullptr;
            g_favEdits.push_back(std::move(ef));
        } else {
            // Spline op fallback: keys like "SplineShape:Weld"
            size_t sep = key.find(L':');
            if (sep != std::wstring::npos) {
                std::wstring cls = key.substr(0, sep);
                std::wstring prp = key.substr(sep + 1);
                if ((cls == L"SplineShape" || cls == L"SplineCmd") && g_splineForButtons) {
                    bool found = false;
                    for (int si = 0; si < kSpCount; si++) {
                        if (prp == kSpLabels[si]) {
                            EditField ef;
                            ef.label = kSpLabels[si];
                            ef.key = key; ef.keyOrdinal = ordinal; ef.pb = nullptr;
                            ef.id = (ParamID)(kSpSentinel + si);
                            ef.type = (ParamType2)TYPE_FLOAT; ef.hwnd = nullptr;
                            g_favEdits.push_back(std::move(ef));
                            found = true; break;
                        }
                    }
                    if (found) continue;
                }
            }
            // PB1 fallback: look up key in current g_edits (already built by GatherParams)
            // Match any PB1 entry (pb==nullptr) with matching key
            {
                bool found = false;
                for (auto& ge : g_edits) {
                    if (FieldKey(ge) == savedKey && !ge.pb) {
                        EditField ef;
                        ef.label = ge.label + (ordinal > 0 ? L" [" + std::to_wstring(ordinal + 1) + L"]" : L"");
                        ef.key = key; ef.keyOrdinal = ordinal; ef.pb = nullptr; ef.id = ge.id;
                        ef.type = ge.type; ef.hwnd = nullptr;
                        ef.msPath = MsPathSuffix(ge.msPath);
                        g_favEdits.push_back(std::move(ef));
                        found = true; break;
                    }
                }
                if (found) continue;
            }
        }
    }

    // Disambiguate duplicate labels by adding class prefix
    for (size_t i = 0; i < g_favEdits.size(); i++) {
        bool dup = false;
        for (size_t j = 0; j < g_favEdits.size(); j++)
            if (i != j && g_favEdits[i].label == g_favEdits[j].label) { dup = true; break; }
        if (dup) {
            size_t sep = g_favEdits[i].key.find(L':');
            if (sep != std::wstring::npos)
                g_favEdits[i].label = g_favEdits[i].key.substr(0, sep) + L" \u00B7 " + g_favEdits[i].label;
        }
    }

    LayoutFavoriteEdits();

    // Refresh values
    TimeValue t = ip->GetTime();
    for (auto& ef : g_favEdits) {
        if (!ef.hwnd) continue;
        TCHAR buf[64]; FormatValue(ef, t, buf, 64);
        SetWindowText(ef.hwnd, buf);
    }
}

static void RefreshFavEdits() {
    Interface* ip = GetCOREInterface();
    if (!ip) return;
    TimeValue t = ip->GetTime();
    HWND focused = GetFocus();
    for (auto& ef : g_favEdits) {
        if (!ef.hwnd) continue;
        if (ef.hwnd == focused) continue;
        TCHAR buf[64]; FormatValue(ef, t, buf, 64);
        TCHAR old[64]; GetWindowText(ef.hwnd, old, 64);
        if (_tcscmp(old, buf) != 0) SetWindowText(ef.hwnd, buf);
    }
}

static void PositionFavStrip() {
    if (!g_favWnd || g_favEdits.empty()) {
        if (g_favWnd) ShowWindow(g_favWnd, SW_HIDE);
        return;
    }
    if (!g_open) { ShowWindow(g_favWnd, SW_HIDE); return; }

    RECT pr; GetWindowRect(g_panel, &pr);
    int panelW = (int)(pr.right - pr.left);
    const int w = panelW;
    const int h = FavStripHeight(panelW);
    LayoutFavoriteEdits();
    UINT showFlag = g_freshOpen ? 0 : SWP_SHOWWINDOW;
    SetWindowPos(g_favWnd, HWND_TOPMOST,
        pr.left + (panelW - w) / 2, pr.bottom + kSideGap,
        w, h, SWP_NOACTIVATE | showFlag);
    if (!g_freshOpen) InvalidateRect(g_favWnd, nullptr, FALSE);
}

static void RefreshFavoritesStrip() {
    BuildFavorites();
    if (g_open) BuildLayout(true);
    PositionFavStrip();
    UpdatePB1FallbackTimer();
    if (!g_favWnd) return;

    if (g_favEdits.empty()) {
        ShowWindow(g_favWnd, SW_HIDE);
        return;
    }

    if (!g_freshOpen) {
        ShowWindow(g_favWnd, SW_SHOWNOACTIVATE);
        InvalidateRect(g_favWnd, nullptr, TRUE);
        UpdateWindow(g_favWnd);
    }
}

static void CancelFavDrag() {
    if (!g_favDragging) return;
    HWND capture = GetCapture();
    FinishSplineFakeDrag(false);
    g_favDragging = false;
    g_favDragIdx = -1;
    g_favDragAccum = 0;
    g_favDragChanged = false;
    g_favBoolToggled = false;
    if (capture == g_favWnd) ReleaseCapture();
    if (g_favDragOwnHold && theHold.Holding()) theHold.Cancel();
    g_favDragOwnHold = false;
    HideDragTip();
    SetCursor(LoadCursor(nullptr, IDC_ARROW));
}

static void CancelPanelValueDrag() {
    if (!g_lmbDragging) return;
    HWND capture = GetCapture();
    g_retuneScrub = RetuneScrub();
    FinishSplineFakeDrag(false);
    g_lmbDragging = false;
    g_lmbDragIdx = -1;
    g_lmbDragAccum = 0;
    g_lmbDragMoved = false;
    g_lmbDragChanged = false;
    g_lmbBoolToggled = false;
    if (capture == g_panel) ReleaseCapture();
    if (g_lmbDragOwnHold && theHold.Holding()) theHold.Cancel();
    g_lmbDragOwnHold = false;
    HideDragTip();
}

static HFONT g_fontTiny = nullptr;

static bool RefreshPanelScale(UINT dpi) {
    if (!g_panel || g_scalingPanel) return false;
    if (!dpi) dpi = USER_DEFAULT_SCREEN_DPI;
    PanelDpiScope dpiScope;
    const int requestedScale = g_panelScalePercent;
    g_panelScalePercent = std::min(g_panelScalePercent, MaxPanelScaleForMonitor(dpi));
    if (g_font && g_fontBold && g_fontTiny && g_tipFont &&
        g_panelDpi == dpi && g_uiScalePercent == g_panelScalePercent) return true;
    const UINT oldDpi = g_panelDpi;
    const int oldPercent = g_uiScalePercent;
    const int oldLineH = kLineH;
    g_panelDpi = dpi;
    g_uiScalePercent = g_panelScalePercent;

    // Rasterize TrueType outlines at the final pixel size; never stretch text
    // or the paint buffer. Negative heights specify the actual character size.
    auto makeFont = [](int dip, int weight) {
        return CreateFont(-UiPx(dip), 0, 0, 0, weight, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH, _T("Segoe UI"));
    };
    HFONT fonts[] = { makeFont(13, FW_NORMAL), makeFont(15, FW_SEMIBOLD),
        makeFont(9, FW_NORMAL), makeFont(12, FW_NORMAL) };
    for (HFONT font : fonts) {
        if (!font) {
            for (HFONT created : fonts) if (created) DeleteObject(created);
            g_panelDpi = oldDpi;
            g_uiScalePercent = oldPercent;
            return false;
        }
    }

    g_scalingPanel = true;
    CancelPanelValueDrag();
    CancelFavDrag();
    if (g_fade.hwnd == g_panel && (g_fade.fadingIn || g_fade.fadingOut)) {
        KillTimer(g_panel, kFadeTimerId);
        g_fade.fadingIn = g_fade.fadingOut = false;
        FadeSetAlpha(255);
        if (!g_open) ShowWindow(g_panel, SW_HIDE);
    }
    HFONT oldFonts[] = { g_font, g_fontBold, g_fontTiny, g_tipFont };
    g_font = fonts[0]; g_fontBold = fonts[1]; g_fontTiny = fonts[2]; g_tipFont = fonts[3];
    UpdatePanelMetrics();
    // Font hinting rounds ascent/descent independently at fractional scales.
    // Measure the realized font instead of assuming the requested height fits.
    HDC fontDC = GetDC(g_panel);
    HFONT oldFont = (HFONT)SelectObject(fontDC, g_fontBold);
    TEXTMETRIC tm = {};
    if (GetTextMetrics(fontDC, &tm)) {
        kEditH = std::max(kEditH, (int)tm.tmHeight + UiPx(4));
        kBtnH = std::max(kBtnH, (int)tm.tmHeight + UiPx(2));
    }
    SelectObject(fontDC, g_fontTiny);
    if (GetTextMetrics(fontDC, &tm))
        kFavLabelH = std::max(kFavLabelH, (int)tm.tmHeight + UiPx(1));
    SelectObject(fontDC, oldFont);
    ReleaseDC(g_panel, fontDC);
    kLineH = std::max(kLineH, kEditH + UiPx(2));
    kFavCellH = kFavLabelH + kEditH + UiPx(4);
    g_scrollY = MulDiv(g_scrollY, kLineH, oldLineH);
    g_modSearchScrollY = MulDiv(g_modSearchScrollY, kLineH, oldLineH);
    if (g_modSearchEdit) SendMessage(g_modSearchEdit, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
    if (g_editHwnd) SendMessage(g_editHwnd, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
    for (auto& ef : g_favEdits)
        if (ef.hwnd) SendMessage(ef.hwnd, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
    for (HFONT font : oldFonts) if (font) DeleteObject(font);

    if (g_open) {
        BuildLayout(true);
        PositionFavStrip();
        HWND windows[] = { g_panel, g_btnLeft, g_btnRight, g_favWnd, g_toolTip, g_dragTip };
        for (HWND window : windows)
            if (window) RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }
    g_scalingPanel = false;
    if (requestedScale != g_panelScalePercent) SaveSettings();
    return true;
}

static void SetPanelScale(int percent) {
    PanelDpiScope dpiScope;
    percent = std::clamp(percent, kMinPanelScale, kMaxPanelScale);
    if (percent == g_panelScalePercent) return;
    POINT anchor = { (g_scaleRect.left + g_scaleRect.right) / 2, g_scaleRect.top };
    ClientToScreen(g_panel, &anchor);
    const int previous = g_panelScalePercent;
    g_panelScalePercent = percent;
    if (!RefreshPanelScale(GetDpiForWindow(g_panel))) {
        g_panelScalePercent = previous;
        return;
    }
    // Keep the control under the pointer for successive wheel adjustments.
    RECT panel; GetWindowRect(g_panel, &panel);
    POINT newAnchor = { (g_scaleRect.left + g_scaleRect.right) / 2, g_scaleRect.top };
    ClientToScreen(g_panel, &newAnchor);
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfo(MonitorFromWindow(g_panel, MONITOR_DEFAULTTONEAREST), &mi);
    const int x = std::clamp((int)(panel.left + anchor.x - newAnchor.x),
        (int)mi.rcWork.left, (int)mi.rcWork.right - (int)(panel.right - panel.left));
    const int y = std::clamp((int)(panel.top + anchor.y - newAnchor.y),
        (int)mi.rcWork.top, (int)mi.rcWork.bottom - (int)(panel.bottom - panel.top));
    SetWindowPos(g_panel, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    BuildLayout(true);
    SaveSettings();
}

static void ShowScaleMenu() {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenu(menu, MF_STRING | MF_GRAYED, 0, _T("UI scale"));
    AppendMenu(menu, MF_SEPARATOR, 0, nullptr);
    const int scaleLimit = MaxPanelScaleForMonitor(g_panelDpi);
    for (int percent = kMinPanelScale; percent <= kMaxPanelScale; percent += 25) {
        std::wstring label = std::to_wstring(percent) + L"%";
        if (percent == 100) label += L" (default)";
        if (percent > scaleLimit) label += L" (exceeds screen)";
        AppendMenu(menu, MF_STRING | (percent == g_panelScalePercent ? MF_CHECKED : 0),
            percent, label.c_str());
        if (percent > scaleLimit) EnableMenuItem(menu, percent, MF_BYCOMMAND | MF_GRAYED);
    }
    POINT pt = { g_scaleRect.left, g_scaleRect.bottom + UiPx(4) };
    ClientToScreen(g_panel, &pt);
    g_scaleMenuOpen = true;
    const int selected = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN,
        pt.x, pt.y, 0, g_panel, nullptr);
    g_scaleMenuOpen = false;
    DestroyMenu(menu);
    if (selected) SetPanelScale(selected);
    g_hoverScale = false;
    InvalidateRect(g_panel, nullptr, FALSE);
}

static LRESULT CALLBACK FavStripProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_panelStackEditing) return DefWindowProc(hwnd, msg, wp, lp);
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);

        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HBITMAP oldBmp = (HBITMAP)SelectObject(mem, bmp);

        // Background
        HBRUSH b = CreateSolidBrush(kBg); FillRect(mem, &rc, b); DeleteObject(b);
        HPEN p = CreatePen(PS_SOLID, 1, kBorder);
        HPEN op2 = (HPEN)SelectObject(mem, p);
        SelectObject(mem, GetStockObject(NULL_BRUSH));
        Rectangle(mem, 0, 0, rc.right, rc.bottom);
        SelectObject(mem, op2); DeleteObject(p);

        // Tiny labels — brick layout
        if (!g_fontTiny)
            g_fontTiny = CreateFont(-UiPx(9), 0,0,0, FW_NORMAL, 0,0,0, DEFAULT_CHARSET,
                0,0, CLEARTYPE_QUALITY, 0, _T("Segoe UI"));
        SetBkMode(mem, TRANSPARENT);
        SelectObject(mem, g_fontTiny);
        SetTextColor(mem, kAccent);
        int cols = FavColumns((int)rc.right);
        for (int i = 0; i < (int)g_favEdits.size(); i++) {
            int col = i % cols;
            int row = i / cols;
            int cx = UiPx(4) + col * (kFavCellW + kFavGap);
            int cy = UiPx(4) + row * (kFavCellH + kFavGap);
            RECT lr = { cx, cy, cx + kFavCellW, cy + kFavLabelH };
            DrawText(mem, g_favEdits[i].label.c_str(), -1, &lr,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldBmp); DeleteObject(bmp); DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wp;
        HWND eh = (HWND)lp;
        SetTextColor(hdc, kValueClr);
        if (GetFocus() == eh) { SetBkColor(hdc, kEditFocus); return (LRESULT)g_brEditFoc; }
        SetBkColor(hdc, kEditBg);
        return (LRESULT)g_brEdit;
    }
    case WM_COMMAND:
        if (HIWORD(wp) == EN_SETFOCUS) DisableAccelerators();
        if (HIWORD(wp) == EN_KILLFOCUS) {
            EnableAccelerators();
        }
        break;
    // ── Drag scrub on label area (above edit controls) ──────────
    case WM_LBUTTONDOWN: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        RECT rc; GetClientRect(hwnd, &rc);
        int cols = FavColumns((int)rc.right);
        for (int i = 0; i < (int)g_favEdits.size(); i++) {
            int col = i % cols, row = i / cols;
            int cx = UiPx(4) + col * (kFavCellW + kFavGap);
            int cy = UiPx(4) + row * (kFavCellH + kFavGap);
            RECT lr = { cx, cy, cx + kFavCellW, cy + kFavLabelH };
            if (PtInRect(&lr, pt)) {
                g_favDragging = true;
                g_favDragIdx  = i;
                g_favDragStartX = pt.x;
                g_favDragAccum  = 0;
                g_favDragChanged = false;
                g_favBoolToggled = false;
                SetCapture(hwnd);
                g_favDragOwnHold = !theHold.Holding();
                if (g_favDragOwnHold) theHold.Begin();
                SetCursor(LoadCursor(nullptr, IDC_SIZEWE));
                return 0;
            }
        }
        break;
    }
    case WM_MOUSEMOVE: {
        if (!g_favDragging || g_favDragIdx < 0 || g_favDragIdx >= (int)g_favEdits.size()) break;
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int dx = ClampDragDelta(pt.x - g_favDragStartX);
        if (dx == 0) return 0;
        g_favDragStartX = pt.x;
        auto& ef = g_favEdits[g_favDragIdx];
        Interface* ip = GetCOREInterface();
        TimeValue t = ip ? ip->GetTime() : 0;
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        bool ctrl  = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        bool splineFakeDrag = IsSplineValueField(ef);
        if (splineFakeDrag) {
            g_favDragChanged |= UpdateSplineFakeDrag(ef, dx, shift, ctrl);
        } else if (ef.pb) {
            g_favDragChanged |= ScrubSelectedPB2(
                ef, t, dx, g_favDragAccum, g_favBoolToggled, shift, ctrl);
        } else if ((int)ef.id < kSpSentinel || (int)ef.id >= kSpSentinel + kSpCount) {
            // PB1 fallback — mirror the main parameter panel's multi-object scrub.
            std::wstring prop = PropFromKey(ef);
            std::wstring objPath = MsPerSelectedPath(ef.msPath);
            std::wstring script;
            if (ef.type == (ParamType2)TYPE_BOOL) {
                if (!g_favBoolToggled) {
                    script = L"for obj in " + MsUniqueSelectedNodes(ef.msPath) +
                        L" do try(local o=" + objPath +
                        L";setProperty o #" + prop + L" (not (getProperty o #" + prop + L")))catch()";
                    g_favBoolToggled = true;
                }
            } else if (IsFloat(ef.type)) {
                script = L"for obj in " + MsUniqueSelectedNodes(ef.msPath) +
                    L" do try(local o=" + objPath +
                    L";local v=getProperty o #" + prop +
                    L";setProperty o #" + prop + L" (v+" + std::to_wstring((float)dx) +
                    L"*" + MsPB1DragScale(shift, ctrl) + L"))catch()";
            } else if (IsInt(ef.type)) {
                g_favDragAccum += dx;
                int intStep = g_favDragAccum / 3;
                if (intStep != 0) {
                    g_favDragAccum -= intStep * 3;
                    if (shift) intStep *= 10;
                    script = L"for obj in " + MsUniqueSelectedNodes(ef.msPath) +
                        L" do try(local o=" + objPath +
                        L";local v=getProperty o #" + prop +
                        L";setProperty o #" + prop + L" (v+" + std::to_wstring(intStep) + L"))catch()";
                }
            }
            if (!script.empty()) {
                const bool changed = ExecuteMAXScriptScript(
                    script.c_str(), MAXScript::ScriptSource::Dynamic) != FALSE;
                g_favDragChanged |= changed;
                if (changed) RefreshPB1ValueNow(ef);
            }
        }
        if (ip && !splineFakeDrag) {
            for (int ni = 0; ni < ip->GetSelNodeCount(); ni++) {
                INode* nd = ip->GetSelNode(ni);
                if (nd) nd->NotifyDependents(FOREVER, PART_ALL, REFMSG_CHANGE);
            }
            ip->RedrawViews(t);
        }
        RefreshFavEdits();
        // Tooltip
        POINT scr; GetCursorPos(&scr);
        TCHAR buf[64]; FormatValue(ef, t, buf, 64);
        std::wstring tip = ef.label + L": " + buf;
        ShowDragTip(scr, tip);
        return 0;
    }
    case WM_LBUTTONUP: {
        if (!g_favDragging) break;
        bool changed = g_favDragChanged;
        g_favDragging = false;
        g_favDragIdx  = -1;
        ReleaseCapture();
        HideDragTip();
        changed = FinishSplineFakeDrag(changed);
        if (g_favDragOwnHold && theHold.Holding()) {
            if (changed) theHold.Accept(_T("Pin Drag"));
            else theHold.Cancel();
        }
        g_favDragOwnHold = false;
        g_favDragChanged = false;
        g_favBoolToggled = false;
        SetCursor(LoadCursor(nullptr, IDC_ARROW));
        QueuePanelRefresh(PANEL_REFRESH_VALUES);
        return 0;
    }
    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:
        CancelFavDrag();
        return 0;
    case WM_SETCURSOR: {
        // Show resize cursor when hovering label areas
        if (!g_favDragging) {
            POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
            RECT rc; GetClientRect(hwnd, &rc);
            int cols = FavColumns((int)rc.right);
            for (int i = 0; i < (int)g_favEdits.size(); i++) {
                int col = i % cols, row = i / cols;
                int cx = UiPx(4) + col * (kFavCellW + kFavGap);
                int cy = UiPx(4) + row * (kFavCellH + kFavGap);
                RECT lr = { cx, cy, cx + kFavCellW, cy + kFavLabelH };
                if (PtInRect(&lr, pt)) { SetCursor(LoadCursor(nullptr, IDC_SIZEWE)); return TRUE; }
            }
        }
        break;
    }
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

static void ProcessPanelRefresh() {
    g_panelRefreshPosted.store(false, std::memory_order_release);
    // SDK callbacks can pump messages during a stack edit. Keep the pending
    // flags until the complete stack is ready; never inspect the intermediate one.
    if (g_panelStackEditing) return;
    unsigned flags = g_panelRefreshFlags.exchange(0, std::memory_order_acq_rel);
    if (!flags || !g_open) return;

    Interface* ip = GetCOREInterface();
    INode* node = (ip && ip->GetSelNodeCount() > 0) ? ip->GetSelNode(0) : nullptr;
    const MCHAR* nodeName = node ? node->GetName() : nullptr;
    const std::wstring currentName = nodeName ? nodeName : L"";
    if (!node || node->GetHandle() != g_nodeHandle || currentName != g_nodeName) {
        ClosePanel();
        return;
    }

    if (flags & (PANEL_REFRESH_STACK | PANEL_REFRESH_STRUCTURE))
        RefreshModSearchForStack();

    // The operation group comes and goes with the operation that can be
    // retuned; keep it while one of its values is being scrubbed.
    if (!g_retuneScrub.active && RetuneGroupSignature() != g_retuneGroupShown)
        flags |= PANEL_REFRESH_STRUCTURE;

    if (flags & PANEL_REFRESH_STRUCTURE) {
        KillActiveEdit(false);
        CancelPanelValueDrag();
        CancelFavDrag();
        GatherParams();
        BuildLayout();
        RefreshFavoritesStrip();
    } else {
        // Active scrubs maintain the dragged PB1 cache entry directly. Batch
        // the whole legacy set once the drag ends instead of on every pixel.
        if (!g_lmbDragging && !g_favDragging && !s_xb1Dragging)
            RefreshPB1ValueCache();
        PositionBtnStrips();
        InvalidateRect(g_panel, nullptr, FALSE);
        RefreshFavEdits();
    }

    const unsigned pending = g_panelRefreshFlags.load(std::memory_order_acquire);
    if (pending) QueuePanelRefresh(pending);
}

class PanelStackEditScope {
    Interface7* ip_;
    bool holding_ = false;
public:
    explicit PanelStackEditScope(Interface7* ip) : ip_(ip) {
        g_panelStackEditing = true;
        ip_->DisableSceneRedraw();
        ip_->SuspendEditing(1 << TASK_MODE_MODIFY, TRUE);
    }
    ~PanelStackEditScope() {
        // A rejected insertion must restore the original stack, in the same hold.
        if (holding_) theHold.Cancel();
        ip_->SelectedHistoryChanged();
        ip_->ResumeEditing(1 << TASK_MODE_MODIFY, TRUE);
        ip_->EnableSceneRedraw();
        g_panelStackEditing = false;
        QueuePanelRefresh(PANEL_REFRESH_SELECTION | PANEL_REFRESH_STRUCTURE);
        ip_->RedrawViews(ip_->GetTime());
    }
    void Begin() { theHold.Begin(); holding_ = true; }
    void Accept() { theHold.Accept(_T("Move Modifier")); holding_ = false; }
};

static void MovePanelModifier(int index, int direction, Modifier* expectedModifier) {
    Interface7* ip = GetCOREInterface7();
    if (!ip || !g_open || g_panelStackEditing || index < 1 ||
        (direction != -1 && direction != 1) || ip->GetSelNodeCount() == 0) return;
    // Do not take ownership of an in-progress scrub or another tool's undo hold.
    if (theHold.Holding()) return;
    INode* node = ip->GetSelNode(0);
    if (!node || node->GetHandle() != g_nodeHandle) return;

    // Real references keep the original objects alive across remove/insert and
    // any rollback. They are released only after editing has resumed.
    SingleRefMaker keepNode(node), keepStack, keepModifier;
    PanelStackEditScope edit(ip);
    DestroyFavEdits();

    Object* object = node->GetObjectRef();
    int localIndex = index - 1;
    while (object && object->SuperClassID() == GEN_DERIVOB_CLASS_ID) {
        auto* derived = static_cast<IDerivedObject*>(object);
        const int count = derived->NumModifiers();
        if (localIndex >= count) {
            localIndex -= count;
            object = derived->GetObjRef();
            continue;
        }
        Modifier* modifier = derived->GetModifier(localIndex);
        if (!modifier || modifier != expectedModifier) return;
        const int target = localIndex + direction;
        // Crossing a derived-object boundary can edit a shared reference stack
        // on other nodes. Keep the move within this modifier's owning stack.
        if (target < 0 || target >= count) {
            ip->DisplayTempPrompt(_T("Cannot move past the end of this modifier stack or its reference boundary."), 3000);
            return;
        }
        Modifier* adjacent = derived->GetModifier(target);
        if (!adjacent || modifier->SuperClassID() != adjacent->SuperClassID()) return;
        ModContext* context = derived->GetModContext(localIndex);
        if (!context) return;

        keepStack.SetRef(derived);
        keepModifier.SetRef(modifier);
        // The SDK copy constructor clones the gizmo transform, bounds and local
        // data BEFORE removal. AddModifier makes its own copy of this context.
        ModContext savedContext(*context);
        edit.Begin();
        derived->DeleteModifier(localIndex);
        if (derived->NumModifiers() != count - 1) return;
        // Never install the same modifier twice on the node, even temporarily.
        // With the source removed, target is the zero-based insertion index.
        derived->AddModifier(modifier, &savedContext, target);
        if (derived->NumModifiers() != count || derived->GetModifier(target) != modifier) return;
        derived->NotifyDependents(FOREVER, PART_ALL, REFMSG_CHANGE);
        ip->InvalidateObCache(node);
        edit.Accept();
        return;
    }
}

// ── Window proc ─────────────────────────────────────────────────
// A click on a switch flips it and a click on a choice opens its list. False for every other
// row: those take a type-in.
static bool ActivateRow(int idx) {
    if (idx < 0 || idx >= (int)g_edits.size() || g_visEditMode) return false;
    const EditField ef = g_edits[idx];  // a copy: setting the value gathers the rows again
    if (!ef.pb || ef.retune) return false;
    Interface* ip = GetCOREInterface();
    const TimeValue t = ip ? ip->GetTime() : 0;

    ParsedParamValue value;
    if (ef.kind == kFsRowToggle) {
        value.integer = ef.pb->GetInt(ef.id, t) ? 0 : 1;
    } else if (ef.kind == kFsRowChoice && !ef.choiceLabels.empty() &&
               ef.choiceLabels.size() == ef.choiceValues.size()) {
        HMENU menu = CreatePopupMenu();
        if (!menu) return true;
        const int current = ef.pb->GetInt(ef.id, t);
        for (size_t i = 0; i < ef.choiceLabels.size(); ++i)
            AppendMenu(menu, MF_STRING | (ef.choiceValues[i] == current ? MF_CHECKED : 0),
                (UINT_PTR)(i + 1), ef.choiceLabels[i].c_str());
        RECT wr; GetWindowRect(g_panel, &wr);
        const int menuX = wr.right - kPad - kEditW;
        const int menuY = wr.top + ef.logY - g_scrollY + kLineH;
        g_scaleMenuOpen = true;  // the panel stays up while one of its menus is open
        const int picked = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN,
            menuX, menuY, 0, g_panel, nullptr);
        g_scaleMenuOpen = false;
        DestroyMenu(menu);
        if (picked <= 0 || picked > (int)ef.choiceValues.size()) return true;
        value.integer = ef.choiceValues[picked - 1];
    } else {
        return false;
    }

    const bool ownHold = !theHold.Holding();
    if (ownHold) theHold.Begin();
    const bool changed = SetSelectedPB2Value(ef, t, value);
    if (ownHold) {
        if (changed) theHold.Accept(_T("Set Parameter"));
        else theHold.Cancel();
    }
    NotifyParamChanged();
    // What a switch enables shows as rows turning on or off.
    GatherParams(); BuildLayout();
    RefreshFavoritesStrip();
    return true;
}

static LRESULT CALLBACK PanelProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_panelStackEditing && msg != WM_PP_REFRESH &&
        msg != WM_FS_RETUNE_SETTLE && msg != WM_FS_WHEEL_STEP)
        return DefWindowProc(hwnd, msg, wp, lp);
    switch (msg) {
    case WM_PAINT:      PaintPanel(hwnd); return 0;
    case WM_ERASEBKGND: return 1;

    case WM_USER + 101:
        if (g_open) ClosePanel();
        return 0;

    case WM_PP_REFRESH:
        ProcessPanelRefresh();
        return 0;

    case WM_FS_RETUNE_SETTLE:
        SettleRetune();
        return 0;

    case WM_FS_WHEEL_STEP:
        RunWheelStep();
        return 0;

    case WM_PP_GRAB_START:
        if (g_screenGrabState != SCREEN_GRAB_PENDING)
            return 0;
        if (!BeginScreenGrab(g_screenGrabPendingStartPt))
            EndScreenGrab(false);
        return 0;

    case WM_PP_GRAB_END:
        EndScreenGrab(true);
        return 0;

    case WM_DPICHANGED: {
        if (!g_panel || g_scalingPanel) return 0;
        const RECT& suggested = *(const RECT*)lp;
        g_scalingPanel = true;
        SetWindowPos(hwnd, nullptr, suggested.left, suggested.top,
            suggested.right - suggested.left, suggested.bottom - suggested.top,
            SWP_NOZORDER | SWP_NOACTIVATE);
        g_scalingPanel = false;
        RefreshPanelScale(HIWORD(wp));
        if (g_mmDragging) {
            GetCursorPos(&g_mmStart);
            GetWindowRect(hwnd, &g_mmPanelRect);
        }
        return 0;
    }

    case WM_WINDOWPOSCHANGED: {
        if (g_open) {
            RECT rc; GetClientRect(hwnd, &rc);
            LayoutPanelHeader(rc.right);
            PositionBtnStrips(); PositionFavStrip();
        }
        break;
    }

    case WM_SETCURSOR: {
        POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
        if (PtInRect(&g_scaleRect, pt)) {
            SetCursor(LoadCursor(nullptr, IDC_HAND));
            return TRUE;
        }
        break;
    }

    case WM_NCHITTEST: {
        // No HTCAPTION — panel is dragged via middle-mouse only
        return HTCLIENT;
    }

    case WM_LBUTTONDOWN: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        RECT wr; GetWindowRect(hwnd, &wr); int pw = wr.right - wr.left;

        if (PtInRect(&g_closeRect, pt)) { ClosePanel(); return 0; }
        if (PtInRect(&g_visBtnRect, pt)) {
            g_visEditMode = !g_visEditMode;
            GatherParams(); BuildLayout();
            RefreshFavoritesStrip();
            return 0;
        }
        if (PtInRect(&g_scaleRect, pt)) { ShowScaleMenu(); return 0; }

        // Mod search: click on result = apply
        if (g_modSearch && pt.y >= g_contentStartY) {
            int ri = (pt.y - g_contentStartY + g_modSearchScrollY) / kLineH;
            if (ri >= 0 && ri < (int)g_modSearchResults.size()) {
                g_modSearchSel = ri;
                ExitModSearch(!ApplyModSearchResult());
                GatherParams(); BuildLayout();
                RefreshFavoritesStrip();
            }
            return 0;
        }

        // Click anywhere kills active edit
        if (g_editHwnd) { KillActiveEdit(true); InvalidateRect(hwnd, nullptr, FALSE); }

        // Click/drag on value area (skip if on a group header row)
        if (FindGroupAtY(pt.y) < 0) {
            int idx = FindParamAtY(pt.y);
            RECT rc2; GetClientRect(hwnd, &rc2);
            int editX = rc2.right - kPad - kEditW;
            if (idx >= 0 && pt.x >= editX && pt.y >= g_contentStartY) {
                const EditField& clicked = g_edits[idx];
                if (clicked.retune && clicked.type == TYPE_BOOL) {
                    ToggleRetuneRow(clicked);
                } else if (clicked.retune) {
                    // Operation values scrub too; each step retunes the
                    // operation, so no hold is opened. A plain click types.
                    BeginRetuneScrub(clicked);
                    g_lmbDragging = true;
                    g_lmbDragIdx  = idx;
                    g_lmbDragStartX = pt.x;
                    g_lmbDragAccum  = 0;
                    g_lmbDragMoved  = false;
                    g_lmbDragChanged = false;
                    g_lmbBoolToggled = false;
                    g_lmbDragOwnHold = false;
                    SetCapture(hwnd);
                } else if (g_visEditMode) {
                    // Vis edit — just spawn edit, no drag
                    SpawnEditAt(idx);
                } else {
                    // Start drag on value area — if user releases without moving, spawn edit instead
                    g_lmbDragging = true;
                    g_lmbDragIdx  = idx;
                    g_lmbDragStartX = pt.x;
                    g_lmbDragAccum  = 0;
                    g_lmbDragMoved  = false;
                    g_lmbDragChanged = false;
                    g_lmbBoolToggled = false;
                    SetCapture(hwnd);
                    g_lmbDragOwnHold = !theHold.Holding();
                    if (g_lmbDragOwnHold) theHold.Begin();
                }
                return 0;
            }
        }

        // Vis edit mode: click on param toggles its visibility
        if (g_visEditMode) {
            int idx = FindParamAtY(pt.y);
            if (idx >= 0 && idx < (int)g_edits.size() && !g_edits[idx].retune) {
                const std::wstring& key = g_edits[idx].key;
                if (g_hidden.count(key)) g_hidden.erase(key);
                else g_hidden.insert(key);
                SaveSettings();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }

        // Click on group header
        { int gIdx = FindGroupAtY(pt.y);
        if (gIdx >= 0) {
            const GroupHeader& clickedGroup = g_groups[gIdx];
            int headerY = GroupHeaderY(gIdx);
            int actionIdx = HitGroupAction(clickedGroup, headerY, pw - kPad, pt);
            if (clickedGroup.retune) {
                if (actionIdx >= 0) UndoRetuneOp();
                return 0;
            }
            if (actionIdx >= 0) {
                int globalActionIdx = clickedGroup.actionStart + actionIdx;
                if (globalActionIdx >= 0 && globalActionIdx < (int)g_actions.size() &&
                    clickedGroup.title == L"SplineCmd") {
                    if (RunSplineHeaderAction(g_actions[globalActionIdx])) {
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                }
            }
            // [●][▲][▼][×] buttons for modifier groups
            if (g_groups[gIdx].mod) {
                int rEdge2 = pw - kPad;
                int bw = UiPx(16), gap = UiPx(1);
                int bx = rEdge2 - bw * 4 - gap * 3;
                // Find this modifier's 1-based stack index
                auto findModIdx = [&](Modifier* mod) -> int {
                    Interface* ip2 = GetCOREInterface();
                    if (!ip2 || ip2->GetSelNodeCount() == 0) return -1;
                    INode* nd = ip2->GetSelNode(0);
                    Object* ob = nd ? nd->GetObjectRef() : nullptr;
                    int stackOffset = 0;
                    while (ob && ob->SuperClassID() == GEN_DERIVOB_CLASS_ID) {
                        IDerivedObject* dv = static_cast<IDerivedObject*>(ob);
                        for (int mi = 0; mi < dv->NumModifiers(); mi++)
                            if (dv->GetModifier(mi) == mod) return stackOffset + mi + 1;
                        stackOffset += dv->NumModifiers();
                        ob = dv->GetObjRef();
                    }
                    return -1;
                };

                if (pt.x >= bx && pt.x < bx + bw) {
                    // ● Enable/disable toggle
                    Modifier* mod = g_groups[gIdx].mod;
                    if (mod->IsEnabled()) mod->DisableMod(); else mod->EnableMod();
                    Interface* ip3 = GetCOREInterface();
                    if (ip3 && ip3->GetSelNodeCount() > 0) {
                        INode* nd = ip3->GetSelNode(0);
                        if (nd) nd->NotifyDependents(FOREVER, PART_ALL, REFMSG_CHANGE);
                        ip3->RedrawViews(ip3->GetTime());
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (pt.x >= bx + bw + gap && pt.x < bx + bw*2 + gap) {
                    // ▲ Move up
                    int mi = findModIdx(g_groups[gIdx].mod);
                    if (mi > 1) {
                        MovePanelModifier(mi, -1, g_groups[gIdx].mod);
                    }
                    return 0;
                }
                if (pt.x >= bx + bw*2 + gap*2 && pt.x < bx + bw*3 + gap*2) {
                    // ▼ Move down
                    int mi = findModIdx(g_groups[gIdx].mod);
                    if (mi > 0) MovePanelModifier(mi, 1, g_groups[gIdx].mod);
                    return 0;
                }
                if (pt.x >= bx + bw*3 + gap*3) {
                    // × Delete
                    int mi = findModIdx(g_groups[gIdx].mod);
                    if (mi > 0) {
                        std::wstring s = L"deleteModifier $ " + std::to_wstring(mi);
                        ExecuteMAXScriptScript(s.c_str(), MAXScript::ScriptSource::Dynamic);
                        GatherParams(); BuildLayout();
                        RefreshFavoritesStrip();
                        if (auto* ip2 = GetCOREInterface()) ip2->RedrawViews(ip2->GetTime());
                    }
                    return 0;
                }
            }
            // Shift+click on modifier header = toggle enable/disable
            if ((GetKeyState(VK_SHIFT) & 0x8000) && g_groups[gIdx].mod) {
                Modifier* mod = g_groups[gIdx].mod;
                if (mod->IsEnabled()) mod->DisableMod(); else mod->EnableMod();
                Interface* ip3 = GetCOREInterface();
                if (ip3) {
                    INode* nd = ip3->GetSelNode(0);
                    if (nd) nd->NotifyDependents(FOREVER, PART_ALL, REFMSG_CHANGE);
                    ip3->RedrawViews(ip3->GetTime());
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            // Normal collapse toggle — only if click is on the title text
            {
                const GroupHeader toggled = g_groups[gIdx];
                bool collapsed2 = IsGroupCollapsed(toggled);
                std::wstring hdr = (collapsed2 ? L"\x25B8 " : L"\x25BE ") + toggled.title;
                if (toggled.mod && !toggled.mod->IsEnabled()) hdr += L"  [OFF]";
                HDC hdc2 = GetDC(hwnd);
                HFONT oldF2 = (HFONT)SelectObject(hdc2, toggled.sub ? g_font : g_fontBold);
                SIZE sz; GetTextExtentPoint32(hdc2, hdr.c_str(), (int)hdr.length(), &sz);
                SelectObject(hdc2, oldF2);
                ReleaseDC(hwnd, hdc2);
                if (pt.x <= kPad + GroupIndent(toggled) + sz.cx + UiPx(4)) {
                    ToggleGroupCollapsed(toggled);
                    SaveSettings();
                    BuildLayout();
                }
                return 0;
            }
        }}
        break;
    }

    case WM_MBUTTONDOWN: {
        // Middle-mouse drag to move panel
        g_mmDragging = true;
        GetCursorPos(&g_mmStart);
        GetWindowRect(hwnd, &g_mmPanelRect);
        SetCapture(hwnd);
        return 0;
    }
    case WM_MBUTTONUP: {
        if (g_mmDragging) { g_mmDragging = false; ReleaseCapture(); }
        return 0;
    }
    case WM_NCMBUTTONDOWN: {
        // Middle-mouse drag from non-client area
        g_mmDragging = true;
        GetCursorPos(&g_mmStart);
        GetWindowRect(hwnd, &g_mmPanelRect);
        SetCapture(hwnd);
        return 0;
    }

    case WM_RBUTTONDOWN: {
        POINT rpt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (PtInRect(&g_scaleRect, rpt)) { SetPanelScale(100); return 0; }
        if (g_modSearch) return 0;

        // Right-click on param → toggle favorite
        int idx = FindParamAtY(rpt.y);
        if (idx >= 0 && idx < (int)g_edits.size() && g_edits[idx].retune) {
            ResetRetuneRow(g_edits[idx]);
            return 0;
        }
        if (idx >= 0 && idx < (int)g_edits.size()) {
            const std::wstring key = FieldKey(g_edits[idx]);
            // Skip keys with empty class prefix (broken)
            if (key.empty() || key[0] == L':') break;
            if (g_favorites.count(key)) g_favorites.erase(key);
            else g_favorites.insert(key);
            SaveSettings();
            RefreshFavoritesStrip();
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }

    case WM_LBUTTONUP: {
        if (g_lmbDragging) {
            int idx = g_lmbDragIdx;
            bool moved = g_lmbDragMoved;
            bool changed = g_lmbDragChanged;
            g_lmbDragging = false;
            g_lmbDragIdx  = -1;
            ReleaseCapture();
            HideDragTip();
            g_retuneScrub.active = false;
            bool commit = FinishSplineFakeDrag(moved && changed);
            if (commit) {
                if (g_lmbDragOwnHold && theHold.Holding())
                    theHold.Accept(_T("Param Drag"));
                GatherParams(); BuildLayout();
                RefreshFavoritesStrip();
            } else {
                // No drag — treat as click, spawn edit box
                if (g_lmbDragOwnHold && theHold.Holding()) theHold.Cancel();
                if (!moved && idx >= 0 && idx < (int)g_edits.size() && !ActivateRow(idx))
                    SpawnEditAt(idx);
            }
            g_lmbDragOwnHold = false;
            g_lmbDragChanged = false;
            g_lmbBoolToggled = false;
            QueuePanelRefresh(PANEL_REFRESH_VALUES);
        }
        return 0;
    }

    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:
        CancelPanelValueDrag();
        if (g_mmDragging) g_mmDragging = false;
        return 0;

    case WM_MOUSEMOVE: {
        // Left-click param drag → scrub value
        if (g_lmbDragging && g_lmbDragIdx >= 0 && g_lmbDragIdx < (int)g_edits.size()) {
            POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            int dx = ClampDragDelta(pt.x - g_lmbDragStartX);
            // Deadzone: 3px before committing to drag (prevents accidental scrub on click)
            if (!g_lmbDragMoved && (dx > -3 && dx < 3)) return 0;
            if (!g_lmbDragMoved) g_lmbDragMoved = true;
            g_lmbDragStartX = pt.x;
            if (dx != 0) {
                Interface* ip = GetCOREInterface();
                TimeValue t = ip ? ip->GetTime() : 0;
                bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                bool ctrl  = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                EditField& ef = g_edits[g_lmbDragIdx];
                int selCount = ip ? ip->GetSelNodeCount() : 0;
                bool splineFakeDrag = IsSplineValueField(ef);

                if (ef.retune) {
                    g_lmbDragChanged |= ScrubRetuneRow(ef, dx, shift, ctrl);
                } else if (splineFakeDrag) {
                    g_lmbDragChanged |= UpdateSplineFakeDrag(
                        ef, dx, shift, ctrl);
                } else if (ef.pb) {
                    g_lmbDragChanged |= ScrubSelectedPB2(
                        ef, t, dx, g_lmbDragAccum, g_lmbBoolToggled, shift, ctrl);
                } else if (!ef.msPath.empty()) {
                    // PB1 fallback via MaxScript
                    size_t sep = ef.key.find(L':');
                    if (sep != std::wstring::npos) {
                        std::wstring prop = ef.key.substr(sep + 1);
                        std::wstring objPath = MsPerSelectedPath(ef.msPath);
                        std::wstring script;
                        if (ef.type == (ParamType2)TYPE_BOOL) {
                            if (!g_lmbBoolToggled) {
                                script = L"for obj in " + MsUniqueSelectedNodes(ef.msPath) +
                                    L" do try(local o=" + objPath +
                                    L";setProperty o #" + prop + L" (not (getProperty o #" + prop + L")))catch()";
                                g_lmbBoolToggled = true;
                            }
                        } else if (IsFloat(ef.type)) {
                            script = L"for obj in " + MsUniqueSelectedNodes(ef.msPath) +
                                L" do try(local o=" + objPath +
                                L";local v=getProperty o #" + prop +
                                L";setProperty o #" + prop + L" (v+" + std::to_wstring((float)dx) +
                                L"*" + MsPB1DragScale(shift, ctrl) + L"))catch()";
                        } else if (IsInt(ef.type)) {
                            g_lmbDragAccum += dx;
                            int intStep = g_lmbDragAccum / 3;
                            if (intStep != 0) {
                                g_lmbDragAccum -= intStep * 3;
                                if (shift) intStep *= 10;
                                script = L"for obj in " + MsUniqueSelectedNodes(ef.msPath) +
                                    L" do try(local o=" + objPath +
                                    L";local v=getProperty o #" + prop +
                                    L";setProperty o #" + prop + L" (v+" + std::to_wstring(intStep) + L"))catch()";
                            }
                        }
                        if (!script.empty())
                            g_lmbDragChanged |= ExecuteMAXScriptScript(
                                script.c_str(), MAXScript::ScriptSource::Dynamic) != FALSE;
                    }
                }

                if (ip && !splineFakeDrag && !ef.retune) {
                    for (int ni = 0; ni < selCount; ni++) {
                        INode* nd = ip->GetSelNode(ni);
                        if (nd) nd->NotifyDependents(FOREVER, PART_ALL, REFMSG_CHANGE);
                    }
                    ip->RedrawViews(t);
                }

                // Refresh panel display
                InvalidateRect(hwnd, nullptr, FALSE);

                // Show drag tooltip with current value
                POINT scr; GetCursorPos(&scr);
                std::wstring tip = ef.label + L": ";
                if (IsSplineValueField(ef) || ef.retune) {
                    wchar_t buf[64];
                    FormatValue(ef, t, buf, 64);
                    tip += buf;
                } else if (ef.pb) {
                    IParamBlock2* pb = nullptr; ParamID pid = 0; ParamType2 pt2 = (ParamType2)0;
                    if (selCount > 0 && FindParam(ip->GetSelNode(0), FieldKey(ef), pb, pid, pt2)) {
                        if (IsFloat(pt2)) {
                            wchar_t buf[64]; swprintf(buf, 64, L"%.3f", pb->GetFloat(pid, t));
                            tip += buf;
                        } else {
                            tip += std::to_wstring(pb->GetInt(pid, t));
                        }
                    }
                } else if (!ef.msPath.empty()) {
                    RefreshPB1ValueNow(ef);
                    wchar_t buf[64];
                    FormatValue(ef, t, buf, 64);
                    tip += buf;
                }
                ShowDragTip(scr, tip);
            }
            return 0;
        }

        // Middle-mouse panel drag
        if (g_mmDragging) {
            POINT cur; GetCursorPos(&cur);
            SetWindowPos(hwnd, nullptr,
                g_mmPanelRect.left + (cur.x - g_mmStart.x),
                g_mmPanelRect.top + (cur.y - g_mmStart.y),
                0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        bool over = PtInRect(&g_closeRect, pt) != 0;
        if (over != g_hoverClose) { g_hoverClose = over; InvalidateRect(hwnd, &g_closeRect, FALSE); }
        bool overScale = PtInRect(&g_scaleRect, pt) != 0;
        if (overScale != g_hoverScale) { g_hoverScale = overScale; InvalidateRect(hwnd, &g_scaleRect, FALSE); }
        bool overVis = PtInRect(&g_visBtnRect, pt) != 0;
        if (overVis != g_hoverVisBtn) { g_hoverVisBtn = overVis; InvalidateRect(hwnd, &g_visBtnRect, FALSE); }
        // Track hovered param for highlight + wheel (not during search)
        if (!g_modSearch) {
            RECT rc2; GetClientRect(hwnd, &rc2);
            int newHover = -1;
            if (pt.x >= (int)(rc2.right - kPad - kEditW) && pt.y >= g_contentStartY)
                newHover = FindParamAtY(pt.y);
            if (newHover != g_hoverParam) { g_hoverParam = newHover; InvalidateRect(hwnd, nullptr, FALSE); }
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_hoverClose) { g_hoverClose = false; InvalidateRect(hwnd, &g_closeRect, FALSE); }
        if (g_hoverScale) { g_hoverScale = false; InvalidateRect(hwnd, &g_scaleRect, FALSE); }
        if (g_hoverVisBtn) { g_hoverVisBtn = false; InvalidateRect(hwnd, &g_visBtnRect, FALSE); }
        if (g_hoverParam >= 0) { g_hoverParam = -1; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;

    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wp;
        HWND eh = (HWND)lp;
        SetTextColor(hdc, kValueClr);
        if (GetFocus() == eh) { SetBkColor(hdc, kEditFocus); return (LRESULT)g_brEditFoc; }
        SetBkColor(hdc, kEditBg);
        return (LRESULT)g_brEdit;
    }

    case WM_COMMAND:
        if ((HWND)lp == g_modSearchEdit) {
            if (HIWORD(wp) == EN_CHANGE) UpdateModSearch();
            if (HIWORD(wp) == EN_SETFOCUS) DisableAccelerators();
            if (HIWORD(wp) == EN_KILLFOCUS) EnableAccelerators();
            break;
        }
        if (HIWORD(wp) == EN_KILLFOCUS && (HWND)lp == g_editHwnd) {
            KillActiveEdit(true);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        break;

    case WM_MOUSEWHEEL: {
        POINT wheelPt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(hwnd, &wheelPt);
        if (PtInRect(&g_scaleRect, wheelPt)) {
            static int scaleWheelRemainder = 0;
            scaleWheelRemainder += GET_WHEEL_DELTA_WPARAM(wp);
            const int steps = scaleWheelRemainder / WHEEL_DELTA;
            scaleWheelRemainder %= WHEEL_DELTA;
            if (steps) SetPanelScale(g_panelScalePercent + steps * 25);
            return 0;
        }
        // In search mode, scroll results
        if (g_modSearch) {
            RECT rcS; GetClientRect(hwnd, &rcS);
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            g_modSearchScrollY -= delta / 120 * kLineH;
            int maxScr = (int)g_modSearchResults.size() * kLineH - (rcS.bottom - g_contentStartY);
            if (maxScr < 0) maxScr = 0;
            if (g_modSearchScrollY < 0) g_modSearchScrollY = 0;
            if (g_modSearchScrollY > maxScr) g_modSearchScrollY = maxScr;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        POINT mp; GetCursorPos(&mp); ScreenToClient(hwnd, &mp);
        RECT rcw; GetClientRect(hwnd, &rcw);
        int hoverIdx = FindParamAtY(mp.y);

        // Hover over a value → wheel adjusts the value
        if (hoverIdx >= 0 && mp.x >= (int)(rcw.right - kPad - kEditW) && !g_editHwnd) {
            auto& ef = g_edits[hoverIdx];
            float step = (float)GET_WHEEL_DELTA_WPARAM(wp) / 120.0f;
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            bool ctrl  = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            Interface* ip = GetCOREInterface();
            TimeValue t = ip ? ip->GetTime() : 0;

            if (ef.retune) {
                WheelRetuneRow(ef, step);
            } else if (!ef.pb && (int)ef.id >= kSpSentinel && (int)ef.id < kSpSentinel + kSpCount) {
                // Spline op values (sentinel-marked)
                int idx = (int)ef.id - kSpSentinel;
                {
                    float a = g_splineVals[idx] < 0 ? -g_splineVals[idx] : g_splineVals[idx];
                    float sc = a>100.f?10.f:a>10.f?1.f:a>1.f?0.1f:0.01f;
                    if (shift) sc *= 10.0f; if (ctrl) sc *= 0.1f;
                    g_splineVals[idx] += step * sc;
                }
            } else if (ef.pb && ip) {
                const bool ownHold = !theHold.Holding();
                if (ownHold) theHold.Begin();
                const bool changed = AdjustSelectedPB2ByWheel(ef, t, step, shift, ctrl);
                if (ownHold) {
                    if (changed) theHold.Accept(_T("Adjust Parameter"));
                    else theHold.Cancel();
                }
                NotifyParamChanged();
            } else if (!ef.pb) {
                // MaxScript-based params (legacy PB1 objects) — apply to all selected
                std::wstring prop = PropFromKey(ef);
                std::wstring objPath = MsPerSelectedPath(ef.msPath);
                const bool ownHold = !theHold.Holding();
                if (ownHold) theHold.Begin();
                BOOL ok = FALSE;
                if (ef.type == (ParamType2)TYPE_BOOL) {
                    std::wstring script = L"for obj in " + MsUniqueSelectedNodes(ef.msPath) +
                        L" do try(local o=" + objPath +
                        L";setProperty o #" + prop + L" (not (getProperty o #" + prop + L")))catch()";
                    ok = ExecuteMAXScriptScript(script.c_str(), MAXScript::ScriptSource::Dynamic);
                } else if (IsFloat(ef.type)) {
                    std::wstring script = L"for obj in " + MsUniqueSelectedNodes(ef.msPath) +
                        L" do try(local o=" + objPath +
                        L";local v=getProperty o #" + prop +
                        L";setProperty o #" + prop + L" (v+" +
                        std::to_wstring(step) + L"*" +
                        L"(if (abs v)>100 then 10 else if (abs v)>10 then 1 else if (abs v)>1 then 0.1 else 0.01)" +
                        (shift ? L"*10" : L"") + (ctrl ? L"*0.1" : L"") +
                        L"))catch()";
                    ok = ExecuteMAXScriptScript(script.c_str(), MAXScript::ScriptSource::Dynamic);
                } else {
                    int s = (int)step;
                    if (shift) s *= 10; if (ctrl && s != 0) s = s>0?1:-1;
                    if (s == 0) s = step>0?1:-1;
                    std::wstring script = L"for obj in " + MsUniqueSelectedNodes(ef.msPath) +
                        L" do try(local o=" + objPath +
                        L";local v=getProperty o #" + prop +
                        L";setProperty o #" + prop + L" (v+" +
                        std::to_wstring(s) + L"))catch()";
                    ok = ExecuteMAXScriptScript(script.c_str(), MAXScript::ScriptSource::Dynamic);
                }
                if (ownHold) {
                    if (ok) theHold.Accept(_T("Adjust Parameter"));
                    else theHold.Cancel();
                }
                if (ok) RefreshPB1ValueNow(ef);
                NotifyParamChanged();
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        // Otherwise scroll the panel
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        g_scrollY -= delta / 120 * kLineH;
        int maxScroll = g_contentH - g_viewH;
        if (maxScroll < 0) maxScroll = 0;
        if (g_scrollY < 0) g_scrollY = 0;
        if (g_scrollY > maxScroll) g_scrollY = maxScroll;
        KillActiveEdit(true);  // kill edit on scroll
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }

    case WM_TIMER:
        if (wp == kPB1FallbackTimerId) {
            QueuePanelRefresh(PANEL_REFRESH_VALUES);
            return 0;
        }
        if (wp == kRetuneSetTimerId) {
            RunRetuneSet();
            return 0;
        }
        break;

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            ClosePanel();
            return 0;
        }
        break;

    case WM_PP_TOGGLE:
        TogglePanel(); return 0;

    case WM_PP_SHADER:
        PowerShader::Toggle(); return 0;

    case WM_PS_PREWARM:
        if (g_enablePowerShader) PowerShader::Prewarm();
        return 0;

    case WM_PP_MODSTACK:
        ModStack::Toggle(); return 0;

    case WM_FS_ORBIT_EVAL:
        EvaluateAutoOrbit(); return 0;

    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

// ── Open / Close ────────────────────────────────────────────────
static void OpenPanel() {
    PanelDpiScope dpiScope;
    KillTimer(g_panel, kFadeTimerId);
    g_fade.fadingIn = g_fade.fadingOut = false;
    ShowWindow(g_panel, SW_HIDE);
    POINT cursor; GetCursorPos(&cursor);
    // Move the hidden per-monitor window first so fonts use the cursor monitor's DPI.
    SetWindowPos(g_panel, nullptr, cursor.x, cursor.y, 1, 1,
        SWP_NOZORDER | SWP_NOACTIVATE);
    RefreshPanelScale(GetDpiForWindow(g_panel));
    TakeOverOperation();
    GatherParams();

    // Auto-collapse groups with 10+ params on first encounter
    static std::set<std::wstring> g_autoCollapseSeen;
    for (auto& gh : g_groups) {
        const auto& collapseKey = GroupCollapseKey(gh);
        // A rollout starts open or closed as the panel core says.
        if (!gh.retune && !gh.sub && gh.count >= 10 && !g_autoCollapseSeen.count(collapseKey)) {
            g_autoCollapseSeen.insert(collapseKey);
            g_collapsed.insert(collapseKey);
        }
    }

    POINT pt; GetCursorPos(&pt);
    HMONITOR hMon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { sizeof(mi) }; GetMonitorInfo(hMon, &mi);

    // Offset panel away from cursor when it shows an operation so the model stays visible
    int ox, oy;
    if (!g_retuneGroupShown.empty()) {
        ox = pt.x + UiPx(120);  oy = pt.y - UiPx(60);
    } else {
        ox = pt.x - kMinW / 2;  oy = pt.y;
    }
    if (ox + kMinW > mi.rcWork.right) ox = mi.rcWork.right - kMinW;
    if (ox < mi.rcWork.left) ox = mi.rcWork.left;
    if (oy < mi.rcWork.top)  oy = mi.rcWork.top;
    // Don't clamp bottom here — BuildLayout handles max height + scroll
    g_panelPos = { ox, oy };
    g_freshOpen = true;
    g_open = true;

    BuildLayout();
    PositionBtnStrips();
    RefreshFavoritesStrip();

    // Fade in only populated/active companions. Empty 1x1 helper windows must
    // remain hidden, and every shown companion is layered before first paint.
    HWND fadeComps[3] = {};
    int fadeCompCount = 0;
    if (g_btnLeft && g_ctx != CTX_NONE && g_showSubObj && IsModifyMode())
        fadeComps[fadeCompCount++] = g_btnLeft;
    if (g_favWnd && !g_favEdits.empty())
        fadeComps[fadeCompCount++] = g_favWnd;
    if (g_btnRight && !g_quickMods.empty())
        fadeComps[fadeCompCount++] = g_btnRight;
    FadeIn(g_panel, fadeComps, fadeCompCount);
    g_freshOpen = false;
    StartPanelObservers();

    // Create search bar in header
    if (!g_modSearchEdit) {
        RECT rc; GetClientRect(g_panel, &rc);
        int searchX = kPad;
        int searchW = std::max(1, (int)g_visBtnRect.left - UiPx(4) - kPad);
        g_modSearchEdit = CreateWindowEx(0, _T("EDIT"), _T(""),
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
            searchX, kPad, searchW, kEditH,
            g_panel, nullptr, hInstance, nullptr);
        SendMessage(g_modSearchEdit, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
        SendMessage(g_modSearchEdit, EM_SETCUEBANNER, TRUE, (LPARAM)L"Search modifiers...");
        SetWindowSubclass(g_modSearchEdit, ModSearchEditProc, 1, 0);
    } else {
        SetWindowText(g_modSearchEdit, _T(""));
        ShowWindow(g_modSearchEdit, SW_SHOW);
    }
    g_modSearch = false;

    // An operation leaves focus in the viewport so Max's shortcuts keep working
    if (g_retuneGroupShown.empty()) SetFocus(g_panel);
}

static void ClosePanel() {
    if (!g_open) return;
    if (g_scaleMenuOpen) EndMenu();
    StopPanelObservers();
    KillTimer(g_panel, kPB1FallbackTimerId);
    if (g_screenGrabState != SCREEN_GRAB_NONE)
        EndScreenGrab(false);
    ExitModSearch();
    if (g_modSearchEdit) ShowWindow(g_modSearchEdit, SW_HIDE);
    g_retuneGroupShown.clear();

    KillActiveEdit(false);
    CancelPanelValueDrag();
    CancelFavDrag();
    if (g_mmDragging) {
        g_mmDragging = false;
        if (GetCapture() == g_panel) ReleaseCapture();
    }
    g_visEditMode = false;
    g_hoverParam = -1;
    g_edits.clear();
    g_groups.clear();
    g_pb1ValueCache.clear();
    if (g_btnLeft)  ShowWindow(g_btnLeft, SW_HIDE);
    if (g_btnRight) ShowWindow(g_btnRight, SW_HIDE);
    if (g_favWnd)   { DestroyFavEdits(); ShowWindow(g_favWnd, SW_HIDE); }
    FadeOut(g_panel);
    if (g_toolTip) ShowWindow(g_toolTip, SW_HIDE);
    g_open = false;
    g_hoverClose = false;
    g_hoverScale = false;
    g_nodeHandle = 0;
    g_nodeName.clear();
    EnableAccelerators();
    Interface* ip = GetCOREInterface();
    if (ip) SetFocus(ip->GetMAXHWnd());
}

static void TogglePanel() {
    if (g_open) ClosePanel(); else OpenPanel();
}

// ── Action system ───────────────────────────────────────────────
static void ReloadSettingsLive() {
    const bool sideKeysWereEnabled = g_enableSideKeys;
    LoadSettings();
    RefreshPanelScale(GetDpiForWindow(g_panel));

    if (sideKeysWereEnabled && !g_enableSideKeys) {
        // A live opt-out must not leave an in-progress drag or the currently
        // side-cycled orbit mode active. Max orbit actions remain available.
        CancelHookDrags();
        DisableAutoSilent();
    }

    // Theme colors are plain COLORREF values; recreate the two brushes that
    // are retained for edit-control paint messages.
    if (g_panel) {
        if (g_brEdit) DeleteObject(g_brEdit);
        if (g_brEditFoc) DeleteObject(g_brEditFoc);
        g_brEdit = CreateSolidBrush(kEditBg);
        g_brEditFoc = CreateSolidBrush(kEditFocus);
    }

    if (!g_enablePowerShader && PowerShader::IsOpen())
        PowerShader::Toggle();

    if (!g_open) return;
    if (!g_enablePowerParams) {
        ClosePanel();
        return;
    }

    KillActiveEdit(false);
    GatherParams();
    BuildLayout();
    RefreshFavoritesStrip();
    PositionBtnStrips();
    InvalidateRect(g_panel, nullptr, TRUE);
    if (g_btnLeft) InvalidateRect(g_btnLeft, nullptr, TRUE);
    if (g_btnRight) InvalidateRect(g_btnRight, nullptr, TRUE);
    if (g_favWnd) InvalidateRect(g_favWnd, nullptr, TRUE);
}

class PPAction : public ActionItem {
public:
    int   GetId() override { return kToggleId; }
    BOOL  ExecuteAction() override { TogglePanel(); return TRUE; }
    void  GetButtonText(MSTR& t) override { t = _T("flowstate: Floating Modifier Stack"); }
    void  GetMenuText(MSTR& t) override { t = _T("flowstate: Floating Modifier Stack"); }
    void  GetDescriptionText(MSTR& t) override { t = _T("Show or hide the flowstate Floating Modifier Stack"); }
    void  GetCategoryText(MSTR& t) override { t = kActionCategory; }
    BOOL  IsChecked() override { return g_open; }
    BOOL  IsItemVisible() override { return TRUE; }
    BOOL  IsEnabled() override { return TRUE; }
    void  DeleteThis() override {}
};

class ReloadSettingsAction : public ActionItem {
public:
    int   GetId() override { return kReloadSettingsId; }
    BOOL  ExecuteAction() override { ReloadSettingsLive(); return TRUE; }
    void  GetButtonText(MSTR& t) override { t = _T("flowstate: Reload Settings"); }
    void  GetMenuText(MSTR& t) override { t = _T("flowstate: Reload Settings"); }
    void  GetDescriptionText(MSTR& t) override { t = _T("Reload flowstate settings from disk"); }
    void  GetCategoryText(MSTR& t) override { t = kActionCategory; }
    BOOL  IsChecked() override { return FALSE; }
    BOOL  IsItemVisible() override { return FALSE; }
    BOOL  IsEnabled() override { return TRUE; }
    void  DeleteThis() override {}
};

class PPActionCB : public ActionCallback {
public:
    BOOL ExecuteAction(int id) override {
        if (id == kToggleId) { TogglePanel(); return TRUE; }
        if (id == kReloadSettingsId) { ReloadSettingsLive(); return TRUE; }
        if (id == kShaderSearchId) {
            if (!g_enablePowerShader) return FALSE;
            PowerShader::Toggle();
            return TRUE;
        }
        if (id == kMacroSearchId) {
            if (!g_enablePowerParams) return FALSE;
            ModStack::Toggle();
            return TRUE;
        }
        return DispatchOrbitAction(id);
    }
};

class LauncherAction : public ActionItem {
public:
    int          id;
    const TCHAR* label;
    const TCHAR* description;

    LauncherAction(int actionId, const TCHAR* actionLabel, const TCHAR* actionDescription)
        : id(actionId), label(actionLabel), description(actionDescription) {}

    int GetId() override { return id; }
    BOOL ExecuteAction() override {
        if (id == kShaderSearchId) {
            if (!g_enablePowerShader) return FALSE;
            PowerShader::Toggle();
            return TRUE;
        }
        if (id == kMacroSearchId) {
            if (!g_enablePowerParams) return FALSE;
            ModStack::Toggle();
            return TRUE;
        }
        return FALSE;
    }
    void GetButtonText(MSTR& t) override { t = label; }
    void GetMenuText(MSTR& t) override { t = label; }
    void GetDescriptionText(MSTR& t) override { t = description; }
    void GetCategoryText(MSTR& t) override { t = kActionCategory; }
    BOOL IsChecked() override {
        if (id == kShaderSearchId) return PowerShader::IsOpen();
        if (id == kMacroSearchId) return ModStack::IsOpen();
        return FALSE;
    }
    BOOL IsItemVisible() override { return TRUE; }
    BOOL IsEnabled() override {
        if (id == kShaderSearchId) return g_enablePowerShader;
        if (id == kMacroSearchId) return g_enablePowerParams;
        return FALSE;
    }
    void DeleteThis() override {}
};

class OrbitAction : public ActionItem {
public:
    int          id;
    const TCHAR* label;
    OrbitAction(int i, const TCHAR* l) : id(i), label(l) {}
    int   GetId() override                     { return id; }
    BOOL  ExecuteAction() override             { return DispatchOrbitAction(id); }
    void  GetButtonText(MSTR& t) override      { t = label; }
    void  GetMenuText(MSTR& t) override        { t = label; }
    void  GetDescriptionText(MSTR& t) override { t = label; }
    void  GetCategoryText(MSTR& t) override    { t = kActionCategory; }
    BOOL  IsChecked() override                 { return FALSE; }
    BOOL  IsItemVisible() override             { return TRUE; }
    BOOL  IsEnabled() override                 { return TRUE; }
    void  DeleteThis() override                {}
};

static PPAction   g_action;
static ReloadSettingsAction g_reloadSettingsAction;
static PPActionCB g_actionCB;

static LauncherAction g_launcherActions[] = {
    { kShaderSearchId,  _T("flowstate: Shader Search Utility"),
      _T("Show or hide the flowstate Shader Search Utility") },
    { kMacroSearchId, _T("flowstate: Macro Search"),
      _T("Show or hide the flowstate Macro Search palette") },
};

static OrbitAction g_orbitActions[] = {
    { kOrbitCycleId,   _T("flowstate: Cycle Auto Orbit") },
    { kAutoOffId,      _T("flowstate: Auto Orbit Off") },
    { kAutoStandardId, _T("flowstate: Auto Orbit") },
    { kAutoSelectedId, _T("flowstate: Auto Orbit Selected") },
    { kAutoPOIId,      _T("flowstate: Auto Orbit POI") },
    { kAutoDynamicId,  _T("flowstate: Auto Orbit Dynamic POI") },
    { kSetOrbitId,     _T("flowstate: Set Orbit") },
    { kSetSelectedId,  _T("flowstate: Set Orbit Selected") },
    { kSetSubObjectId, _T("flowstate: Set Orbit SubObject") },
    { kSetPOIId,       _T("flowstate: Set Orbit POI") },
};

static ActionTable* MakeActionTable() {
    static bool contextRegistered = false;
    if (!contextRegistered) {
        if (Interface* ip = GetCOREInterface()) {
            if (IActionManager* am = ip->GetActionManager())
                contextRegistered = am->RegisterActionContext(kContextId, kActionCategory) != FALSE;
        }
    }
    // Max takes ownership of the table ClassDesc::GetActionTable returns and
    // deletes it at shutdown, so it has to come from the heap. The items stay
    // static: their DeleteThis does nothing.
    static ActionTable* table = nullptr;
    if (!table) {
        table = new ActionTable(kTableId, kContextId, TSTR(kActionCategory));
        table->AppendOperation(&g_action);
        table->AppendOperation(&g_reloadSettingsAction);
        for (LauncherAction& a : g_launcherActions) table->AppendOperation(&a);
        for (OrbitAction& a : g_orbitActions) table->AppendOperation(&a);
    }
    return table;
}

// ── The panel core's host services (shell/core_host.h) ──────────
static void CoreLog(const wchar_t* text, bool listener) {
    Interface* ip = GetCOREInterface();
    if (!ip || !text) return;
    if (LogSys* log = ip->Log())
        log->LogEntry(SYSLOG_INFO, NO_DIALOG, _T("FlowState"), _T("%s\n"), text);
    if (listener) {
        // What a developer reloading the core wants to see at once.
        ip->DisplayTempPrompt(text, 4000);
        mprintf(_T("%s\n"), text);
    }
}

// The core's answers changed (it was reloaded, or says so): gather the open panel again through
// the panel's own refresh, which first ends a type-in or a drag that points into the old rows.
static void CorePanelChanged() {
    QueuePanelRefresh(PANEL_REFRESH_STRUCTURE);
}

// ── GUP ─────────────────────────────────────────────────────────
class PowerParamsGUP : public GUP {
public:
    DWORD Start() override {
        LoadSettings();

        // The panel core. Without one the panel lists and draws parameters itself.
        {
            fsshell::HostHooks hooks;
            hooks.log = &CoreLog;
            hooks.panelChanged = &CorePanelChanged;
            std::string coreError;
            if (!fsshell::CoreStart(hooks, coreError)) {
                const int length = MultiByteToWideChar(CP_UTF8, 0, coreError.c_str(), -1, nullptr, 0);
                std::wstring reason(length > 0 ? length - 1 : 0, L'\0');
                if (length > 1) MultiByteToWideChar(CP_UTF8, 0, coreError.c_str(), -1, &reason[0], length);
                CoreLog((L"flowstate: no panel core, using the built-in panel: " + reason).c_str(), false);
            }
        }

        {
            PanelDpiScope dpiScope;
            WNDCLASSEX wc = {};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc  = PanelProc;
            wc.hInstance     = hInstance;
            wc.lpszClassName = kWndClass;
            wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
            RegisterClassEx(&wc);

            g_brEdit    = CreateSolidBrush(kEditBg);
            g_brEditFoc = CreateSolidBrush(kEditFocus);

            g_panel = CreateWindowEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_LAYERED,
                kWndClass, nullptr, WS_POPUP|WS_CLIPCHILDREN, 0,0,1,1, nullptr, nullptr, hInstance, nullptr);
            SetLayeredWindowAttributes(g_panel, 0, 255, LWA_ALPHA);

            // Button strip windows (separate floating windows for side buttons)
            WNDCLASSEX wcB = {};
            wcB.cbSize = sizeof(wcB);
            wcB.lpfnWndProc = BtnStripProc;
            wcB.hInstance = hInstance;
            wcB.lpszClassName = kBtnStripClass;
            wcB.hCursor = LoadCursor(nullptr, IDC_ARROW);
            RegisterClassEx(&wcB);
            g_btnLeft  = CreateWindowEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED,
                kBtnStripClass, nullptr, WS_POPUP, 0,0,1,1, nullptr, nullptr, hInstance, nullptr);
            SetLayeredWindowAttributes(g_btnLeft, 0, 255, LWA_ALPHA);
            g_btnRight = CreateWindowEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED,
                kBtnStripClass, nullptr, WS_POPUP, 0,0,1,1, nullptr, nullptr, hInstance, nullptr);
            SetLayeredWindowAttributes(g_btnRight, 0, 255, LWA_ALPHA);

            // Favorites strip window
            WNDCLASSEX wcF = {};
            wcF.cbSize = sizeof(wcF);
            wcF.lpfnWndProc = FavStripProc;
            wcF.hInstance = hInstance;
            wcF.lpszClassName = kFavClass;
            wcF.hCursor = LoadCursor(nullptr, IDC_ARROW);
            RegisterClassEx(&wcF);
            g_favWnd = CreateWindowEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED,
                kFavClass, nullptr, WS_POPUP | WS_CLIPCHILDREN, 0,0,1,1, nullptr, nullptr, hInstance, nullptr);
            SetLayeredWindowAttributes(g_favWnd, 0, 255, LWA_ALPHA);

            // Tool name tooltip window
            WNDCLASSEX wc2 = {};
            wc2.cbSize = sizeof(wc2);
            wc2.lpfnWndProc = ToolTipProc;
            wc2.hInstance = hInstance;
            wc2.lpszClassName = kToolTipClass;
            wc2.hCursor = LoadCursor(nullptr, IDC_ARROW);
            RegisterClassEx(&wc2);
            g_toolTip = CreateWindowEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
                kToolTipClass, nullptr, WS_POPUP, 0,0,1,1, nullptr, nullptr, hInstance, nullptr);

            const bool fontsReady = RefreshPanelScale(GetDpiForWindow(g_panel));
            if (!g_panel || !g_btnLeft || !g_btnRight || !g_favWnd || !g_toolTip ||
                !fontsReady || !g_brEdit || !g_brEditFoc) {
                Stop();
                return GUPRESULT_NOKEEP;
            }

        } // Restore Max's thread DPI context before initializing other tools.

        // Constructing the table registers its context; ClassDesc exposes it
        // to Max and Start only binds the callback.
        Interface* core = GetCOREInterface();
        IActionManager* am = core ? core->GetActionManager() : nullptr;
        if (am) {
            MakeActionTable();
            am->ActivateActionTable(&g_actionCB, kTableId);
        }
        g_mouseHook = SetWindowsHookEx(WH_MOUSE, MouseHookProc, nullptr, GetCurrentThreadId());
        g_kbHook    = SetWindowsHookEx(WH_KEYBOARD, KbHookProc, nullptr, GetCurrentThreadId());
        if (!g_mouseHook || !g_kbHook) {
            Stop();
            return GUPRESULT_NOKEEP;
        }

        if (!PowerShader::Init(hInstance, g_lightTheme) ||
            !ModStack::Init(hInstance, g_lightTheme)) {
            Stop();
            return GUPRESULT_NOKEEP;
        }
        RegisterNotification(StartupNotifyCB, nullptr, NOTIFY_SYSTEM_STARTUP);
        StartRetune();

        return GUPRESULT_KEEP;
    }

    void Stop() override {
        UnRegisterNotification(StartupNotifyCB, nullptr, NOTIFY_SYSTEM_STARTUP);
        StopRetune();
        DisableAutoSilent();
        CancelHookDrags();
        if (Interface* ip = GetCOREInterface()) {
            if (IActionManager* am = ip->GetActionManager())
                am->DeactivateActionTable(&g_actionCB, kTableId);
        }
        if (g_kbHook)    { UnhookWindowsHookEx(g_kbHook);    g_kbHook = nullptr; }
        if (g_mouseHook) { UnhookWindowsHookEx(g_mouseHook); g_mouseHook = nullptr; }
        ModStack::Shutdown();
        PowerShader::Shutdown();
        ClosePanel();
        StopPanelObservers();
        if (g_panelNodeWatcher) {
            g_panelNodeWatcher->DeleteThis();
            g_panelNodeWatcher = nullptr;
        }
        if (g_btnLeft)  { DestroyWindow(g_btnLeft);  g_btnLeft = nullptr; }
        if (g_btnRight) { DestroyWindow(g_btnRight); g_btnRight = nullptr; }
        if (g_favWnd)   { DestroyFavEdits(); DestroyWindow(g_favWnd); g_favWnd = nullptr; }
        if (g_toolTip)  { DestroyWindow(g_toolTip); g_toolTip = nullptr; }
        if (g_panel)    { DestroyWindow(g_panel);  g_panel = nullptr; }
        fsshell::CoreStop();  // after the panel: it draws through the core
        if (g_osdWnd) {
            KillTimer(g_osdWnd, 1);
            DestroyWindow(g_osdWnd);
            g_osdWnd = nullptr;
        }
        if (g_dragTip) { DestroyWindow(g_dragTip); g_dragTip = nullptr; }
        if (g_font)     { DeleteObject(g_font);     g_font = nullptr; }
        if (g_fontBold) { DeleteObject(g_fontBold); g_fontBold = nullptr; }
        if (g_fontTiny) { DeleteObject(g_fontTiny); g_fontTiny = nullptr; }
        if (g_tipFont)  { DeleteObject(g_tipFont);  g_tipFont = nullptr; }
        if (g_tipBg)    { DeleteObject(g_tipBg);    g_tipBg = nullptr; }
        if (g_brEdit)   { DeleteObject(g_brEdit);   g_brEdit = nullptr; }
        if (g_brEditFoc){ DeleteObject(g_brEditFoc); g_brEditFoc = nullptr; }
        UnregisterClass(kWndClass, hInstance);
        UnregisterClass(kBtnStripClass, hInstance);
        UnregisterClass(kFavClass, hInstance);
        UnregisterClass(kToolTipClass, hInstance);
        if (g_osdClassRegistered) {
            UnregisterClass(_T("FlowStateOSD"), hInstance);
            g_osdClassRegistered = false;
        }
        if (g_dragTipClassRegistered) {
            UnregisterClass(_T("FlowStateDragTip"), hInstance);
            g_dragTipClassRegistered = false;
        }
    }

    void      DeleteThis() override { delete this; }
    DWORD_PTR Control(DWORD) override { return 0; }
};

// ── ClassDesc ───────────────────────────────────────────────────
class PPClassDesc : public ClassDesc2 {
public:
    int          IsPublic() override              { return TRUE; }
    void*        Create(BOOL) override            { return new PowerParamsGUP(); }
    const TCHAR* ClassName() override             { return PPARAM_NAME; }
    const TCHAR* NonLocalizedClassName() override { return PPARAM_NAME; }
    SClass_ID    SuperClassID() override          { return GUP_CLASS_ID; }
    Class_ID     ClassID() override               { return PPARAM_CLASS_ID; }
    const TCHAR* Category() override              { return PPARAM_CATEGORY; }
    const TCHAR* InternalName() override          { return PPARAM_NAME; }
    HINSTANCE    HInstance() override              { return hInstance; }
    int           NumActionTables() override      { return 1; }
    ActionTable*  GetActionTable(int) override    { return MakeActionTable(); }
};

static PPClassDesc ppDesc;

BOOL WINAPI DllMain(HINSTANCE hinstDLL, ULONG fdwReason, LPVOID) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        MaxSDK::Util::UseLanguagePackLocale();
        hInstance = hinstDLL;
        DisableThreadLibraryCalls(hinstDLL);
    }
    return TRUE;
}

__declspec(dllexport) const TCHAR* LibDescription()   { return PPARAM_NAME; }
__declspec(dllexport) int          LibNumberClasses()  { return 3; }
__declspec(dllexport) ClassDesc*   LibClassDesc(int i) {
    switch (i) {
    case 0: return &ppDesc;
    case 1: return GetNormalizePolyDesc();
    case 2: return GetLoopSubdivisionDesc();
    default: return nullptr;
    }
}
__declspec(dllexport) ULONG        LibVersion()        { return VERSION_3DSMAX; }
__declspec(dllexport) int          LibInitialize()     { return TRUE; }
__declspec(dllexport) int          LibShutdown()       { return TRUE; }
