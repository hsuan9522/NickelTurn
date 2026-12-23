#include <NickelHook.h>
#include "nickelturn_log.h"

// 外掛描述維持 C 語言。NickelTC 的舊 C++ 編譯器無法編譯
// NickelHook(...) 巨集所使用的 designated initializer。
extern int nickelturn_initialize(void);
extern bool nickelturn_uninstall(void);
extern void *nickelturn_original_webkit_add_css_to_html;
extern void *nickelturn_kepub_add_css_to_html;
extern void *nickelturn_update_html_css;
extern void *nickelturn_reload_chapter;
extern void *nickelturn_custom_web_view_page;
extern void *nickelturn_web_page_trigger_action;
extern void *nickelturn_webkit_web_view;
extern void *nickelturn_custom_set_page_progression_direction;
extern void *nickelturn_original_reading_view_left_to_right_page_progress_direction;
extern void *nickelturn_bookmark_for_current_location;
extern void *nickelturn_bookmark_shared_data_destructor;
extern void *nickelturn_scobject_destructor;
extern void *nickelturn_reading_view_go_to_bookmark;
extern void *nickelturn_original_content_get_book_id;
extern void *nickelturn_content_get_book_id;
extern void *nickelturn_kepub_render_shortcover;
extern void *nickelturn_original_webkit_set_writing_direction;
extern void *nickelturn_kepub_set_writing_direction;
extern void *nickelturn_webkit_set_writing_direction;
extern void *nickelturn_original_reading_menu_view_constructor;
extern void *nickelturn_original_reading_menu_view_legacy_constructor;
extern void *nickelturn_original_quick_turn_event_filter_constructor;
extern void *nickelturn_reading_view_left_to_right_writing_direction;
extern void *nickelturn_reading_menu_view_font_button;
extern void *nickelturn_reading_menu_view_stats_button;
extern void *nickelturn_original_breadcrumb_slider_constructor;
extern void *nickelturn_original_reading_menu_scrubber_controller_constructor;
extern void *nickelturn_scrubber_view_left_button;
extern void *nickelturn_scrubber_view_right_button;
extern void *nickelturn_scrubber_controller_prev_chapter;
extern void *nickelturn_scrubber_controller_next_chapter;
extern void *nickelturn_breadcrumb_slider_set_thick_line_enabled;
extern void *nickelturn_breadcrumb_slider_set_inverse_thick_line_enabled;
extern void *nickelturn_touch_label_constructor;
extern void *nickelturn_touch_label_set_deselected_pixmap;
extern void *nickelturn_touch_label_set_selected_pixmap;
extern void *nickelturn_confirmation_dialog_factory_show_ok_dialog;

static struct nh_info NickelTurn = {
    .name = "NickelTurn",
    .desc = "KEPUB vertical/horizontal layout toggle",
    .uninstall_flag = "/mnt/onboard/.adds/nickel-turn/uninstall",
    // 啟動時 crash 會留下 .failsafe library，供下一次開機自動復原。
    .failsafe_delay = 20,
};

// 所有項目都設為 optional：缺少任何一個時 NickelHook 若直接中止，nickelturn_initialize 就不會
// 執行，使用者也看不到不相容提示。必要項目改由 nickelturn_initialize 檢查；缺少時
// g_runtime_ready 保持 false，已安裝的 hook 只轉呼叫原生函式。
static struct nh_hook NickelTurnHook[] = {
    // ！！韌體升級檢查點：NickelHook 以這些 mangled symbol 名稱解析／替換函式。
    // 新版若改名、移除或改變 hook ABI，需依新 libnickel 更新名稱與實作，
    // 並同步檢查 nickelturn.cc 的 dlsym 清單、caller guard 和函式型別。
    {
        .sym = "_ZN10WebkitView12addCssToHtmlE7QString",
        .sym_new = "NickelTurnWebkitAddCssToHtml",
        .lib = "libnickel.so.1",
        .out = &nickelturn_original_webkit_add_css_to_html,
        .desc = "NickelTurn KEPUB CSS handoff",
        .optional = true,
    },
    {
        .sym = "_ZNK7Content9getBookIdEv",
        .sym_new = "NickelTurnContentGetBookId",
        .lib = "libnickel.so.1",
        .out = &nickelturn_original_content_get_book_id,
        .desc = "NickelTurn active KEPUB ContentID observation",
        .optional = true,
    },
    {
        .sym = "_ZN10WebkitView19setWritingDirectionE16WritingDirection",
        .sym_new = "NickelTurnWebkitSetWritingDirection",
        .lib = "libnickel.so.1",
        .out = &nickelturn_original_webkit_set_writing_direction,
        .desc = "NickelTurn active KEPUB writing direction observation",
        .optional = true,
    },
    {
        .sym = "_ZNK11ReadingView32leftToRightPageProgressDirectionEv",
        .sym_new = "NickelTurnReadingViewLeftToRightPageProgressDirection",
        .lib = "libnickel.so.1",
        .out = &nickelturn_original_reading_view_left_to_right_page_progress_direction,
        .desc = "NickelTurn active KEPUB swipe page-progression override",
        .optional = true,
    },
    {
        .sym = "_ZN15ReadingMenuViewC1EP7QWidgetRK10QByteArrayb",
        .sym_new = "NickelTurnReadingMenuViewConstructor",
        .lib = "libnickel.so.1",
        .out = &nickelturn_original_reading_menu_view_constructor,
        .desc = "NickelTurn reader toolbar button",
        .optional = true,
    },
    {
        // 韌體 4.38 的 ReadingMenuView 建構函式沒有 QByteArray 參數。
        .sym = "_ZN15ReadingMenuViewC1EP7QWidgetb",
        .sym_new = "NickelTurnReadingMenuViewLegacyConstructor",
        .lib = "libnickel.so.1",
        .out = &nickelturn_original_reading_menu_view_legacy_constructor,
        .desc = "NickelTurn reader toolbar button (firmware 4.38)",
        .optional = true,
    },
    {
        .sym = "_ZN20QuickTurnEventFilterC1EP17QuickTurnDelegateP7QWidgetP15QuickTurnSliderib",
        .sym_new = "NickelTurnQuickTurnEventFilterConstructor",
        .lib = "libnickel.so.1",
        .out = &nickelturn_original_quick_turn_event_filter_constructor,
        .desc = "NickelTurn active ReadingView direction lookup",
        .optional = true,
    },
    {
        .sym = "_ZN16BreadcrumbSliderC1EP7QWidget",
        .sym_new = "NickelTurnBreadcrumbSliderConstructor",
        .lib = "libnickel.so.1",
        .out = &nickelturn_original_breadcrumb_slider_constructor,
        .desc = "NickelTurn reading menu scrubber style synchronization",
        .optional = true,
    },
    {
        .sym = "_ZN29ReadingMenuScrubberControllerC1EP11ReadingView",
        .sym_new = "NickelTurnReadingMenuScrubberControllerConstructor",
        .lib = "libnickel.so.1",
        .out = &nickelturn_original_reading_menu_scrubber_controller_constructor,
        .desc = "NickelTurn progress-bar chapter button routing",
        .optional = true,
    },
    {0},
};

static struct nh_dlsym NickelTurnDlsym[] = {
    {
        .name = "_ZN25ConfirmationDialogFactory12showOKDialogERK7QStringS2_",
        .out = &nickelturn_confirmation_dialog_factory_show_ok_dialog,
        .desc = "Nickel native OK dialog for user notifications",
        .optional = true,
    },
    {
        .name = "_ZNK15ReadingMenuView10fontButtonEv",
        .out = &nickelturn_reading_menu_view_font_button,
        .desc = "ReadingMenuView native font button getter",
        .optional = true,
    },
    {
        .name = "_ZNK15ReadingMenuView11statsButtonEv",
        .out = &nickelturn_reading_menu_view_stats_button,
        .desc = "ReadingMenuView native stats button getter",
        .optional = true,
    },
    {
        .name = "_ZN11TouchSlider19setThickLineEnabledEb",
        .out = &nickelturn_breadcrumb_slider_set_thick_line_enabled,
        .desc = "BreadcrumbSlider filled line direction state",
        .optional = true,
    },
    {
        .name = "_ZN11TouchSlider26setInverseThickLineEnabledEb",
        .out = &nickelturn_breadcrumb_slider_set_inverse_thick_line_enabled,
        .desc = "BreadcrumbSlider inverse filled line direction state",
        .optional = true,
    },
    {
        .name = "_ZNK11ReadingView27leftToRightWritingDirectionEv",
        .out = &nickelturn_reading_view_left_to_right_writing_direction,
        .desc = "ReadingView effective page progression direction",
        .optional = true,
    },
    {
        .name = "_ZNK23ReadingMenuScrubberView4leftEv",
        .out = &nickelturn_scrubber_view_left_button,
        .desc = "ReadingMenuScrubberView chapter-left button getter",
        .optional = true,
    },
    {
        .name = "_ZNK23ReadingMenuScrubberView5rightEv",
        .out = &nickelturn_scrubber_view_right_button,
        .desc = "ReadingMenuScrubberView chapter-right button getter",
        .optional = true,
    },
    {
        .name = "_ZN29ReadingMenuScrubberController11prevChapterEv",
        .out = &nickelturn_scrubber_controller_prev_chapter,
        .desc = "ReadingMenuScrubberController native previous-chapter action",
        .optional = true,
    },
    {
        .name = "_ZN29ReadingMenuScrubberController11nextChapterEv",
        .out = &nickelturn_scrubber_controller_next_chapter,
        .desc = "ReadingMenuScrubberController native next-chapter action",
        .optional = true,
    },
    {
        .name = "_ZN10TouchLabelC1EP7QWidget6QFlagsIN2Qt10WindowTypeEE",
        .out = &nickelturn_touch_label_constructor,
        .desc = "Kobo TouchLabel constructor for reader toolbar tap control",
        .optional = true,
    },
    {
        .name = "_ZN10TouchLabel19setDeselectedPixmapERK7QPixmap",
        .out = &nickelturn_touch_label_set_deselected_pixmap,
        .desc = "Kobo TouchLabel normal icon setter",
        .optional = true,
    },
    {
        .name = "_ZN10TouchLabel17setSelectedPixmapERK7QPixmap",
        .out = &nickelturn_touch_label_set_selected_pixmap,
        .desc = "Kobo TouchLabel selected icon setter",
        .optional = true,
    },
    {
        .name = "_ZN15KepubBookReader12addCssToHtmlE7QString",
        .out = &nickelturn_kepub_add_css_to_html,
        .desc = "NickelTurn KEPUB CSS caller symbol",
        .optional = true,
    },
    {
        .name = "_ZN19KepubBookReaderBase13updateHtmlCssEv",
        .out = &nickelturn_update_html_css,
        .desc = "NickelTurn complete KEPUB CSS rebuild",
        .optional = true,
    },
    {
        .name = "_ZN19KepubBookReaderBase13reloadChapterEv",
        .out = &nickelturn_reload_chapter,
        .desc = "NickelTurn native KEPUB reflow completion",
        .optional = true,
    },
    // 韌體 4.38 沒有 reloadChapter；以下兩個函式供 nickelturn.cc 組出相同動作。
    {
        .name = "_ZNK13CustomWebView4pageEv",
        .out = &nickelturn_custom_web_view_page,
        .desc = "NickelTurn CustomWebView page access for firmware 4.38 reload",
        .optional = true,
    },
    {
        .name = "_ZN8QWebPage13triggerActionENS_9WebActionEb",
        .out = &nickelturn_web_page_trigger_action,
        .desc = "NickelTurn page reload action for firmware 4.38",
        .optional = true,
    },
    {
        .name = "_ZNK10WebkitView7webViewEv",
        .out = &nickelturn_webkit_web_view,
        .desc = "NickelTurn active CustomWebView access",
        .optional = true,
    },
    {
        .name = "_ZN13CustomWebView27setPageProgressionDirectionERK10QByteArray",
        .out = &nickelturn_custom_set_page_progression_direction,
        .desc = "NickelTurn native page-progression direction",
        .optional = true,
    },
    {
        .name = "_ZN19KepubBookReaderBase26bookmarkForCurrentLocationEv",
        .out = &nickelturn_bookmark_for_current_location,
        .desc = "NickelTurn current KEPUB text anchor capture",
        .optional = true,
    },
    {
        .name = "_ZN18QSharedDataPointerI15BookmarkPrivateED1Ev",
        .out = &nickelturn_bookmark_shared_data_destructor,
        .desc = "NickelTurn captured Bookmark cleanup",
        .optional = true,
    },
    {
        .name = "_ZN8ScObjectD1Ev",
        .out = &nickelturn_scobject_destructor,
        .desc = "NickelTurn captured Bookmark base cleanup",
        .optional = true,
    },
    {
        .name = "_ZN11ReadingView12goToBookmarkERK8Bookmark",
        .out = &nickelturn_reading_view_go_to_bookmark,
        .desc = "NickelTurn ReadingView bookmark navigation",
        .optional = true,
    },
    {
        .name = "_ZN15KepubBookReader16renderShortcoverERK10Shortcover21ReadingNavigationType",
        .out = &nickelturn_kepub_render_shortcover,
        .desc = "NickelTurn active KEPUB render caller guard",
        .optional = true,
    },
    {
        .name = "_ZNK7Content9getBookIdEv",
        .out = &nickelturn_content_get_book_id,
        .desc = "NickelTurn ContentID caller symbol",
        .optional = true,
    },
    {
        .name = "_ZN15KepubBookReader19setWritingDirectionE16WritingDirection",
        .out = &nickelturn_kepub_set_writing_direction,
        .desc = "NickelTurn KEPUB direction caller guard",
        .optional = true,
    },
    {
        .name = "_ZN10WebkitView19setWritingDirectionE16WritingDirection",
        .out = &nickelturn_webkit_set_writing_direction,
        .desc = "NickelTurn WebkitView direction caller symbol",
        .optional = true,
    },
    {0},
};

// 不使用 NickelHook(...)：NickelTC 內附的舊 GCC 不接受其全域 compound literal。
// 此處是 ABI 等價的 C initializer。
__attribute__((visibility("default"))) struct nh NickelHook = {
    .init = nickelturn_initialize,
    .info = &NickelTurn,
    .hook = NickelTurnHook,
    .dlsym = NickelTurnDlsym,
    .uninstall = nickelturn_uninstall,
};
