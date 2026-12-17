"""Validate selected public Android builds before copying them to the release folder."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess


ROOT = Path(__file__).resolve().parents[1]
ARTIFACTS = ROOT / "Artifacts"


def setting(path, key):
    match = re.search(rf"^{key}=(\S+)\s*$", path.read_text(encoding="utf-8-sig"), re.MULTILINE)
    if not match:
        raise ValueError(f"Missing {key} in {path}")
    return match.group(1)


def build_tools():
    sdk = Path(os.environ.get("ANDROID_HOME", Path.home() / "AppData/Local/Android/Sdk"))
    versions = [v for v in (sdk / "build-tools").iterdir()
                if re.fullmatch(r"\d+\.\d+\.\d+", v.name)
                and (v / "aapt.exe").is_file() and (v / "apksigner.bat").is_file()]
    if not versions:
        raise FileNotFoundError("Install Android SDK build-tools or pass --tools.")
    return max(versions, key=lambda v: tuple(map(int, v.name.split("."))))


def certificate(tools, path):
    result = subprocess.check_output([tools / "apksigner.bat", "verify", "--print-certs", path.name], cwd=path.parent,
                                     encoding="utf-8", errors="replace")
    digests = re.findall(r"certificate SHA-256 digest: ([0-9a-fA-F]{64})", result)
    if len(digests) != 1:
        raise ValueError(f"Expected one signing certificate in {path}")
    return digests[0]


def digest(path):
    result = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            result.update(block)
    return result.hexdigest()


def verify_manifest(tools, apk, os6):
    # Development builds need the app-scoped directory too. UAT can override the
    # project setting, so check the packaged Activity metadata instead of the ini.
    tree = subprocess.check_output([tools / "aapt.exe", "dump", "xmltree", apk.name, "AndroidManifest.xml"],
                                   cwd=apk.parent, encoding="utf-8", errors="replace")
    entries = re.split(r"(?m)^\s*E: ", tree)
    key = '"com.epicgames.unreal.GameActivity.bUseExternalFilesDir"'
    matches = [entry for entry in entries if entry.startswith("meta-data ") and key in entry]
    if len(matches) != 1 or not re.search(r"android:value\(0x[0-9a-f]+\)=\(type 0x12\)0x(?:ffffffff|1)\b",
                                           matches[0], re.I):
        raise ValueError(f"APK does not select app-scoped storage for settings and saved routines: {apk}")
    if os6:
        if not any(entry.startswith("uses-permission ") and '"com.picovr.permission.HAND_TRACKING"' in entry
                   for entry in entries):
            raise ValueError(f"OS 6 APK lacks the hand tracking permission: {apk}")
        tracking = [entry for entry in entries if entry.startswith("meta-data ") and '"handtracking"' in entry]
        if len(tracking) != 1 or not re.search(r"android:value\(0x[0-9a-f]+\)=\(type 0x10\)0x1\b", tracking[0], re.I):
            raise ValueError(f"OS 6 APK does not enable hand tracking: {apk}")


def verify(tools, apk, settings, code, version):
    # aapt can reject a non-ASCII absolute path on Windows. Supply just the filename.
    badging = subprocess.check_output([tools / "aapt.exe", "dump", "badging", apk.name], cwd=apk.parent,
                                      encoding="utf-8", errors="replace").splitlines()
    package = setting(settings, "PackageName")
    expected = (f"package: name='{package}' versionCode='{code}' versionName='{version}'",
                f"sdkVersion:'{setting(settings, 'MinSDKVersion')}'",
                f"targetSdkVersion:'{setting(settings, 'TargetSDKVersion')}'",
                "native-code: 'arm64-v8a'")
    if not badging or not badging[0].startswith(expected[0]) or not all(line in badging for line in expected[1:]):
        raise ValueError(f"Wrong variant, API levels, ABI or version in {apk}. Expected {expected}")
    verify_manifest(tools, apk, package == "com.kagurayami.pillowstars.spacepro")
    return certificate(tools, apk)


def verify_os6_hands(stage, assets):
    game = (stage / "Config/DefaultGame.ini").read_text(encoding="utf-8-sig")
    engine = stage / "Config/DefaultEngine.ini"
    if (not re.search(r"(?m)^\[PillowStars\.OS6\]\s+Enabled=True\s*$", game)
            or setting(engine, "bIsHandTrackingUsed") != "True"
            or setting(engine, "bIsPICOHandTrackingModuleUsed") != "False"):
        raise ValueError(f"Unexpected OS 6 OpenXR hand provider settings: {stage}")
    required = ["/openxrhandtracking/openxrhandtracking.uplugin"]
    for side in ("left", "right"):
        required.extend(f"/meshes/hand/{side}/sk_hand_{side[0]}.{ext}" for ext in ("uasset", "uexp"))
    for suffix in required:
        if not any(path.endswith(suffix) for path in assets):
            raise ValueError(f"Missing OS 6 hand resource {suffix} in {stage}")


def verify_staging(target, checksum):
    stage = ROOT / "Intermediate" / target / "arm64"
    built = stage / "Binaries/Android/PillowStars-arm64.apk"
    if not built.is_file() or digest(built) != checksum:
        raise ValueError(f"Archive differs from the {target} public staging build.")
    manifest = stage / "Saved/StagedBuilds/Android_ASTC/Manifest_UFSFiles_Android.txt"
    assets = {line.split("\t", 1)[0].replace("\\", "/").lower()
              for line in manifest.read_text(encoding="utf-8-sig").splitlines()}
    required = {"pillowstars/content/fonts/pillowsans.otf",
                "pillowstars/content/fonts/pillowsans-medium.ttf",
                "pillowstars/content/pillowstars/room/m_firelight.uasset",
                "pillowstars/content/pillowstars/companion/m_companioncontact.uasset",
                "pillowstars/content/pillowstars/companion/motion/companionrig.uasset"}
    if any("/localavatars/" in path for path in assets) or not required.issubset(assets):
        raise ValueError(f"Private assets or missing public assets in {manifest}")
    if target == "SpacePro":
        verify_os6_hands(stage, assets)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tools", type=Path, help="Windows Android SDK build-tools version directory")
    parser.add_argument("--previous", help="Compare certificates against this earlier archived version")
    parser.add_argument("--target", choices=("OS6", "PICO4Pro"), help="Prepare a single platform (default: both)")
    args = parser.parse_args()
    tools = args.tools or build_tools()
    settings = ROOT / "Config/DefaultEngine.ini"
    code = setting(settings, "StoreVersion")
    version = setting(ROOT / "Config/DefaultGame.ini", "ProjectVersion")
    for value in (version, args.previous):
        if value is not None and not re.fullmatch(r"\d+(?:\.\d+)+", value):
            parser.error(f"Invalid version {value}")
    output = ARTIFACTS / "Release" / version
    copies = []
    for name, subdir, config, suffix in (
        ("PICO4Pro", "", settings, ""),
        ("OS6", "SpacePro", ROOT / "Config/Variants/SpacePro/AndroidEngine.ini", "-spacepro"),
    ):
        if args.target and args.target != name:
            continue
        folder = ARTIFACTS / "Android" / subdir
        apk = folder / version / "PillowStars-arm64.apk"
        signer = verify(tools, apk, config, code, version + suffix)
        if args.previous and signer != certificate(tools, folder / args.previous / apk.name):
            raise ValueError(f"Signing certificate changed for {name} since {args.previous}.")
        target = output / f"PillowStars-{version}-{name}-arm64.apk"
        checksum = digest(apk)
        verify_staging(subdir or "Pico4", checksum)
        if target.exists() and digest(target) != checksum:
            raise FileExistsError(f"Existing release file has different content: {target}")
        copies.append((apk, target, checksum))

    output.mkdir(parents=True, exist_ok=True)
    for source, target, checksum in copies:
        if not target.exists():
            shutil.copy2(source, target)
        if digest(target) != checksum:
            raise IOError(f"Release copy differs from {source}")
        print(f"{checksum}  {target.name}")


if __name__ == "__main__":
    main()
