"""CLONE.SOFTWARE PySide6 Configuration UI for flowstate (3ds Max)."""
import os
import webbrowser

try:
    from PySide6 import QtCore, QtGui, QtWidgets
    try:
        from PySide6.QtSvg import QSvgRenderer
    except Exception:
        QSvgRenderer = None
except ImportError:
    from PySide2 import QtCore, QtGui, QtWidgets
    try:
        from PySide2.QtSvg import QSvgRenderer
    except Exception:
        QSvgRenderer = None

import pymxs
import qtmax

_panel = None
_last_pos = None

CLONE_LOGO_SVG = b"""<?xml version="1.0" encoding="UTF-8"?>
<svg viewBox="0 0 9946 2113" xmlns="http://www.w3.org/2000/svg">
  <defs>
    <linearGradient id="brand-logo-grad" x1="0" y1="0" x2="1" y2="0" gradientUnits="userSpaceOnUse" gradientTransform="matrix(9.6,-360.24,46.621501,1.242412,1226.64,1765.44)">
      <stop offset="0" stop-color="#ffffff" stop-opacity="0"/>
      <stop offset="1" stop-color="#ffffff" stop-opacity="1"/>
    </linearGradient>
  </defs>
  <g transform="matrix(4.166667,0,0,4.166667,-84.577216,-5204.166158)">
    <path fill="url(#brand-logo-grad)" d="M20.299,1748.64C79.64,1622.115 295.161,1485.846 809.128,1448.7L813.215,1452.105L606.513,1496.987C606.513,1496.987 931.924,1452.991 1303.375,1452.991C1491.91,1452.991 2000.782,1462.798 2337.907,1633.2C2276.393,1602.106 2064.347,1545.756 1873.288,1515.512C1729.194,1492.703 1597.58,1490.994 1548.421,1490.994C962.667,1490.994 509.522,1591.744 404.995,1748.64L20.299,1748.64Z"/>
    <g fill="#ffffff" transform="translate(-28.56,312.96)">
      <path d="M552.138,1443.134C692.767,1443.134 792.523,1360.696 792.523,1242.236L663.671,1242.236C656.051,1299.734 620.72,1333.679 552.138,1333.679C470.394,1333.679 429.521,1283.108 429.521,1189.587C429.521,1096.065 470.394,1045.495 552.138,1045.495C622.106,1045.495 656.051,1082.21 663.671,1132.781L792.523,1132.781C792.523,1016.399 689.996,936.04 552.138,936.04C392.805,936.04 295.128,1039.26 295.128,1189.587C295.128,1339.914 392.805,1443.134 552.138,1443.134Z"/>
      <path d="M1140.284,1436.206L1140.284,1326.751L919.989,1326.751L919.989,942.967L785.595,942.967L785.595,1436.206L1140.284,1436.206Z"/>
      <path d="M1341.874,1443.134C1501.207,1443.134 1598.885,1339.914 1598.885,1189.587C1598.885,1039.26 1501.207,936.04 1341.874,936.04C1182.542,936.04 1084.864,1039.26 1084.864,1189.587C1084.864,1339.914 1182.542,1443.134 1341.874,1443.134ZM1341.874,1333.679C1260.13,1333.679 1219.257,1283.108 1219.257,1189.587C1219.257,1096.065 1260.13,1045.495 1341.874,1045.495C1423.619,1045.495 1464.491,1096.065 1464.491,1189.587C1464.491,1283.108 1423.619,1333.679 1341.874,1333.679Z"/>
      <path d="M2038.089,1436.206L2038.089,942.967L1910.623,942.967L1910.623,1242.236L1733.279,942.967L1591.957,942.967L1591.957,1436.206L1719.424,1436.206L1719.424,1136.938L1896.768,1436.206L2038.089,1436.206Z"/>
      <path d="M2435.728,1436.206L2435.728,1326.751L2186.338,1326.751L2186.338,1236.001L2413.56,1236.001L2413.56,1133.474L2186.338,1133.474L2186.338,1052.422L2435.728,1052.422L2435.728,942.967L2051.944,942.967L2051.944,1436.206L2435.728,1436.206Z"/>
    </g>
  </g>
</svg>
"""

KM_CHOICES = [
    (0, "(bare)"),
    (1, "Shift"),
    (2, "Ctrl"),
    (3, "Ctrl+Shift"),
    (4, "Ctrl+Alt+Shift"),
    (5, "Alt"),
    (6, "Alt+Shift"),
    (7, "Ctrl+Alt"),
    (-1, "Off"),
]
KM_LABEL = {val: lbl for val, lbl in KM_CHOICES}

KM_ACTIONS = [
    ("grab", "SCREEN GRAB", 0),
    ("time", "TIME SLIDER", 1),
    ("slider", "PARAM SLIDER", 2),
    ("opacity", "OPACITY SLIDER", 3),
    ("clear", "CLEAR SLIDERS", 4),
    ("uvgrab", "UV GRAB", 5),
]

MANAGED_PREFIXES = (
    "PowerParams=", "PowerShader=", "SideKeys=",
    "SubObjToggles=", "TabShader=", "LightTheme=",
    "Key:grab=", "Key:time=", "Key:slider=",
    "Key:opacity=", "Key:clear=", "Key:uvgrab=",
)

SHORTCUTS_TEXT = (
    "DRAG MODIFIERS\n"
    "  + Shift            10x coarse\n"
    "  + Alt              0.1x fine\n\n"
    "OTHER SHORTCUTS\n"
    "  Mouse5             Floating Modifier Stack\n"
    "  Shift + Mouse5     Shader Search Utility\n"
    "  Tab (in SME)       Shader Search Utility\n"
    "  Ctrl + Mouse5      Cycle auto orbit\n"
    "  Alt+Shift+Mouse5   Swap V/H sliders\n"
    "  Click / Drag val   Type / scrub value\n"
    "  Scroll val         Adjust value\n"
    "  Right-click param  Pin / unpin\n"
    "  Eye button         Visibility editor\n"
    "  Middle-mouse       Drag panel"
)


def plugcfg_dir():
    return str(pymxs.runtime.getDir(pymxs.runtime.Name("plugcfg")))


def cfg_path():
    return os.path.join(plugcfg_dir(), "FlowState.cfg")


def read_config(path):
    flags = {
        "PowerParams": True,
        "PowerShader": True,
        "SideKeys": True,
        "SubObjToggles": False,
        "TabShader": True,
        "LightTheme": False,
    }
    keymap = {k: d for k, _, d in KM_ACTIONS}
    if not os.path.exists(path):
        return flags, keymap
    in_config = False
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            for raw in f:
                ln = raw.rstrip("\r\n")
                if ln == "[config]":
                    in_config = True
                    continue
                if len(ln) >= 2 and ln.startswith("[") and ln.endswith("]"):
                    in_config = False
                    continue
                if not in_config or "=" not in ln:
                    continue
                k, v = ln.split("=", 1)
                if k in flags:
                    if v == "0":
                        flags[k] = False
                    elif v == "1":
                        flags[k] = True
                elif k.startswith("Key:"):
                    ak = k[4:]
                    if ak in keymap:
                        try:
                            iv = int(v)
                            if -1 <= iv <= 7:
                                keymap[ak] = iv
                        except ValueError:
                            pass
    except Exception:
        pass
    # Deduplicate modifiers 0..7
    used = set()
    for ak, _, _ in KM_ACTIONS:
        val = keymap[ak]
        if val == -1:
            continue
        if val in used:
            keymap[ak] = -1
        else:
            used.add(val)
    return flags, keymap


def write_config(path, flags, keymap):
    config_keep = []
    body_keep = []
    in_config = False
    if os.path.exists(path):
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            for raw in f:
                ln = raw.rstrip("\r\n")
                if ln == "[config]":
                    in_config = True
                elif len(ln) >= 2 and ln.startswith("[") and ln.endswith("]"):
                    in_config = False
                    body_keep.append(ln)
                elif in_config:
                    if not ln.startswith(MANAGED_PREFIXES):
                        config_keep.append(ln)
                else:
                    body_keep.append(ln)

    lines = ["[config]"]
    lines.extend(config_keep)
    if not flags["PowerParams"]:
        lines.append("PowerParams=0")
    if not flags["PowerShader"]:
        lines.append("PowerShader=0")
    if not flags["SideKeys"]:
        lines.append("SideKeys=0")
    if flags["SubObjToggles"]:
        lines.append("SubObjToggles=1")
    if not flags["TabShader"]:
        lines.append("TabShader=0")
    if flags["LightTheme"]:
        lines.append("LightTheme=1")
    for ak, _, default_val in KM_ACTIONS:
        idx = keymap.get(ak, default_val)
        if idx != default_val:
            lines.append(f"Key:{ak}={idx}")
    if body_keep:
        lines.append("")
        lines.extend(body_keep)

    tmp = f"{path}.{os.getpid()}.tmp"
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    os.replace(tmp, path)


def _dpi_scale():
    scr = QtGui.QGuiApplication.primaryScreen()
    return max(1.0, (scr.logicalDotsPerInchX() / 96.0) * 0.75) if scr is not None else 1.0


class FlowStateLogo(QtWidgets.QWidget):
    """Renders flowstate_logo.svg tinted pure white for the dark header."""

    def __init__(self, scale=1.0, parent=None, w=296, h=70):
        super().__init__(parent)
        self._pix = None
        pw, ph = int(round(w * scale)), int(round(h * scale))
        self.setFixedSize(pw, ph)
        svg_path = self._find_svg()
        if QSvgRenderer and svg_path:
            rend = QSvgRenderer(svg_path, self)
            if rend.isValid():
                img = QtGui.QImage(pw * 2, ph * 2, QtGui.QImage.Format_RGBA8888)
                img.fill(QtCore.Qt.transparent)
                p = QtGui.QPainter(img)
                p.setRenderHint(QtGui.QPainter.Antialiasing, True)
                p.setRenderHint(QtGui.QPainter.SmoothPixmapTransform, True)
                rend.render(p, QtCore.QRectF(0, 0, img.width(), img.height()))
                p.setCompositionMode(QtGui.QPainter.CompositionMode_SourceIn)
                p.fillRect(img.rect(), QtGui.QColor("#ffffff"))
                p.end()
                self._pix = QtGui.QPixmap.fromImage(img)

    @staticmethod
    def _find_svg():
        candidates = [
            os.path.join(os.path.dirname(os.path.abspath(__file__)), "flowstate_logo.svg"),
        ]
        try:
            candidates.append(os.path.join(str(pymxs.runtime.getDir(pymxs.runtime.Name("userScripts"))), "CloneTools", "flowstate_logo.svg"))
            candidates.append(os.path.join(str(pymxs.runtime.getDir(pymxs.runtime.Name("userMacros"))), "flowstate_logo.svg"))
        except Exception:
            pass
        for c in candidates:
            if c and os.path.exists(c):
                return c
        return None

    def paintEvent(self, _event):
        p = QtGui.QPainter(self)
        p.setRenderHint(QtGui.QPainter.Antialiasing, True)
        p.setRenderHint(QtGui.QPainter.SmoothPixmapTransform, True)
        if self._pix is not None:
            p.drawPixmap(self.rect(), self._pix)
        else:
            p.setPen(QtGui.QColor("#ffffff"))
            p.setFont(QtGui.QFont("Segoe UI", 16, QtGui.QFont.Black))
            p.drawText(self.rect(), QtCore.Qt.AlignLeft | QtCore.Qt.AlignVCenter, "flowstate")
        p.end()


class MiniLogo(QtWidgets.QWidget):
    def __init__(self, scale=1.0, parent=None, w=76, h=16, url=None):
        super().__init__(parent)
        self._renderer = QSvgRenderer(QtCore.QByteArray(CLONE_LOGO_SVG), self) if QSvgRenderer else None
        self._url = url
        self.setFixedSize(int(round(w * scale)), int(round(h * scale)))
        if url:
            self.setCursor(QtCore.Qt.PointingHandCursor)
            self.setToolTip(url)

    def mouseReleaseEvent(self, e):
        if self._url and e.button() == QtCore.Qt.LeftButton:
            webbrowser.open(self._url)
        super().mouseReleaseEvent(e)

    def paintEvent(self, _event):
        p = QtGui.QPainter(self)
        p.setRenderHint(QtGui.QPainter.Antialiasing, True)
        if self._renderer and self._renderer.isValid():
            self._renderer.render(p, QtCore.QRectF(0, 0, self.width(), self.height()))
        else:
            p.setPen(QtGui.QColor("#ffffff"))
            p.setFont(QtGui.QFont("Segoe UI", 16, QtGui.QFont.Black))
            p.drawText(self.rect(), QtCore.Qt.AlignLeft | QtCore.Qt.AlignVCenter, "CLONE")
        p.end()


class FlowStateConfigPanel(QtWidgets.QWidget):
    def __init__(self, parent=None):
        super().__init__(
            parent,
            QtCore.Qt.Tool | QtCore.Qt.WindowTitleHint | QtCore.Qt.WindowCloseButtonHint | QtCore.Qt.WindowSystemMenuHint,
        )
        self._flags, self._keymap = read_config(cfg_path())
        self._km_widgets = []
        sc = _dpi_scale()
        s = lambda v: int(round(v * sc))
        self._sc = sc

        self.setWindowTitle("flowstate")
        self.setFixedWidth(s(430))
        self.setAttribute(QtCore.Qt.WA_StyledBackground, True)
        self.setStyleSheet(f"""
            FlowStateConfigPanel, QWidget#panelRoot {{
                background-color: #080808;
                color: #e6e6e6;
            }}
            QScrollArea {{
                background-color: #080808;
                border: none;
            }}
            QScrollBar:vertical {{
                background: #0c0c0c;
                width: {s(8)}px;
                margin: 0px;
            }}
            QScrollBar::handle:vertical {{
                background: #363636;
                min-height: {s(28)}px;
            }}
            QScrollBar::handle:vertical:hover {{
                background: #777777;
            }}
            QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {{
                height: 0px;
            }}
            QLabel {{
                background: transparent;
                color: #d6d6d6;
                font-family: "Consolas", "Segoe UI", monospace;
                font-size: {s(12)}px;
            }}
            QLabel#title {{
                color: #ffffff;
                font-size: {s(15)}px;
                font-weight: bold;
                letter-spacing: {s(2)}px;
            }}
            QLabel#kicker {{
                color: #848484;
                font-size: {s(10)}px;
                letter-spacing: {s(2)}px;
            }}
            QLabel#hint {{
                color: #808080;
                font-size: {s(11)}px;
            }}
            QLabel#kmLabel {{
                color: #e2e2e2;
                font-size: {s(12)}px;
                letter-spacing: 1px;
            }}
            QLabel#kmLabel:disabled {{
                color: #444444;
            }}
            QLabel#shortcuts {{
                background-color: #0e0e0e;
                border: 1px solid #282828;
                padding: {s(10)}px {s(12)}px;
                color: #c4c4c4;
                font-family: "Consolas", monospace;
                font-size: {s(11)}px;
            }}
            QLabel#statusOk {{
                color: #ffffff;
                font-size: {s(11)}px;
                font-weight: bold;
                letter-spacing: 1px;
            }}
            QLabel#statusWarn {{
                color: #bcbcbc;
                font-size: {s(11)}px;
                font-weight: bold;
                letter-spacing: 1px;
            }}
            QFrame#rule {{
                background-color: #262626;
                max-height: 1px;
            }}
            QPushButton {{
                background-color: #101010;
                color: #c8c8c8;
                border: 1px solid #303030;
                padding: {s(9)}px {s(13)}px;
                min-height: {s(18)}px;
                font-family: "Consolas", monospace;
                font-size: {s(12)}px;
                letter-spacing: 1px;
            }}
            QPushButton:hover {{
                border-color: #909090;
                color: #ffffff;
            }}
            QPushButton:disabled {{
                background-color: #0a0a0a;
                color: #3d3d3d;
                border-color: #1a1a1a;
            }}
            QPushButton#rowToggle {{
                text-align: left;
                padding: {s(9)}px {s(13)}px;
                color: #8c8c8c;
            }}
            QPushButton#rowToggle:hover {{
                color: #ffffff;
                border-color: #808080;
            }}
            QPushButton#rowToggle:checked {{
                background-color: #181818;
                color: #ffffff;
                border: 1px solid #ffffff;
                font-weight: bold;
            }}
            QPushButton#saveBtn {{
                background-color: #ffffff;
                color: #080808;
                border-color: #ffffff;
                font-weight: bold;
            }}
            QPushButton#saveBtn:hover {{
                background-color: #dcdcdc;
                color: #080808;
                border-color: #dcdcdc;
            }}
            QPushButton#kmBtn {{
                text-align: left;
                padding: {s(8)}px {s(12)}px;
                min-width: {s(170)}px;
                font-size: {s(12)}px;
                color: #ffffff;
                background-color: #141414;
            }}
            QPushButton#miniClose {{
                padding: 0px;
                min-width: {s(26)}px;
                max-width: {s(26)}px;
                min-height: {s(26)}px;
                max-height: {s(26)}px;
                font-size: {s(12)}px;
                color: #a0a0a0;
            }}
            QPushButton#miniClose:hover {{
                color: #ffffff;
                border-color: #ffffff;
            }}
            QMenu {{
                background-color: #0e0e0e;
                color: #e6e6e6;
                border: 1px solid #3c3c3c;
                font-family: "Consolas", monospace;
                font-size: {s(12)}px;
            }}
            QMenu::item {{
                padding: {s(8)}px {s(18)}px;
            }}
            QMenu::item:selected {{
                background-color: #ffffff;
                color: #080808;
            }}
        """)

        outer = QtWidgets.QVBoxLayout(self)
        outer.setContentsMargins(s(16), s(14), s(16), s(14))
        outer.setSpacing(s(9))

        # ---- Header ----
        hdr = QtWidgets.QHBoxLayout()
        hdr.setSpacing(s(8))
        hdr.addWidget(FlowStateLogo(sc, self), 0, QtCore.Qt.AlignLeft | QtCore.Qt.AlignVCenter)
        hdr.addStretch(1)
        rcol = QtWidgets.QVBoxLayout()
        rcol.setSpacing(s(6))
        btn_x = QtWidgets.QPushButton("X")
        btn_x.setObjectName("miniClose")
        btn_x.setCursor(QtCore.Qt.PointingHandCursor)
        btn_x.clicked.connect(self.close)
        ver = QtWidgets.QLabel("v1.5.2")
        ver.setObjectName("kicker")
        ver.setAlignment(QtCore.Qt.AlignRight | QtCore.Qt.AlignBottom)
        rcol.addWidget(btn_x, 0, QtCore.Qt.AlignRight | QtCore.Qt.AlignTop)
        rcol.addStretch(1)
        rcol.addWidget(ver, 0, QtCore.Qt.AlignRight | QtCore.Qt.AlignBottom)
        hdr.addLayout(rcol)
        outer.addLayout(hdr)
        outer.addWidget(self._rule())

        # ---- Scrollable body so bigger typography never overflows screen ----
        self._scroll = QtWidgets.QScrollArea(self)
        self._scroll.setWidgetResizable(True)
        self._scroll.setHorizontalScrollBarPolicy(QtCore.Qt.ScrollBarAlwaysOff)
        body = QtWidgets.QWidget()
        body.setObjectName("panelRoot")
        root = QtWidgets.QVBoxLayout(body)
        root.setContentsMargins(0, s(2), s(6), s(2))
        root.setSpacing(s(8))

        # ---- 01 / MODULES ----
        root.addWidget(self._kicker("01   MODULES"))
        self.btn_pp = self._row_toggle("FLOATING MODIFIER STACK", self._flags["PowerParams"])
        self.btn_ps = self._row_toggle("SHADER SEARCH UTILITY", self._flags["PowerShader"])
        self.btn_sk = self._row_toggle("MOUSE SLIDER MACROS  (M4 / M5)", self._flags["SideKeys"])
        self.btn_sk.toggled.connect(self._update_keymap_enabled)
        root.addWidget(self.btn_pp)
        root.addWidget(self.btn_ps)
        root.addWidget(self.btn_sk)
        root.addWidget(self._rule())

        # ---- 02 / OPTIONS ----
        root.addWidget(self._kicker("02   OPTIONS"))
        self.btn_sub = self._row_toggle("SUB-OBJECT TOGGLES  (V/E/B/F/EL)", self._flags["SubObjToggles"])
        self.btn_tab = self._row_toggle("TAB KEY OVERRIDE  (SHADER SEARCH)", self._flags["TabShader"])
        self.btn_light = self._row_toggle("LIGHT THEME", self._flags["LightTheme"])
        root.addWidget(self.btn_sub)
        root.addWidget(self.btn_tab)
        root.addWidget(self.btn_light)
        root.addWidget(self._rule())

        # ---- 03 / KEYMAP (MOUSE4) ----
        root.addWidget(self._kicker("03   KEYMAP  (MOUSE4)"))
        km_grid = QtWidgets.QGridLayout()
        km_grid.setHorizontalSpacing(s(10))
        km_grid.setVerticalSpacing(s(6))
        for row_idx, (ak, title, _def) in enumerate(KM_ACTIONS):
            lbl = QtWidgets.QLabel(title)
            lbl.setObjectName("kmLabel")
            btn = QtWidgets.QPushButton()
            btn.setObjectName("kmBtn")
            btn.setCursor(QtCore.Qt.PointingHandCursor)
            self._set_km_btn_text(btn, self._keymap[ak])
            btn.clicked.connect(lambda _c=False, key=ak, b=btn: self._open_km_menu(key, b))
            km_grid.addWidget(lbl, row_idx, 0)
            km_grid.addWidget(btn, row_idx, 1)
            self._km_widgets.append((ak, lbl, btn))
        root.addLayout(km_grid)
        self._update_keymap_enabled(self.btn_sk.isChecked())

        # ---- 04 / SHORTCUTS (collapsible) ----
        root.addWidget(self._rule())
        self.btn_sc = QtWidgets.QPushButton("SHORTCUTS  +")
        self.btn_sc.setCursor(QtCore.Qt.PointingHandCursor)
        self.btn_sc.clicked.connect(self._toggle_shortcuts)
        root.addWidget(self.btn_sc)

        self.lbl_sc = QtWidgets.QLabel(SHORTCUTS_TEXT)
        self.lbl_sc.setObjectName("shortcuts")
        self.lbl_sc.setVisible(False)
        root.addWidget(self.lbl_sc)
        root.addStretch(1)

        self._scroll.setWidget(body)
        outer.addWidget(self._scroll, 1)
        outer.addWidget(self._rule())

        # ---- Status + Primary actions ----
        self.lbl_status = QtWidgets.QLabel("")
        self.lbl_status.setObjectName("statusOk")
        self.lbl_status.setVisible(False)
        outer.addWidget(self.lbl_status)

        act_row = QtWidgets.QHBoxLayout()
        act_row.setSpacing(s(8))
        btn_save = QtWidgets.QPushButton("SAVE")
        btn_save.setObjectName("saveBtn")
        btn_reset = QtWidgets.QPushButton("RESET")
        btn_close = QtWidgets.QPushButton("CLOSE")
        for b in (btn_save, btn_reset, btn_close):
            b.setCursor(QtCore.Qt.PointingHandCursor)
            act_row.addWidget(b)
        btn_save.clicked.connect(self._on_save)
        btn_reset.clicked.connect(self._on_reset)
        btn_close.clicked.connect(self.close)
        outer.addLayout(act_row)

        foot = QtWidgets.QHBoxLayout()
        foot.setSpacing(s(8))
        copy = QtWidgets.QLabel("CLONE.SOFTWARE \u00a9 2026")
        copy.setObjectName("kicker")
        logo_sm = MiniLogo(sc, self, w=76, h=16, url="https://clone.llc")
        foot.addWidget(copy)
        foot.addStretch(1)
        foot.addWidget(logo_sm, 0, QtCore.Qt.AlignVCenter)
        outer.addLayout(foot)

        self._fit_height()

    @staticmethod
    def _rule():
        f = QtWidgets.QFrame()
        f.setObjectName("rule")
        f.setFrameShape(QtWidgets.QFrame.HLine)
        return f

    @staticmethod
    def _kicker(text):
        lbl = QtWidgets.QLabel(text)
        lbl.setObjectName("kicker")
        return lbl

    def _row_toggle(self, text, checked):
        b = QtWidgets.QPushButton()
        b.setObjectName("rowToggle")
        b.setCheckable(True)
        b.setChecked(bool(checked))
        b.setCursor(QtCore.Qt.PointingHandCursor)
        b._base_text = text
        self._refresh_toggle_text(b)
        b.toggled.connect(lambda _v, btn=b: self._refresh_toggle_text(btn))
        return b

    @staticmethod
    def _refresh_toggle_text(btn):
        dot = "\u25cf" if btn.isChecked() else "\u25cb"
        btn.setText(f"{dot}  {btn._base_text}")

    @staticmethod
    def _set_km_btn_text(btn, val):
        btn.setText(f"{KM_LABEL.get(val, 'Off')}   \u25be")

    def _update_keymap_enabled(self, enabled):
        for _ak, lbl, btn in self._km_widgets:
            lbl.setEnabled(bool(enabled))
            btn.setEnabled(bool(enabled))

    def _open_km_menu(self, action_key, btn):
        menu = QtWidgets.QMenu(self)
        for val, label in KM_CHOICES:
            act = menu.addAction(label)
            act.triggered.connect(lambda _c=False, k=action_key, v=val, b=btn: self._pick_km(k, v, b))
        menu.exec(btn.mapToGlobal(QtCore.QPoint(0, btn.height())))

    def _pick_km(self, action_key, val, btn):
        if val >= 0:
            for other_key, other_title, _ in KM_ACTIONS:
                if other_key != action_key and self._keymap.get(other_key) == val:
                    self._show_status(f"{KM_LABEL[val]} ALREADY USED BY {other_title}", warn=True)
                    return
        self._keymap[action_key] = val
        self._set_km_btn_text(btn, val)
        self.lbl_status.setVisible(False)

    def _fit_height(self):
        screen = QtGui.QGuiApplication.primaryScreen()
        avail_h = screen.availableGeometry().height() if screen else 1080
        body_h = self._scroll.widget().sizeHint().height()
        chrome_h = int(round(218 * self._sc))
        target_h = min(avail_h - int(round(80 * self._sc)), body_h + chrome_h)
        self.resize(self.width(), max(int(round(540 * self._sc)), target_h))

    def _toggle_shortcuts(self):
        vis = not self.lbl_sc.isVisible()
        self.lbl_sc.setVisible(vis)
        self.btn_sc.setText("SHORTCUTS  -" if vis else "SHORTCUTS  +")
        self._fit_height()

    def _show_status(self, msg, warn=False):
        self.lbl_status.setText(msg)
        self.lbl_status.setObjectName("statusWarn" if warn else "statusOk")
        self.lbl_status.style().unpolish(self.lbl_status)
        self.lbl_status.style().polish(self.lbl_status)
        self.lbl_status.setVisible(True)
        self._fit_height()

    def _on_save(self):
        flags = {
            "PowerParams": self.btn_pp.isChecked(),
            "PowerShader": self.btn_ps.isChecked(),
            "SideKeys": self.btn_sk.isChecked(),
            "SubObjToggles": self.btn_sub.isChecked(),
            "TabShader": self.btn_tab.isChecked(),
            "LightTheme": self.btn_light.isChecked(),
        }
        try:
            write_config(cfg_path(), flags, self._keymap)
        except Exception as e:
            self._show_status(f"SAVE FAILED: {e}", warn=True)
            return

        applied = False
        try:
            applied = bool(pymxs.runtime.actionMan.executeAction(2048713217, "12"))
        except Exception:
            applied = False
        if applied:
            self._show_status("\u25cf  SAVED & APPLIED LIVE")
        else:
            self._show_status("\u25cf  SAVED (RESTART MAX TO APPLY)", warn=True)

    def _on_reset(self):
        res = QtWidgets.QMessageBox.question(
            self,
            "Reset flowstate",
            "Clear all flowstate settings and restore defaults?\n\n"
            "This clears parameter layouts, favorites, quick modifiers, shader pins, and Mouse4 assignments.",
            QtWidgets.QMessageBox.Yes | QtWidgets.QMessageBox.No,
            QtWidgets.QMessageBox.No,
        )
        if res != QtWidgets.QMessageBox.Yes:
            return
        d = plugcfg_dir()
        files = [
            os.path.join(d, "FlowState.cfg"),
            os.path.join(d, "PowerParams.cfg"),
            os.path.join(d, "PowerShader.cfg"),
            os.path.join(d, "PowerShader_Pins.cfg"),
            os.path.join(d, "flowstate.ini"),
        ]
        failed = False
        for p in files:
            if os.path.exists(p):
                try:
                    os.remove(p)
                except Exception:
                    failed = True
        if failed:
            self._show_status("COULD NOT CLEAR ALL SETTINGS FILES", warn=True)
            return
        try:
            pymxs.runtime.actionMan.executeAction(2048713217, "12")
        except Exception:
            pass
        # Reload UI defaults
        self._flags, self._keymap = read_config(cfg_path())
        self.btn_pp.setChecked(self._flags["PowerParams"])
        self.btn_ps.setChecked(self._flags["PowerShader"])
        self.btn_sk.setChecked(self._flags["SideKeys"])
        self.btn_sub.setChecked(self._flags["SubObjToggles"])
        self.btn_tab.setChecked(self._flags["TabShader"])
        self.btn_light.setChecked(self._flags["LightTheme"])
        for ak, _lbl, btn in self._km_widgets:
            self._set_km_btn_text(btn, self._keymap[ak])
        self._update_keymap_enabled(self.btn_sk.isChecked())
        self._show_status("\u25cf  DEFAULTS RESTORED")

    def keyPressEvent(self, e):
        if e.key() == QtCore.Qt.Key_Escape:
            self.close()
            return
        super().keyPressEvent(e)

    def closeEvent(self, e):
        global _last_pos
        _last_pos = self.pos()
        self.hide()
        e.accept()


def open_panel():
    global _panel
    if _panel is not None:
        try:
            _panel.hide()
            _panel.close()
            _panel.deleteLater()
        except Exception:
            pass
        _panel = None
    parent = qtmax.GetQMaxMainWindow()
    _panel = FlowStateConfigPanel(parent)
    _panel._fit_height()
    if _last_pos is not None:
        _panel.move(_last_pos)
    elif parent is not None:
        g = parent.frameGeometry()
        _panel.move(g.x() + 140, g.y() + 110)
    _panel.show()
    _panel.raise_()
    _panel.activateWindow()
