#!/usr/bin/env python3
"""Guard the release-first installation guidance for users and AI agents."""

from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")


def require(condition: bool, message: str) -> None:
    if not condition:
        raise SystemExit(f"FAIL: {message}")


def main() -> None:
    readme = read("README.md")
    agents = read("AGENTS.md")
    building = read("docs/BUILDING.zh-CN.md")
    development = read("docs/development.md")
    ai = read("AI_INSTALL.md")
    docs_index = read("docs/README.zh-CN.md")

    require("AI_INSTALL.md" in readme and
            "releases/latest" in readme,
            "README must send installers to the latest release and the AI guide")
    require("不要" in readme and "pkg-config" in readme and
            "Windows" in readme,
            "README must warn against Windows source builds and pkg-config shims")

    require("XPGO_HOST_PKG_CONFIG" in ai and
            "pkg-config" in ai and
            "Windows" in ai and
            "releases/latest/download/xpgo.nro" in ai and
            "SHA256SUMS" in ai and
            "/switch/xpgo/xpgo.nro" in ai and
            "Docker" in ai and
            "WSL2" in ai,
            "AI_INSTALL.md must give a safe release path and Windows/build guardrails")
    require("prod.keys" in ai and "token" in ai.lower(),
            "AI_INSTALL.md must forbid reading secrets during installation")

    require("## Installation Requests (read first)" in agents and
            "AI_INSTALL.md" in agents and
            "releases/latest" in agents and
            "XPGO_HOST_PKG_CONFIG" in agents,
            "AGENTS.md must route installation requests to the release and AI guide")
    require("Windows native Switch builds are" in agents,
            "AGENTS.md must mark Windows native builds unsupported")

    require("AI_INSTALL.md" in building and
            "Windows 原生" in building and
            "pkg-config" in building,
            "BUILDING must distinguish installation from development and explain the Windows guard")
    require("git clone https://github.com/LGK0204/xpgo.git" in development and
            "build/switch/xpgo.nro" in development and
            "Windows" in development,
            "development guide must point contributors at xpgo")
    require("AI_INSTALL.md" in docs_index,
            "docs index must link the AI installation guide")

    print("AI installation documentation checks passed")


if __name__ == "__main__":
    main()
