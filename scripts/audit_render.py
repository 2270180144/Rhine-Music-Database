"""检查成品中 Qt RCC 的 UTF-16BE 资源名，包括必须保留的渲染路径。"""


def audit_render(binary, platform):
    apple = platform in ("macOS", "iOS")
    groups = [
        (True, "opticalSurface.frag.qsb opticalQuad.vert.qsb opticalFinalFragment.frag.qsb"),
        (not apple, "fsr1_easu.frag.qsb fsr1_rcas.frag.qsb quad.vert.qsb "
                    "aaFragment.frag.qsb taa.frag.qsb copyColor.frag.qsb"),
        (apple, "opticalClearMotion.frag.qsb resolve.frag.qsb present.frag.qsb"),
        (platform == "Linux", "opticalWarp.frag.qsb opticalWarpEarly.frag.qsb "
                              "opticalWarpLate.frag.qsb opticalWarpDebug.frag.qsb"),
        (platform == "macOS", "menubar-infinity.svg menubar-infinity.png"),
    ]
    errors = []
    for expected, names in groups:
        for name in names.split():
            if (name.encode("utf-16-be") in binary) != expected:
                errors.append(("missing " if expected else "unexpected ") + name)
    assert not errors, f"{platform}: {', '.join(errors)}"
