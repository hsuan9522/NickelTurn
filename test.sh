#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PLUGIN=

usage() {
    printf '用法：sh test.sh [--plugin libnickelturn.so]\n'
    printf '檢查外掛與 tests/firmware.tsv 列出的韌體是否相容，需要 Docker。\n'
    printf '預設會建置目前的原始碼來測試；--plugin 改為測試專案資料夾內既有的檔案。\n'
    printf '第一次執行會從 Kobo 官方下載韌體（約 430 MB），存放在 .cache/firmware。\n'
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        -h|--help)
            usage
            exit 0
            ;;
        --plugin)
            if [ "$#" -lt 2 ] || [ ! -f "$SCRIPT_DIR/$2" ]; then
                printf '錯誤：--plugin 後面要接專案資料夾內的檔案。\n' >&2
                exit 2
            fi
            PLUGIN=$2
            shift 2
            ;;
        *)
            printf '錯誤：不支援的參數 %s。\n' "$1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

if [ ! -f "$SCRIPT_DIR/NickelHook/nh.c" ]; then
    printf '錯誤：缺少 NickelHook，請先執行 git submodule update --init --recursive。\n' >&2
    exit 1
fi

CACHE=$SCRIPT_DIR/.cache/firmware
mkdir -p "$CACHE"
TAB=$(printf '\t')
tr -d '\r' < "$SCRIPT_DIR/tests/firmware.tsv" | grep -v '^#' | while IFS=$TAB read -r name url _; do
    [ -n "$url" ] || continue
    file=$CACHE/${url##*/}
    if [ ! -f "$file" ]; then
        printf '下載韌體 %s…\n' "$name"
        curl -fL --retry 3 -o "$file.part" "$url"
        mv "$file.part" "$file"
    fi
done

DOCKER_DIR=$SCRIPT_DIR
if [ -n "${MSYSTEM:-}" ]; then
    # Git Bash 會改寫傳給 Docker 的 POSIX 路徑（例如 /work）。
    DOCKER_DIR=$(cygpath -m "$SCRIPT_DIR")
    export MSYS_NO_PATHCONV=1
fi

printf '準備測試環境（第一次要下載編譯器映像檔，可能要幾分鐘）…\n'
docker build --platform=linux/amd64 --tag=nickelturn-test "$DOCKER_DIR/tests"

exec docker run --rm --platform=linux/amd64 --volume="$DOCKER_DIR:/work:ro" \
    nickelturn-test ${PLUGIN:+"$PLUGIN"}
