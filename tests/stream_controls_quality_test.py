#!/usr/bin/env python3
"""Source contracts for the configurable stream exit and quality panel."""

from pathlib import Path
import json

ROOT = Path(__file__).resolve().parents[1]


def read(relative: str) -> str:
    return (ROOT / relative).read_text()


def require(condition: bool, message: str) -> None:
    if not condition:
        raise SystemExit(f"FAIL: {message}")


def main() -> None:
    stream = read("src/ui/stream_view.cpp")
    stream_header = read("src/ui/stream_view.h")
    runtime = read("src/app/stream_runtime.h")
    xbox_controller = read("src/app/stream_controller.cpp")
    ps_controller = read("src/ps/ps_stream_controller.cpp")
    mapping = read("src/input/button_mapping.cpp")
    reader = read("src/input/gamepad_reader.cpp")
    ps_activity = read("src/ui/ps_activity.cpp")
    renderer = read("src/stream/video_renderer.cpp")
    main_activity = read("src/ui/main_activity.cpp")
    xbox_settings = read("src/ui/stream_settings_activity.cpp")
    ps_settings = read("src/ui/ps_settings_activity.cpp")
    exit_ui = read("src/ui/exit_shortcut_ui.h")
    platform = read("src/ui/platform_activity.cpp")
    ps_page = read("src/ui/ps_activity.cpp")
    ps_style = read("src/ui/ui_style.cpp")
    version = read("version.txt").strip()
    changelog = read("CHANGELOG.md")

    require("currentExitChord()" in stream and
            "currentExitChord()" in reader and
            "stream_exit_chord" in mapping and
            "HidNpadButton_Minus | HidNpadButton_Plus" in mapping,
            "stream exit must use a persisted configurable chord with Minus+Plus default")
    require("exitChordPresetCount()" in mapping and
            "makeExitShortcutSelector" in exit_ui and
            "makeExitShortcutSelector()" in xbox_settings and
            "makeExitShortcutSelector()" in ps_settings,
            "the exit chord must be selectable from the settings screens")
    require("handleExitShortcut" in stream and
            "stop_action_confirm" in stream and
            "stop_action_cancel" in stream and
            "isExitComboPressed" not in stream,
            "the stream view must reliably detect the configured exit chord")
    require("kQualityMenuTopEdgeHeight" in stream and
            "kQualityMenuSwipeDistance" in stream and
            "PanAxis::VERTICAL" in stream and
            "setQualityMenuVisible" in stream and
            "quality_menu_" in stream_header,
            "a top-edge downward swipe must open the quality panel")
    require("quality_resolution_button_" in stream and
            "quality_bitrate_button_" in stream and
            "applyQualitySettings" in stream and
            "saveStreamSettings" in stream and
            "savePsSettings" in stream,
            "the quality panel must adjust resolution and bitrate for both platforms")
    require("restartWithQuality" in runtime and
            "StreamController::restartWithQuality" in xbox_controller and
            "PsStreamController::restartWithQuality" in ps_controller and
            "quality_reconnect_running_" in stream,
            "applying quality must rebuild the current Xbox/PS session")
    require("quality_reconnect_running_.load()" in stream and
            "!quality_reconnect_running_.load()" in stream,
            "quality reconnect must suppress premature stream-page teardown")
    require("after_wake" in ps_activity and
            "connect_retrying" in ps_activity and
            "Connection Refused in Session Request" in ps_activity and
            "resumeAfterForeground" in ps_activity,
            "a just-woken PS5 must retry a transient session refusal")
    require("s->vs.~CShader();" in renderer and
            renderer.index("s->vs.~CShader();") <
            renderer.index("s->pd.reset();", renderer.index("s->vs.~CShader();")),
            "CShader handles must be released before the Deko3D memory pools")
    require("loadStreamSettings();" in main_activity and
            "stream_bitrate_kbps_" in main_activity,
            "Xbox launch settings must refresh after an in-stream quality change")

    require("menu_exit_hint" in stream and
            "formatExitChord(input::currentExitChord())" in stream and
            "menu_footer" in stream and
            "exit_hint" in stream,
            "the stream menu must show the configured exit shortcut at bottom-right")
    require("quality_accent" in stream and
            "action_row" in stream and
            "quality_exit" in stream and
            "handleExitShortcut();" in stream,
            "the quality panel must be redesigned and expose an exit action")
    require("confirm_exit_button_" in stream_header and
            "confirm_exit_button_" in stream and
            "confirm_buttons" in stream and
            'brls::getStr("lunarnx/common/cancel")' in stream and
            "brls::Application::giveFocus(confirm_exit_button_)" in stream,
            "exit confirmation must be a two-button modal with explicit focus")
    require("3 秒后自动关闭" not in read("romfs/i18n/zh-Hans/lunarnx.json") and
            "auto-closes" not in read("romfs/i18n/en-US/lunarnx.json"),
            "exit confirmation must stay open until the user chooses")
    require(version == "1.0.1" and "## 1.0.1 (2026-12-17)" in changelog,
            "the application version and changelog must agree")
    require("LUNARNX_GIT_COMMIT" in platform and
            "LUNARNX_VERSION" in platform,
            "the home screen version must include the compiled code revision")
    require("makeAppFrame(\"xpgo\", root)" in ps_page and
            "card->setHeight(430)" in ps_page and
            "lunarnx/loading/starting" in ps_page and
            "lunarnx/loading/footer_cancel" in ps_page and
            "lunarnx/ps/connect_target" in ps_page and
            "lunarnx/ps/connect_pipeline" in ps_page,
            "the PS connect loading window must share the Xbox loading layout")
    require("PlayStation hardware silhouettes" in ps_style and
            "is_ps5" in ps_style,
            "PS console cards must use the Xbox-style hardware glyph")
    require("initial_lan_search_started_" in ps_page and
            "startLanDiscovery();" in ps_page and
            "manual_card" not in ps_page and
            "status_card" not in ps_page,
            "the PS page must auto-search LAN and omit duplicate pair/status cards")

    for locale in ("zh-Hans", "en-US", "zh-Hant"):
        text = read(f"romfs/i18n/{locale}/lunarnx.json")
        for key in ("quality_title", "quality_apply", "quality_exit",
                    "quality_reconnecting", "stop_action_confirm",
                    "stop_action_cancel", "menu_exit_hint", "connect_target",
                    "connect_pipeline"):
            require(f'"{key}"' in text,
                    f"missing stream quality/exit key {key} in {locale}")
        require('"exit_shortcut"' in text and
                '"connect_retrying"' in text,
                f"missing settings/PS retry text in {locale}")
        data = json.loads(text)
        require("{" not in data["stream"].get("stop_confirm", "") and
                "auto-closes" not in data["stream"].get("stop_cancel_hint", "") and
                "自动关闭" not in data["stream"].get("stop_cancel_hint", ""),
                f"exit confirmation copy in {locale} still depends on the exit chord")

    print("stream controls/quality tests passed")


if __name__ == "__main__":
    main()
