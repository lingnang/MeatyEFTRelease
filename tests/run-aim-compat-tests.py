"""Regression tests for the source-to-target aim compatibility layer.

Run on Windows with Visual Studio C++ Build Tools installed:
    python tests/run-aim-compat-tests.py
The test compiles the production config migration helpers and Ballistics.h,
then checks source-level integration guards for prediction fallback and Aimview.
"""
from pathlib import Path
import re
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "MeatyEFTRelease"
EXTERNAL = APP / "external"
CONFIG = (APP / "UI/config.cpp").read_text(encoding="utf-8-sig")
AIM = (APP / "Tarkov/Features/Aim/ReadOnlyAim.cpp").read_text(encoding="utf-8-sig")
AIMVIEW = (APP / "UI/aimview.cpp").read_text(encoding="utf-8-sig")
HANDS = (APP / "Tarkov/GameWorld/Player/PlayerHands.cpp").read_text(encoding="utf-8-sig")

def extract_function(source: str, signature: str) -> str:
    start = source.index(signature)
    brace = source.index("{", start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]

# Guard the integration behavior which depends on player snapshots and UI state.
assert 'j.contains("dmaToolkit")' in CONFIG
assert 'j["dmaToolkit"].contains("aimbot")' in CONFIG
assert 'migrateLegacyAimbotConfig(j["dmaToolkit"].at("aimbot"), aim_)' in CONFIG
assert 'migrateLegacyAimbotConfig(j.at("aimbot"), aim_)' in CONFIG
assert '{"leadLatencyMs", a.leadLatencyMs}' in CONFIG
assert '{"leadScale", a.leadScale}' in CONFIG
assert 'a.leadLatencyMs = std::isfinite' in CONFIG
assert 'a.leadScale = std::isfinite' in CONFIG
assert 'std::isfinite(leadLatencyMs)' in CONFIG
assert 'std::isfinite(aimGlobals::leadLatencyMs)' in AIM
assert 'target.safeLock = silentAim.value("safeLock"' in CONFIG
assert 'target.disableReLock = legacy.value("disableReLock"' in CONFIG
assert 'm_relockBlocked' in AIM
assert AIM.index('else if (!targetLockEnabled)') < AIM.index('else if (m_relockBlocked)')
assert 'if (!refreshed || !aimGlobals::safeLock)' in AIM
assert 'if (!freshVelocity)\n            return std::nullopt;' not in AIM
assert 'if (aimGlobals::predictionEnabled && !prediction.enabled)' not in AIM
assert 'm_targetVelocitySamples' in AIM
assert 'm_targetVelocitySamples.clear()' in AIM
assert 'speedSq > 0.09f' in AIM and 'speedSq < 400.0f' in AIM
assert 'simulation.travelTime + latencySeconds' in AIM
assert 'elapsed >= 0.03f' in AIM
BALLISTICS = (APP / "Tarkov/Features/Aim/Ballistics.h").read_text(encoding="utf-8-sig")
assert 'std::floor(mach / 0.05f)' in BALLISTICS
assert 'interpolated.z < shotDistance' in BALLISTICS
assert 'lerpMax - lerpMin > 0.001f' in BALLISTICS
assert 'output.bulletSpeed = initialSpeed * velocityFactor;' in HANDS
assert 'kMaximumAttachmentDepth = 8' in HANDS
assert 'kMaximumAttachmentItems = 64' in HANDS
assert 'sdk::WeaponTemplate::Velocity' in HANDS
g1_rows = re.findall(r"\{\s*([-\d.]+)f,\s*([-\d.]+)f\s*\}", BALLISTICS)
assert len(g1_rows) == 79
assert tuple(map(float, g1_rows[0])) == (0.0, 0.2629)
assert tuple(map(float, g1_rows[-1])) == (5.0, 0.4988)
assert 'activeAimTarget->player.instance == player.instance' in AIMVIEW
assert AIMVIEW.count('readOnlyAim.getActiveTarget()') == 1
assert 'getCorpseState().ownerName' in AIMVIEW
assert 'IM_COL32(70, 145, 255, 245)' in AIMVIEW

# Compile the actual production conversion functions and ballistic calculator.
migration = (
    extract_function(CONFIG, "static boneListIndexes mapLegacyAimbotBone(")
    + "\n"
    + extract_function(CONFIG, "static void migrateLegacyAimbotConfig(")
)
cpp = r'''
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
#include <iostream>
#include "external/nlohmann/json.hpp"
#include "Tarkov/Features/Aim/Ballistics.h"

enum boneListIndexes {
    Pelvis, Head, Neck, Spine, LForearm, LPalm, RForearm, RPalm,
    LThigh, LFoot, RThigh, RFoot, Base, LShoulder, RShoulder,
    LElbow, RElbow, LKnee, RKnee, LToe, RToe
};
enum class TargetMode { FOV, CQB };
struct aimGlobals {
    bool aimEnabled = false;
    bool predictionEnabled = false;
    bool disableReLock = false;
    bool safeLock = false;
    bool targetLock = false;
    bool aimClosestBoneToFireport = false;
    float leadLatencyMs = 30.0f;
    float leadScale = 1.0f;
    float aimFOV = 50.0f;
    int aimDistance = 100;
    boneListIndexes aiBone = Head;
    boneListIndexes pmcBone = Head;
    TargetMode targetMode = TargetMode::FOV;
};
'''
cpp += migration
cpp += r'''
int main() {
    // Legacy source bone IDs are Unity transform indices, not target enum slots.
    assert(mapLegacyAimbotBone(14) == Pelvis);
    assert(mapLegacyAimbotBone(133) == Head);
    assert(mapLegacyAimbotBone(132) == Neck);
    assert(mapLegacyAimbotBone(29) == Spine);
    assert(mapLegacyAimbotBone(36) == Spine);
    assert(mapLegacyAimbotBone(37) == Spine);
    assert(mapLegacyAimbotBone(92) == LForearm);
    assert(mapLegacyAimbotBone(94) == LPalm);
    assert(mapLegacyAimbotBone(113) == RForearm);
    assert(mapLegacyAimbotBone(115) == RPalm);
    assert(mapLegacyAimbotBone(16) == LThigh);
    assert(mapLegacyAimbotBone(18) == LFoot);
    assert(mapLegacyAimbotBone(21) == RThigh);
    assert(mapLegacyAimbotBone(23) == RFoot);
    assert(mapLegacyAimbotBone(9999) == Spine);

    // Exercise the exact legacy file nesting: dmaToolkit.aimbot.
    const nlohmann::json legacyRoot = {
        {"dmaToolkit", {{"aimbot", {
            {"enabled", true}, {"targetingMode", 2}, {"fov", 150.0},
            {"distance", 500.0}, {"bone", 37}, {"headshotAI", true},
            {"leadLatencyMs", 45.0}, {"leadScale", 1.25},
            {"disableReLock", true},
            {"silentAimCfg", {{"safeLock", true}, {"autoBone", true}}}
        }}}}
    };
    aimGlobals cfg;
    migrateLegacyAimbotConfig(legacyRoot.at("dmaToolkit").at("aimbot"), cfg);
    assert(cfg.aimEnabled && cfg.predictionEnabled);
    assert(cfg.targetMode == TargetMode::CQB);
    assert(cfg.aimFOV == 150.0f && cfg.aimDistance == 500);
    assert(cfg.aiBone == Head && cfg.pmcBone == Spine);
    assert(cfg.leadLatencyMs == 45.0f && cfg.leadScale == 1.25f);
    assert(cfg.targetLock && cfg.disableReLock && cfg.safeLock && cfg.aimClosestBoneToFireport);

    aimGlobals cqbOff;
    migrateLegacyAimbotConfig(nlohmann::json{
        {"targetingMode", 1}, {"fov", 999.0}, {"distance", 9000.0},
        {"bone", 92}, {"headshotAI", false},
        {"leadLatencyMs", 900.0}, {"leadScale", -1.0}
    }, cqbOff);
    assert(cqbOff.targetMode == TargetMode::FOV);
    assert(cqbOff.aimFOV == 200.0f && cqbOff.aimDistance == 2000);
    assert(cqbOff.aiBone == LForearm && cqbOff.pmcBone == LForearm);
    assert(cqbOff.leadLatencyMs == 250.0f && cqbOff.leadScale == 0.0f);

    // Ballistics boundary contract: reject invalid/degenerate inputs, but solve a
    // representative valid shot and return finite non-negative compensation.
    BallisticsInfo valid{800.0f, 8.0f, 7.62f, 0.3f};
    assert(valid.IsValid());
    BallisticsInfo zeroBc{800.0f, 8.0f, 7.62f, 0.0f};
    assert(!zeroBc.IsValid());
    BallisticsInfo nanSpeed{std::numeric_limits<float>::quiet_NaN(), 8.0f, 7.62f, 0.3f};
    assert(!nanSpeed.IsValid());
    auto zeroDistance = BallisticsCalculator::Simulate({0,0,0}, {0,0,0}, valid);
    assert(!zeroDistance.valid);
    auto shortDistance = BallisticsCalculator::Simulate({0,0,0}, {0,0,0.005f}, valid);
    assert(!shortDistance.valid);
    auto normalShot = BallisticsCalculator::Simulate({10,20,30}, {10,20,130}, valid);
    assert(normalShot.valid);
    assert(std::isfinite(normalShot.dropCompensation) && normalShot.dropCompensation >= 0.0f);
    assert(std::isfinite(normalShot.travelTime) && normalShot.travelTime > 0.0f);

    // Exercise short, medium and long-range trajectory boundaries.
    for (const float distance : {25.0f, 100.0f, 300.0f, 800.0f}) {
        const auto shot = BallisticsCalculator::Simulate(
            {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, distance}, valid);
        assert(shot.valid);
        assert(std::isfinite(shot.dropCompensation));
        assert(std::isfinite(shot.travelTime) && shot.travelTime > 0.0f);
    }

    std::cout << "PASS: nested legacy config migration, bone/enum conversion, clamps, and ballistic boundaries\n";
}
'''

with tempfile.TemporaryDirectory(prefix="meaty-aim-compat-") as temporary:
    temp = Path(temporary)
    source = temp / "aim-compat-test.cpp"
    exe = temp / "aim-compat-test.exe"
    source.write_text(cpp, encoding="utf-8")

    # Prefer an already initialized VS developer shell; otherwise initialize
    # the installed x64 toolchain explicitly for GitHub-hosted Windows runners.
    command = f'cl /nologo /std:c++20 /EHsc /I"{APP}" /I"{EXTERNAL}" "{source}" /Fe:"{exe}"'
    try:
        subprocess.run(command, cwd=temp, shell=True, check=True)
    except (FileNotFoundError, subprocess.CalledProcessError):
        vswhere = shutil.which("vswhere")
        if not vswhere:
            candidate = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft Visual Studio/Installer/vswhere.exe"
            if candidate.exists():
                vswhere = str(candidate)
        if not vswhere:
            raise RuntimeError("vswhere.exe was not found; cannot initialize the Visual Studio C++ toolchain")
        dev_scripts = subprocess.check_output([
            vswhere, "-latest", "-products", "*",
            "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
            "-find", r"Common7\Tools\VsDevCmd.bat"
        ], text=True).splitlines()
        if not dev_scripts:
            raise RuntimeError("Visual Studio C++ Build Tools or VsDevCmd.bat were not found")
        vsdevcmd = dev_scripts[0].strip()
        command = f'call "{vsdevcmd}" -arch=x64 -host_arch=x64 >nul && cl /nologo /std:c++20 /EHsc /I"{APP}" /I"{EXTERNAL}" "{source}" /Fe:"{exe}"'
        subprocess.run(command, cwd=temp, shell=True, check=True)
    subprocess.run([str(exe)], cwd=temp, check=True)
print("PASS: Aim compatibility source integration guards")
