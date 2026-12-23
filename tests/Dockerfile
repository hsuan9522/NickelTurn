# 測試環境：NickelTC 編譯器，加上可在電腦上執行 Kobo（ARM）程式的 qemu。
FROM ubuntu:24.04 AS qemu
RUN apt-get update && apt-get install -y --no-install-recommends qemu-user-static

FROM ghcr.io/pgaskin/nickeltc:1.0
COPY --from=qemu /usr/bin/qemu-arm-static /usr/bin/qemu-arm-static
ENTRYPOINT ["python3", "-B", "/work/tests/run.py"]
