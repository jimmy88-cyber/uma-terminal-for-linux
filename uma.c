#include <gtk/gtk.h>
#include <vte/vte.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>

// ชื่อที่จะแสดงบนหัวหน้าต่าง
#define WINDOW_TITLE "uma terminal"

// ตัวแปร global ที่ต้องเข้าถึงจากหลายฟังก์ชัน
static GtkWidget *g_window = NULL;
static GtkWidget *g_notebook = NULL;
static GtkWidget *g_tab_bar = NULL;
static GdkPixbuf *g_bg_pixbuf = NULL;
static GSList *g_bg_areas = NULL; // GtkDrawingArea ของทุกแท็บ

typedef struct {
    GtkWidget *page;
    GtkWidget *terminal;
    GtkWidget *tab_box;
    GtkWidget *tab_btn;
    GtkWidget *label;
    GPid child_pid;
} TabInfo;

// ช่วยวางรูปพื้นหลังแบบ cover ให้เต็มพื้นที่วาด
static void bg_cover_geometry(int width, int height,
                              double *scale, double *dx, double *dy) {
    int pw = gdk_pixbuf_get_width(g_bg_pixbuf);
    int ph = gdk_pixbuf_get_height(g_bg_pixbuf);
    double sx = (double)width / pw;
    double sy = (double)height / ph;
    *scale = sx > sy ? sx : sy;
    *dx = (width - pw * (*scale)) / 2.0;
    *dy = (height - ph * (*scale)) / 2.0;
}

// เลือกไอคอนตัวแรกที่มีใน icon theme ของระบบ (เพิ่มความเข้ากันได้ข้าม distro/ธีม)
static const char *pick_icon(const char *const *candidates) {
    GtkIconTheme *theme = gtk_icon_theme_get_default();
    for (int i = 0; candidates[i] != NULL; i++) {
        if (gtk_icon_theme_has_icon(theme, candidates[i]))
            return candidates[i];
    }
    return candidates[0];
}

// รายชื่อไอคอนสำรอง: ใช้ตัวแรกที่ icon theme ของระบบมี
static const char *const NEWTAB_ICONS[] = {
    "tab-new-symbolic", "list-add-symbolic", "document-new-symbolic",
    "list-add", "document-new", NULL
};
static const char *const BG_ICONS[] = {
    "image-x-generic-symbolic", "emblem-photos-symbolic",
    "folder-pictures-symbolic", "preferences-desktop-wallpaper-symbolic",
    "image-x-generic", "emblem-photos", "folder-pictures", NULL
};

// ฟังก์ชันวาดรูปพื้นหลังของ terminal (อยู่ข้างหลังตัวอักษรที่พิมพ์)
static gboolean on_bg_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    GtkAllocation alloc;
    gtk_widget_get_allocation(widget, &alloc);

    if (g_bg_pixbuf != NULL) {
        double scale, dx, dy;
        bg_cover_geometry(alloc.width, alloc.height, &scale, &dx, &dy);

        cairo_save(cr);
        cairo_translate(cr, dx, dy);
        cairo_scale(cr, scale, scale);
        gdk_cairo_set_source_pixbuf(cr, g_bg_pixbuf, 0, 0);
        cairo_paint(cr);
        cairo_restore(cr);
    } else {
        // ยังไม่มีรูป: วาดพื้นหลังสีเข้มแบบ terminal ปกติ
        cairo_set_source_rgb(cr, 0.05, 0.05, 0.08);
        cairo_paint(cr);
    }

    return FALSE;
}

// ฟังก์ชันจัดการปุ่มลัด Copy / Paste (Ctrl+Shift+C / Ctrl+Shift+V)
static gboolean on_key_press(GtkWidget *widget, GdkEventKey *event, gpointer user_data) {
    VteTerminal *terminal = VTE_TERMINAL(user_data);
    guint modifiers = gtk_accelerator_get_default_mod_mask();

    if ((event->state & modifiers) == (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) {
        if (event->keyval == GDK_KEY_C || event->keyval == GDK_KEY_c) {
            vte_terminal_copy_clipboard_format(terminal, VTE_FORMAT_TEXT);
            return TRUE;
        } else if (event->keyval == GDK_KEY_V || event->keyval == GDK_KEY_v) {
            vte_terminal_paste_clipboard(terminal);
            return TRUE;
        }
    }
    return FALSE;
}

// ย่อ path โดยแทน $HOME ด้วย ~ (เช่น /home/user/proj -> ~/proj)
static gchar *format_cwd_label(const gchar *path) {
    if (path == NULL || *path == '\0')
        return g_strdup("~");
    const gchar *home = g_get_home_dir();
    if (home != NULL && *home != '\0') {
        gsize home_len = strlen(home);
        if (g_str_has_prefix(path, home) &&
            (path[home_len] == '\0' || path[home_len] == '/')) {
            if (path[home_len] == '\0')
                return g_strdup("~");
            return g_strdup_printf("~%s", path + home_len);
        }
    }
    return g_strdup(path);
}

// อัปเดตชื่อแท็บให้เป็น path ปัจจุบันของ terminal นั้น
static void update_tab_cwd(TabInfo *tab) {
    if (tab == NULL || tab->terminal == NULL || tab->label == NULL)
        return;

    gchar *path = NULL;
#if VTE_CHECK_VERSION(0, 78, 0)
    GUri *guri = vte_terminal_ref_termprop_uri(
        VTE_TERMINAL(tab->terminal), VTE_TERMPROP_CURRENT_DIRECTORY_URI);
    if (guri != NULL) {
        const gchar *uri_path = g_uri_get_path(guri);
        if (uri_path != NULL && *uri_path != '\0')
            path = g_strdup(uri_path);
        g_uri_unref(guri);
    }
#else
    const gchar *uri = vte_terminal_get_current_directory_uri(VTE_TERMINAL(tab->terminal));
    if (uri != NULL && *uri != '\0')
        path = g_filename_from_uri(uri, NULL, NULL);
#endif

    // fallback: อ่านจาก /proc/<pid>/cwd เผื่อ shell ไม่ได้ส่ง OSC 7
    if (path == NULL && tab->child_pid > 0) {
        gchar *proc_cwd = g_strdup_printf("/proc/%d/cwd", (int)tab->child_pid);
        path = g_file_read_link(proc_cwd, NULL);
        g_free(proc_cwd);
    }

    if (path != NULL) {
        gchar *display = format_cwd_label(path);
        gtk_label_set_text(GTK_LABEL(tab->label), display);
        gtk_widget_set_tooltip_text(tab->tab_btn, path);
        g_free(display);
        g_free(path);
    }
}

static void on_current_directory_changed(VteTerminal *terminal, gpointer user_data) {
    (void)terminal;
    update_tab_cwd((TabInfo *)user_data);
}

// ฟังก์ชันบังคับให้ชื่อหน้าต่างเป็น "uma terminal" เสมอ + อัปเดต path บนแท็บ
static void on_window_title_changed(VteTerminal *terminal, gpointer user_data) {
    (void)terminal;
    TabInfo *tab = (TabInfo *)user_data;
    if (g_window != NULL)
        gtk_window_set_title(GTK_WINDOW(g_window), WINDOW_TITLE);
    update_tab_cwd(tab);
}

// ตำแหน่งไฟล์ตั้งค่า: ~/.config/uma/uma.conf (หรือตาม XDG_CONFIG_HOME)
static gchar *config_file_path(void) {
    return g_build_filename(g_get_user_config_dir(), "uma", "uma.conf", NULL);
}

// เขียนไฟล์ตั้งค่าแบบ atomic ผ่าน g_file_set_contents
static void save_config(GKeyFile *config) {
    gchar *dir = g_build_filename(g_get_user_config_dir(), "uma", NULL);
    gchar *path = config_file_path();
    gsize length = 0;
    gchar *data = g_key_file_to_data(config, &length, NULL);
    GError *error = NULL;

    g_mkdir_with_parents(dir, 0700);
    if (!g_file_set_contents(path, data, length, &error)) {
        g_warning("Cannot save settings: %s", error->message);
        g_error_free(error);
    }

    g_free(data);
    g_free(path);
    g_free(dir);
}

// จำพาธรูปสุดท้ายที่โหลดสำเร็จไว้ใช้ตอนเปิดโปรแกรมครั้งถัดไป
static void save_background_path(const gchar *path) {
    gchar *file = config_file_path();
    gchar *absolute = g_canonicalize_filename(path, NULL);
    GKeyFile *config = g_key_file_new();

    // โหลดของเดิมไว้ก่อน เพื่อไม่ให้ค่าอื่นในอนาคตหาย
    g_key_file_load_from_file(config, file, G_KEY_FILE_NONE, NULL);
    g_key_file_set_string(config, "background", "image", absolute);
    save_config(config);

    g_key_file_free(config);
    g_free(absolute);
    g_free(file);
}

static gchar *load_background_path(void) {
    gchar *file = config_file_path();
    GKeyFile *config = g_key_file_new();
    gchar *path = NULL;

    if (g_key_file_load_from_file(config, file, G_KEY_FILE_NONE, NULL))
        path = g_key_file_get_string(config, "background", "image", NULL);

    g_key_file_free(config);
    g_free(file);
    return path;
}

// ล้างค่าที่จำไว้ เมื่อรูปเดิมถูกย้ายหรือลบไปแล้ว
static void clear_saved_background(void) {
    gchar *file = config_file_path();
    GKeyFile *config = g_key_file_new();

    if (g_key_file_load_from_file(config, file, G_KEY_FILE_NONE, NULL)) {
        g_key_file_remove_key(config, "background", "image", NULL);
        save_config(config);
    }

    g_key_file_free(config);
    g_free(file);
}

// ฟังก์ชันโหลดรูปภาพมาเป็นพื้นหลังของ terminal (คืน TRUE เมื่อสำเร็จ)
// persist = TRUE เมื่อผู้ใช้เลือกเอง/ส่งพาธมา เพื่อจำค่าไว้ใช้ครั้งถัดไป
static gboolean apply_background_image(const gchar *path, gboolean persist) {
    GError *error = NULL;
    GdkPixbuf *pixbuf = gdk_pixbuf_new_from_file(path, &error);

    if (pixbuf == NULL) {
        g_warning("Cannot load image: %s", error ? error->message : "unknown error");
        if (error != NULL)
            g_error_free(error);
        return FALSE;
    }

    if (g_bg_pixbuf != NULL)
        g_object_unref(g_bg_pixbuf);

    g_bg_pixbuf = pixbuf;
    for (GSList *l = g_bg_areas; l != NULL; l = l->next)
        gtk_widget_queue_draw(GTK_WIDGET(l->data));

    if (persist)
        save_background_path(path);
    return TRUE;
}

// ฟังก์ชันเมื่อกดปุ่มเปลี่ยนรูปพื้นหลัง (เปิดหน้าเลือกไฟล์/โฟลเดอร์ทันที)
static void on_change_background_clicked(GtkButton *button, gpointer user_data) {
    GtkWindow *window = GTK_WINDOW(user_data);

    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        "Choose a background image",
        window,
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancel", GTK_RESPONSE_CANCEL,
        "_Open", GTK_RESPONSE_ACCEPT,
        NULL
    );

    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "Images");
    gtk_file_filter_add_mime_type(filter, "image/*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dialog), filter);

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        gchar *filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        if (filename != NULL) {
            apply_background_image(filename, TRUE);
            g_free(filename);
        }
    }

    gtk_widget_destroy(dialog);
}

// ปิดแท็บเมื่อ shell ที่รันอยู่จบการทำงาน (ทำผ่าน idle เพื่อไม่ให้ทำลาย widget
// ระหว่างที่ signal child-exited กำลังทำงานอยู่)
typedef struct {
    GtkWidget *page;
} CloseTabData;

// อัปเดตสไตล์แท็บที่กำลังเปิดใช้งานอยู่บน header bar
static void update_active_tab_style(GtkWidget *active_page) {
    gint n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(g_notebook));
    for (gint i = 0; i < n; i++) {
        GtkWidget *p = gtk_notebook_get_nth_page(GTK_NOTEBOOK(g_notebook), i);
        TabInfo *tab = g_object_get_data(G_OBJECT(p), "tab-info");
        if (tab == NULL || tab->tab_box == NULL)
            continue;
        GtkStyleContext *ctx = gtk_widget_get_style_context(tab->tab_box);
        if (p == active_page)
            gtk_style_context_add_class(ctx, "uma-tab-active");
        else
            gtk_style_context_remove_class(ctx, "uma-tab-active");
    }
}

static void on_notebook_switch_page(GtkNotebook *notebook, GtkWidget *page,
                                    guint page_num, gpointer user_data) {
    (void)notebook; (void)page_num; (void)user_data;
    update_active_tab_style(page);
    TabInfo *tab = g_object_get_data(G_OBJECT(page), "tab-info");
    if (tab != NULL && tab->terminal != NULL)
        gtk_widget_grab_focus(tab->terminal);
}

static void on_tab_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    TabInfo *tab = (TabInfo *)user_data;
    gint num = gtk_notebook_page_num(GTK_NOTEBOOK(g_notebook), tab->page);
    if (num >= 0) {
        gtk_notebook_set_current_page(GTK_NOTEBOOK(g_notebook), num);
        gtk_widget_grab_focus(tab->terminal);
    }
}

static void remove_tab_page(GtkWidget *page) {
    gint num = gtk_notebook_page_num(GTK_NOTEBOOK(g_notebook), page);
    if (num < 0)
        return;

    GtkWidget *bg_area = g_object_get_data(G_OBJECT(page), "bg-area");
    if (bg_area != NULL)
        g_bg_areas = g_slist_remove(g_bg_areas, bg_area);

    TabInfo *tab = g_object_get_data(G_OBJECT(page), "tab-info");
    if (tab != NULL && tab->tab_box != NULL) {
        gtk_widget_destroy(tab->tab_box);
        tab->tab_box = NULL;
    }

    gtk_notebook_remove_page(GTK_NOTEBOOK(g_notebook), num);

    if (gtk_notebook_get_n_pages(GTK_NOTEBOOK(g_notebook)) == 0) {
        gtk_main_quit();
    } else {
        gint cur = gtk_notebook_get_current_page(GTK_NOTEBOOK(g_notebook));
        GtkWidget *cur_page = gtk_notebook_get_nth_page(GTK_NOTEBOOK(g_notebook), cur);
        update_active_tab_style(cur_page);
    }
}

static void on_tab_close_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    TabInfo *tab = (TabInfo *)user_data;
    remove_tab_page(tab->page);
}

static gboolean close_tab_idle(gpointer data) {
    CloseTabData *d = (CloseTabData *)data;
    remove_tab_page(d->page);
    g_free(d);
    return G_SOURCE_REMOVE;
}

static void on_child_exited(VteTerminal *terminal, gint status, gpointer user_data) {
    (void)terminal; (void)status;
    CloseTabData *d = g_new0(CloseTabData, 1);
    d->page = GTK_WIDGET(user_data);
    g_idle_add(close_tab_idle, d);
}

static void on_spawn_complete(VteTerminal *terminal, GPid pid, GError *error, gpointer user_data) {
    (void)terminal;
    TabInfo *tab = (TabInfo *)user_data;
    if (error == NULL && pid > 0) {
        tab->child_pid = pid;
        update_tab_cwd(tab);
    }
}

// สร้างแท็บ terminal ใหม่ 1 แท็บ (overlay รูปพื้นหลัง + terminal + scrollbar)
static GtkWidget *create_terminal_tab(GtkWidget *window) {
    // 1. สร้าง Widget ของ VTE Terminal (พื้นหลังโปร่งใส ให้รูปด้านหลังโชว์)
    GtkWidget *terminal = vte_terminal_new();
    vte_terminal_set_scrollback_lines(VTE_TERMINAL(terminal), 10000);

    GdkRGBA bg_color = {0.0, 0.0, 0.0, 0.0};
    GdkRGBA fg_color = {0.95, 0.95, 0.95, 1.0};
    vte_terminal_set_color_background(VTE_TERMINAL(terminal), &bg_color);
    vte_terminal_set_color_foreground(VTE_TERMINAL(terminal), &fg_color);
    // ไม่ต้องล้างพื้นหลังเอง เพื่อให้เห็นรูปที่วาดอยู่ข้างหลัง
    vte_terminal_set_clear_background(VTE_TERMINAL(terminal), FALSE);

    // cursor สีขาวปกติ + ตัวอักษรสีดำ
    GdkRGBA cursor_bg = {1.0, 1.0, 1.0, 1.0};
    GdkRGBA cursor_fg = {0.0, 0.0, 0.0, 1.0};
    vte_terminal_set_color_cursor(VTE_TERMINAL(terminal), &cursor_bg);
    vte_terminal_set_color_cursor_foreground(VTE_TERMINAL(terminal), &cursor_fg);
    vte_terminal_set_cursor_blink_mode(VTE_TERMINAL(terminal), VTE_CURSOR_BLINK_ON);

    // ไฮไลต์สีขาวปกติ + ตัวอักษรสีดำ
    GdkRGBA highlight_bg = {1.0, 1.0, 1.0, 1.0};
    GdkRGBA highlight_fg = {0.0, 0.0, 0.0, 1.0};
    vte_terminal_set_color_highlight(VTE_TERMINAL(terminal), &highlight_bg);
    vte_terminal_set_color_highlight_foreground(VTE_TERMINAL(terminal), &highlight_fg);

    // 2. ชั้นรูปพื้นหลัง + terminal วางทับด้วย GtkOverlay
    GtkWidget *overlay = gtk_overlay_new();

    GtkWidget *bg_area = gtk_drawing_area_new();
    gtk_widget_set_hexpand(bg_area, TRUE);
    gtk_widget_set_vexpand(bg_area, TRUE);
    g_signal_connect(bg_area, "draw", G_CALLBACK(on_bg_draw), NULL);
    gtk_container_add(GTK_CONTAINER(overlay), bg_area);
    g_bg_areas = g_slist_prepend(g_bg_areas, bg_area);

    gtk_widget_set_hexpand(terminal, TRUE);
    gtk_widget_set_vexpand(terminal, TRUE);
    gtk_widget_set_halign(terminal, GTK_ALIGN_FILL);
    gtk_widget_set_valign(terminal, GTK_ALIGN_FILL);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), terminal);

    // 3. Scrollbar ด้านขวา
    GtkWidget *term_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *scrollbar = gtk_scrollbar_new(
        GTK_ORIENTATION_VERTICAL,
        gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(terminal))
    );
    gtk_box_pack_start(GTK_BOX(term_box), overlay, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(term_box), scrollbar, FALSE, FALSE, 0);

    GtkWidget *page = term_box;
    g_object_set_data(G_OBJECT(page), "bg-area", bg_area);

    // 4. สร้างปุ่มแท็บบน header bar (แถวเดียวกับปุ่ม New Tab) แสดง path ปัจจุบัน
    TabInfo *tab = g_new0(TabInfo, 1);
    tab->page = page;
    tab->terminal = terminal;
    g_object_set_data_full(G_OBJECT(page), "tab-info", tab, g_free);

    GtkWidget *tab_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_widget_set_valign(tab_box, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(tab_box), "uma-tab");

    GtkWidget *label = gtk_label_new("~");
    gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_START);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 24);

    GtkWidget *tab_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(tab_btn), GTK_RELIEF_NONE);
    gtk_style_context_add_class(gtk_widget_get_style_context(tab_btn), "uma-tab-btn");
    gtk_container_add(GTK_CONTAINER(tab_btn), label);
    gtk_widget_set_tooltip_text(tab_btn, g_get_home_dir());
    g_signal_connect(tab_btn, "clicked", G_CALLBACK(on_tab_clicked), tab);

    GtkWidget *close_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(close_btn), GTK_RELIEF_NONE);
    gtk_style_context_add_class(gtk_widget_get_style_context(close_btn), "uma-tab-close");
    gtk_button_set_image(
        GTK_BUTTON(close_btn),
        gtk_image_new_from_icon_name("window-close-symbolic", GTK_ICON_SIZE_MENU)
    );
    gtk_widget_set_tooltip_text(close_btn, "Close Tab");
    g_signal_connect(close_btn, "clicked", G_CALLBACK(on_tab_close_clicked), tab);

    gtk_box_pack_start(GTK_BOX(tab_box), tab_btn, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(tab_box), close_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(g_tab_bar), tab_box, FALSE, FALSE, 0);
    gtk_widget_show_all(tab_box);

    tab->tab_box = tab_box;
    tab->tab_btn = tab_btn;
    tab->label = label;

    // เพิ่มหน้าลงใน notebook (ซ่อนแถบแท็บเดิมของ notebook)
    gint idx = gtk_notebook_append_page(GTK_NOTEBOOK(g_notebook), page, NULL);
    gtk_widget_show_all(page);
    gtk_notebook_set_current_page(GTK_NOTEBOOK(g_notebook), idx);
    update_active_tab_style(page);

    // 5. เชื่อมต่อ Signals
    g_signal_connect(terminal, "child-exited", G_CALLBACK(on_child_exited), page);
    g_signal_connect(terminal, "current-directory-uri-changed",
                     G_CALLBACK(on_current_directory_changed), tab);
    g_signal_connect(terminal, "window-title-changed",
                     G_CALLBACK(on_window_title_changed), tab);
    g_signal_connect(terminal, "key-press-event", G_CALLBACK(on_key_press), terminal);

    // 6. รัน shell ของผู้ใช้ (ถ้าไม่มี $SHELL ค่อยใช้ /bin/sh ซึ่งมีทุก distro)
    const char *shell = g_getenv("SHELL");
    if (shell == NULL || *shell == '\0')
        shell = "/bin/sh";
    char *command[] = {(char *)shell, NULL};
    vte_terminal_spawn_async(
        VTE_TERMINAL(terminal),
        VTE_PTY_DEFAULT,
        g_get_home_dir(),
        command,
        NULL,
        G_SPAWN_SEARCH_PATH,
        NULL, NULL, NULL,
        -1, NULL, on_spawn_complete, tab
    );

    gtk_widget_grab_focus(terminal);
    return terminal;
}

// ปุ่ม NewTab: เปิดแท็บใหม่
static void on_newtab_clicked(GtkButton *button, gpointer user_data) {
    create_terminal_tab(GTK_WIDGET(user_data));
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);

    // 1. สร้างหน้าต่างหลัก (ชื่อ uma )
    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    g_window = window;
    gtk_window_set_title(GTK_WINDOW(window), WINDOW_TITLE);
    gtk_window_set_default_size(GTK_WINDOW(window), 960, 600);
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    // CSS สำหรับแท็บบน header bar ให้กลมกลืนกับธีม (ทั้ง dark และ light)
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,
        ".uma-tab { border-radius: 6px; padding: 0 2px; opacity: 0.72; }"
        ".uma-tab:hover { background-color: alpha(currentColor, 0.08); opacity: 0.92; }"
        ".uma-tab-active { background-color: alpha(currentColor, 0.14); opacity: 1.0; }"
        ".uma-tab-btn { padding: 2px 6px; min-height: 24px; min-width: 0; }"
        ".uma-tab-close { padding: 2px; min-height: 20px; min-width: 20px; opacity: 0.6; }"
        ".uma-tab-close:hover { opacity: 1.0; }",
        -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );
    g_object_unref(css);

    // 2. Header bar (ไม่แสดง title, วางปุ่ม NewTab + เปลี่ยนรูป + แถบแท็บ อยู่แถวเดียวกัน)
    GtkWidget *header = gtk_header_bar_new();
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
    gtk_header_bar_set_custom_title(
        GTK_HEADER_BAR(header),
        gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0)
    );

    // ปุ่ม NewTab (มุมซ้ายบนสุด)
    GtkWidget *newtab_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(newtab_btn), GTK_RELIEF_NONE);
    gtk_button_set_image(
        GTK_BUTTON(newtab_btn),
        gtk_image_new_from_icon_name(pick_icon(NEWTAB_ICONS), GTK_ICON_SIZE_BUTTON)
    );
    gtk_widget_set_tooltip_text(newtab_btn, "New Tab");
    gtk_widget_set_valign(newtab_btn, GTK_ALIGN_CENTER);
    g_signal_connect(newtab_btn, "clicked", G_CALLBACK(on_newtab_clicked), window);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), newtab_btn);

    // ปุ่มเปลี่ยนรูปพื้นหลัง (ขนาดเดียวกัน อยู่ถัดจาก NewTab)
    GtkWidget *bg_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(bg_btn), GTK_RELIEF_NONE);
    gtk_button_set_image(
        GTK_BUTTON(bg_btn),
        gtk_image_new_from_icon_name(pick_icon(BG_ICONS), GTK_ICON_SIZE_BUTTON)
    );
    gtk_widget_set_tooltip_text(bg_btn, "Change background image");
    gtk_widget_set_valign(bg_btn, GTK_ALIGN_CENTER);
    g_signal_connect(bg_btn, "clicked", G_CALLBACK(on_change_background_clicked), window);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), bg_btn);

    // แถบแท็บ terminal บน header bar แถวเดียวกับปุ่ม New Tab
    g_tab_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_valign(g_tab_bar, GTK_ALIGN_CENTER);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), g_tab_bar);

    gtk_window_set_titlebar(GTK_WINDOW(window), header);

    // 3. Notebook เก็บแท็บ terminal ทั้งหมด (ซ่อนแถบแท็บเดิม ใช้ g_tab_bar แทน)
    g_notebook = gtk_notebook_new();
    gtk_notebook_set_show_tabs(GTK_NOTEBOOK(g_notebook), FALSE);
    gtk_notebook_set_show_border(GTK_NOTEBOOK(g_notebook), FALSE);
    g_signal_connect(g_notebook, "switch-page", G_CALLBACK(on_notebook_switch_page), NULL);
    gtk_container_add(GTK_CONTAINER(window), g_notebook);

    // 4. เปิดแท็บแรก
    create_terminal_tab(window);

    // ถ้าระบุพาธรูปตอนรัน เช่น ./uma /path/bg.jpg ก็ตั้งพื้นหลังให้เลย
    // ถ้าไม่ระบุ ให้โหลดรูปสุดท้ายที่จำไว้
    if (argc > 1) {
        apply_background_image(argv[1], TRUE);
    } else {
        gchar *saved = load_background_path();
        if (saved != NULL) {
            if (!apply_background_image(saved, FALSE))
                clear_saved_background();
            g_free(saved);
        }
    }

    gtk_widget_show_all(window);
    gtk_main();

    return 0;
}
