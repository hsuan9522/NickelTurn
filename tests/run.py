#!/usr/bin/env python3
"""檢查外掛與各版韌體是否相容。由 test.sh 在 Docker 內執行。

第 1 層：src/nickelturn_plugin.c 列出的函式，韌體裡是否都有。
第 2 層：以 qemu 載入韌體的 libnickel 與外掛，確認能啟動、有按鈕，
        並逐一拿掉每個函式，確認外掛不會當機。
不會測試真正的切換排版，那仍需要實機。
"""

import concurrent.futures
import hashlib
import os
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

WORK = Path("/work")
FIRMWARE_CACHE = WORK / ".cache/firmware"
TEMP = Path("/tmp/nickelturn")
CROSS = "arm-nickel-linux-gnueabihf-"
SYSROOT = Path("/tc/arm-nickel-linux-gnueabihf/arm-nickel-linux-gnueabihf/sysroot")
LIBRARY_DIRS = ("usr/local/Kobo", "usr/local/Qt-5.2.1-arm/lib", "usr/lib", "lib")
LIBNICKEL = "usr/local/Kobo/libnickel.so.1.0.0"
PLUGIN = "usr/local/Kobo/imageformats/libnickelturn.so"
LOG = "mnt/onboard/.adds/nickel-turn/nickel-turn.log"
# 更新檔只含有變動的檔案，這幾個原本就在機器裡，改用 NickelTC 附的版本。
# libz 一起換，因為 NickelTC 的 libpng 需要較新的 libz。
BASE_LIBRARIES = ("libpng16.so.16", "libz.so.1", "libcrypto.so.1.0.0")
SHOW_DIALOG = "_ZN25ConfirmationDialogFactory12showOKDialogERK7QStringS2_"
TOUCH_LABEL = "_ZN10TouchLabelC1EP7QWidget6QFlagsIN2Qt10WindowTypeEE"
MENU_PREFIX = "_ZN15ReadingMenuViewC1"


def run(*command, **options):
    return subprocess.run([str(part) for part in command], check=True, **options)


def output(*command):
    return run(*command, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout.decode("utf-8", "replace")


def is_elf(path):
    if path.is_symlink() or not path.is_file():
        return False
    with path.open("rb") as stream:
        return stream.read(4) == b"\x7fELF"


def source_symbols():
    """從原始碼取得 {函式名稱: 是否為 hook}，避免另外維護一份清單。"""
    source = (WORK / "src/nickelturn_plugin.c").read_text("utf-8")
    symbols = {}
    for kind, name in re.findall(r'\.(sym|name)\s*=\s*"(_Z\w+)"', source):
        symbols[name] = symbols.get(name, False) or kind == "sym"
    if not symbols:
        sys.exit("錯誤：在 src/nickelturn_plugin.c 找不到任何函式名稱。")
    return symbols


def firmware_message():
    source = (WORK / "src/nickelturn.cc").read_text("utf-8")
    match = re.search(r'kDialogMessages = \{\s*"([^"]+)"', source)
    if match is None:
        sys.exit("錯誤：在 src/nickelturn.cc 找不到不相容提示的文字。")
    return match.group(1)


def firmware_list():
    rows = []
    for line in (WORK / "tests/firmware.tsv").read_text("utf-8").splitlines():
        if line and not line.startswith("#"):
            name, url, digest, missing = line.split("\t")
            rows.append((name, url.rsplit("/", 1)[1], digest, set(filter(None, missing.split(",")))))
    return rows


def build(plugin):
    """在暫存資料夾建置，不動到專案內的檔案。"""
    build_dir = TEMP / "build"
    build_dir.mkdir(parents=True)
    if plugin is None:
        shutil.copy(str(WORK / "Makefile"), str(build_dir))
        for name in ("src", "NickelHook"):
            shutil.copytree(str(WORK / name), str(build_dir / name),
                            ignore=shutil.ignore_patterns("*.o", "*.moc", "*.json", ".git"))
        run("make", "-C", build_dir, "all", "NT_BUILD=full", "VERSION=test", stdout=subprocess.DEVNULL)
        plugin = build_dir / "libnickelturn.so"
    else:
        plugin = WORK / plugin
    flags = output(CROSS + "pkg-config", "--cflags", "--libs", "Qt5Widgets").split()
    run(CROSS + "g++", "-std=gnu++11", "-fPIC", "-march=armv7-a", "-mfpu=neon", "-mfloat-abi=hard",
        WORK / "tests/harness.cc", "-o", build_dir / "harness", *flags, "-ldl")
    return plugin.read_bytes()


def prepare_root(name, archive, digest):
    """解開韌體，補上開機時才有的連結與檔案，成為可以 chroot 的環境。"""
    package = FIRMWARE_CACHE / archive
    sha256 = hashlib.sha256()
    with package.open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            sha256.update(block)
    if sha256.hexdigest() != digest:
        raise RuntimeError("{} 的 SHA-256 不符，請刪除後重新下載".format(package.relative_to(WORK)))
    root = TEMP / "roots" / name
    root.mkdir(parents=True)
    with zipfile.ZipFile(str(package)) as bundle, bundle.open("KoboRoot.tgz") as stream:
        tar = subprocess.Popen(["tar", "xz", "-C", str(root), "./lib", "./usr/lib", "./usr/local/Kobo",
                                "./usr/local/Qt-5.2.1-arm", "./usr/local/Trolltech"], stdin=subprocess.PIPE)
        shutil.copyfileobj(stream, tar.stdin, 1 << 20)
        tar.stdin.close()
        if tar.wait() != 0:
            raise RuntimeError("無法解開韌體 " + archive)

    for library in BASE_LIBRARIES:
        found = next(path for path in (SYSROOT / "usr/lib" / library, SYSROOT / "lib" / library) if path.exists())
        for directory in LIBRARY_DIRS:
            target = root / directory / library
            if target.exists() or target.is_symlink():
                target.unlink()
        shutil.copy(str(found), str(root / "usr/lib" / library))
    # 機器開機時由 ldconfig 建立的 SONAME 連結。
    for directory in LIBRARY_DIRS:
        files = [path for path in (root / directory).glob("*.so*") if is_elf(path)]
        if not files:
            continue
        current = None
        for line in output(CROSS + "readelf", "-d", *files).splitlines():
            if line.startswith("File: "):
                current = Path(line[6:])
            elif "(SONAME)" in line:
                link = current.with_name(line.split("[")[1].split("]")[0])
                if not link.exists() and not link.is_symlink():
                    link.symlink_to(current.name)
    loader = root / "lib/ld-linux.so.3"
    if not loader.exists():
        loader.symlink_to(next((root / "lib").glob("ld-2*.so")).name)

    platforms = root / "usr/local/Kobo/platforms"
    platforms.mkdir(exist_ok=True)
    shutil.copy(str(SYSROOT / "usr/plugins/platforms/libqoffscreen.so"), str(platforms))
    for directory in ("dev", "proc", "tmp", "mnt/onboard", "usr/local/Kobo/imageformats"):
        (root / directory).mkdir(parents=True, exist_ok=True)
    for device in ("null", "zero", "urandom"):
        run("cp", "-a", "/dev/" + device, root / "dev" / device)
    # Nickel 判斷機型時會讀這個檔案，沒有就會當機。
    (root / "proc/version").write_text("Linux version 4.1.15 (test)\n")
    shutil.copy("/usr/bin/qemu-arm-static", str(root / "qemu"))
    shutil.copy(str(TEMP / "build/harness"), str(root / "harness"))
    return root


def dynamic_symbols(path):
    defined, undefined = {}, set()
    for line in output(CROSS + "readelf", "--dyn-syms", "-W", path).splitlines():
        fields = line.split()
        if len(fields) >= 8 and fields[0][:-1].isdigit():
            name = fields[7].split("@")[0]
            if fields[6] == "UND":
                undefined.add(name)
            else:
                defined[name] = int(fields[2], 0)
    return defined, undefined


def check_symbols(root, symbols):
    """第 1 層。回傳 (缺少的函式, 有函式但無法 hook 的函式)。"""
    defined, undefined = dynamic_symbols(root / LIBNICKEL)
    slots = {line.split()[-1] for line in output(CROSS + "readelf", "-rW", root / LIBNICKEL).splitlines()
             if "R_ARM_JUMP_SLOT" in line}
    # 屬於 QtWebKit 等相依函式庫的函式，libnickel 只引用而不定義。
    external = {}
    if any(name not in defined and name in undefined for name in symbols):
        for path in (root / "usr/local/Trolltech").glob("*/lib/libQt*.so.*"):
            if is_elf(path):
                external.update(dynamic_symbols(path)[0])
    missing = {name for name in symbols
               if name not in defined and not (name in undefined and name in external)}
    unhookable = {name for name, hook in symbols.items() if hook and name not in missing and name not in slots}
    return missing, unhookable


def simulate(root, plugin, label):
    """第 2 層的一次執行。每次使用獨立的環境（以 hard link 複製，幾乎不佔空間）。"""
    sandbox = TEMP / "runs" / label
    sandbox.parent.mkdir(parents=True, exist_ok=True)
    run("cp", "-al", root, sandbox)
    try:
        target = sandbox / PLUGIN
        if target.exists():
            target.unlink()
        target.write_bytes(plugin)
        environment = {
            "LD_LIBRARY_PATH": ":".join("/" + directory for directory in LIBRARY_DIRS),
            "QT_PLUGIN_PATH": "/usr/local/Kobo",
            "QT_QPA_PLATFORM": "offscreen",
            "PATH": "/usr/sbin:/usr/bin:/sbin:/bin",
        }
        try:
            process = subprocess.run(["chroot", str(sandbox), "/qemu", "/harness", "/" + PLUGIN],
                                     env=environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
            text, code = process.stdout.decode("utf-8", "replace"), process.returncode
        except subprocess.TimeoutExpired as error:
            text, code = (error.stdout or b"").decode("utf-8", "replace") + "\n逾時", -1
        log_path = sandbox / LOG
        log = log_path.read_text("utf-8", "replace") if log_path.exists() else ""
    finally:
        shutil.rmtree(str(sandbox))
    lines = [line[5:] for line in text.splitlines() if line.startswith("TEST ")]
    return {
        "text": text,
        "log": log,
        "finished": code == 0 and "finished" in lines,
        "button": any(line.startswith("button=") and line != "button=none" for line in lines),
        "texts": [line[5:] for line in lines if line.startswith("text=")],
        "ready": "initialization complete" in log,
        "disabled": "firmware is incompatible" in log,
    }


def problems_in(result, removed, message, menu_hooked):
    """比對一次執行的結果；removed 為 None 時代表完整的韌體。"""
    if not result["finished"]:
        return "當機或沒有跑完"
    if result["ready"] == result["disabled"]:
        return "初始化沒有正常結束"
    if removed is None and not result["ready"]:
        return "外掛自行停用"
    expect_button = result["ready"] and removed != TOUCH_LABEL
    if result["button"] != expect_button:
        return "沒有直橫按鈕" if expect_button else "已停用卻仍有直橫按鈕"
    expect_dialog = not expect_button and menu_hooked and removed != SHOW_DIALOG
    if (message in result["texts"]) != expect_dialog:
        return "沒有顯示不相容提示" if expect_dialog else "不該出現不相容提示"
    return None


def show_failure(result):
    for title, content in (("nickel-turn.log", result["log"]), ("執行輸出", result["text"])):
        print("    --- {}（最後 15 行）".format(title))
        for line in [line for line in content.splitlines() if not line.startswith("FT_New_Face")][-15:] or ["（空的）"]:
            print("    " + line)


def main():
    if len(sys.argv) > 2:
        sys.exit("用法：sh test.sh [--plugin 專案內的 libnickelturn.so]")
    symbols, message, firmwares = source_symbols(), firmware_message(), firmware_list()
    shutil.rmtree(str(TEMP), ignore_errors=True)
    print("建置外掛…", flush=True)
    plugin = build(sys.argv[1] if len(sys.argv) == 2 else None)

    failures = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 2) as pool:
        print("解開 {} 份韌體…".format(len(firmwares)), flush=True)
        roots = list(pool.map(lambda row: prepare_root(*row[:3]), firmwares))
        for (name, _, _, expected), root in zip(firmwares, roots):
            print("\n== 韌體 {}".format(name))
            missing, unhookable = check_symbols(root, symbols)
            bad = [("缺少", missing - expected), ("已不再缺少，請更新 tests/firmware.tsv", (expected & set(symbols)) - missing),
                   ("tests/firmware.tsv 列出但外掛沒有使用", expected - set(symbols)), ("無法 hook", unhookable)]
            if any(names for _, names in bad):
                failures += 1
                print("  ✗ 函式檢查")
                for reason, names in bad:
                    for symbol in sorted(names):
                        print("    {}：{}".format(reason, symbol))
            else:
                print("  ✓ 函式檢查：{} 個都符合預期（{} 個已知缺少，外掛有替代做法）".format(
                    len(symbols), len(missing)))

            normal = simulate(root, plugin, name + "-normal")
            menu_symbols = {symbol for symbol in symbols if symbol.startswith(MENU_PREFIX) and symbol not in missing}
            problem = problems_in(normal, None, message, bool(menu_symbols))
            if problem:
                failures += 1
                print("  ✗ 模擬啟動：" + problem)
                show_failure(normal)
                continue
            print("  ✓ 模擬啟動：初始化完成，閱讀選單有直橫按鈕")

            # 把外掛內的函式名稱改掉一個字，外掛就會找不到該函式。
            jobs = {}
            absent = [symbol for symbol in symbols if symbol.encode() + b"\0" not in plugin]
            if absent:
                failures += 1
                print("  ✗ 缺少函式時：外掛檔案與目前的原始碼不符，沒有 " + "、".join(absent))
                continue
            for index, symbol in enumerate(sorted(set(symbols) - missing)):
                old = symbol.encode() + b"\0"
                broken = plugin.replace(old, b"_X" + old[2:])
                jobs[symbol] = pool.submit(simulate, root, broken, "{}-{}".format(name, index))
            failed, disabled = [], 0
            for symbol, job in jobs.items():
                result = job.result()
                disabled += result["disabled"]
                problem = problems_in(result, symbol, message, bool(menu_symbols - {symbol}))
                if problem:
                    failed.append((symbol, problem, result))
            if failed:
                failures += 1
                print("  ✗ 缺少函式時：{} 個當中有 {} 個不正確".format(len(jobs), len(failed)))
                for symbol, problem, _ in failed:
                    print("    {}：{}".format(symbol, problem))
                show_failure(failed[0][2])
            else:
                print("  ✓ 缺少函式時：逐一拿掉 {} 個，都沒有當機（{} 個會停用外掛，{} 個只少部分功能）".format(
                    len(jobs), disabled, len(jobs) - disabled))
    shutil.rmtree(str(TEMP), ignore_errors=True)
    if failures:
        print("\n測試失敗：{} 項不正確。".format(failures))
        return 1
    print("\n全部通過。切換排版、翻頁方向與畫面仍需實機確認。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
