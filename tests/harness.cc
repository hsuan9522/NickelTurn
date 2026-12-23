// 在 qemu 中代替 Nickel：載入韌體的 libnickel 與外掛、建立閱讀選單，再把結果印給 run.py 判讀。
#include <QtCore/QTimer>
#include <QtCore/QVariant>
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>
#include <dlfcn.h>
#include <elf.h>
#include <link.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// 讀取 libnickel 目前呼叫該函式時會跳到的位址；外掛 hook 成功後就是外掛的函式。
// 與 Nickel 自己的呼叫路徑相同，因此也能測到 hook 有沒有裝上。
static void *callTarget(void *library, const char *name) {
    struct link_map *map = nullptr;
    if (dlinfo(library, RTLD_DI_LINKMAP, &map) != 0)
        return nullptr;
    const Elf32_Rel *relocations = nullptr;
    const Elf32_Sym *symbols = nullptr;
    const char *strings = nullptr;
    size_t bytes = 0;
    for (const Elf32_Dyn *entry = map->l_ld; entry->d_tag != DT_NULL; ++entry) {
        if (entry->d_tag == DT_JMPREL)
            relocations = reinterpret_cast<const Elf32_Rel *>(entry->d_un.d_ptr);
        else if (entry->d_tag == DT_PLTRELSZ)
            bytes = entry->d_un.d_val;
        else if (entry->d_tag == DT_SYMTAB)
            symbols = reinterpret_cast<const Elf32_Sym *>(entry->d_un.d_ptr);
        else if (entry->d_tag == DT_STRTAB)
            strings = reinterpret_cast<const char *>(entry->d_un.d_ptr);
    }
    for (size_t i = 0; i < bytes / sizeof(Elf32_Rel); ++i) {
        const Elf32_Sym &symbol = symbols[ELF32_R_SYM(relocations[i].r_info)];
        if (strcmp(strings + symbol.st_name, name) == 0)
            return *reinterpret_cast<void **>(map->l_addr + relocations[i].r_offset);
    }
    return nullptr;
}

static void report() {
    foreach (QWidget *widget, QApplication::allWidgets()) {
        const QString text = widget->property("text").toString();
        if (!text.isEmpty())
            printf("TEST text=%s\n", text.simplified().toUtf8().constData());
    }
    puts("TEST finished");
    fflush(stdout);
    // 略過 libnickel 的全域解構；它預期完整的 Nickel 環境。
    _exit(0);
}

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 2)
        return 2;
    QApplication app(argc, argv);
    void *nickel = dlopen("libnickel.so.1.0.0", RTLD_NOW | RTLD_GLOBAL);
    if (nickel == nullptr) {
        printf("TEST error=libnickel: %s\n", dlerror());
        return 1;
    }
    if (dlopen(argv[1], RTLD_NOW) == nullptr) {
        printf("TEST error=plugin: %s\n", dlerror());
        return 1;
    }

    // 私有類別，大小未知；配置得比實際需要大。
    void *menu = calloc(1, 4096);
    QWidget parent;
    typedef void (*Constructor)(void *, QWidget *, const QByteArray &, bool);
    typedef void (*LegacyConstructor)(void *, QWidget *, bool);
    if (void *target = callTarget(nickel, "_ZN15ReadingMenuViewC1EP7QWidgetRK10QByteArrayb")) {
        reinterpret_cast<Constructor>(target)(menu, &parent, QByteArray(), false);
    } else if (void *target = callTarget(nickel, "_ZN15ReadingMenuViewC1EP7QWidgetb")) {
        reinterpret_cast<LegacyConstructor>(target)(menu, &parent, false);
    } else {
        puts("TEST error=no known ReadingMenuView constructor");
        return 1;
    }
    QWidget *button = static_cast<QWidget *>(menu)->findChild<QWidget *>("nickelTurnToggleButton");
    printf("TEST button=%s\n", button == nullptr ? "none" : button->metaObject()->className());

    // 外掛的 timer 每 250 ms 執行一次；等它顯示完提示再檢查。
    QTimer::singleShot(900, []() { report(); });
    return app.exec();
}
