#include <gtk/gtk.h>
#include <vte/vte.h>
#include <stdlib.h>

// ชื่อที่จะแสดงบนหัวหน้าต่าง
#define WINDOW_TITLE "uma terminal"

// ตัวแปร global ที่ต้องเข้าถึงจากหลายฟังก์ชัน
static GtkWidget *g_notebook = NULL;
static GdkPixbuf *g_bg_pixbuf = NULL;
static GSList *g_bg_areas = NULL; // GtkDrawingArea ของทุกแท็บ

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
        int pw = gdk_pixbuf_get_width(g_bg_pixbuf);
        int ph = gdk_pixbuf_get_height(g_bg_pixbuf);
        double sx = (double)alloc.width / pw;
        double sy = (double)alloc.height / ph;
        double scale = sx > sy ? sx : sy;              // ให้รูปเต็มพื้นที่ (cover)
        double dw = pw * scale;
        double dh = ph * scale;
        double dx = (alloc.width - dw) / 2.0;
        double dy = (alloc.height - dh) / 2.0;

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

// ฟังก์ชันบังคับให้ชื่อหน้าต่างเป็น "uma" เสมอ
// (กันไม่ให้ shell เปลี่ยนชื่อหน้าต่างด้วย escape sequence)
static void on_window_title_changed(VteTerminal *terminal, gpointer user_data) {
    GtkWindow *window = GTK_WINDOW(user_data);
    gtk_window_set_title(window, WINDOW_TITLE);
}

// ฟังก์ชันโหลดรูปภาพมาเป็นพื้นหลังของ terminal
static void apply_background_image(const gchar *path) {
    GError *error = NULL;
    GdkPixbuf *pixbuf = gdk_pixbuf_new_from_file(path, &error);

    if (pixbuf == NULL) {
        g_warning("Cannot load image: %s", error ? error->message : "unknown error");
        if (error != NULL)
            g_error_free(error);
        return;
    }

    if (g_bg_pixbuf != NULL)
        g_object_unref(g_bg_pixbuf);

    g_bg_pixbuf = pixbuf;
    for (GSList *l = g_bg_areas; l != NULL; l = l->next)
        gtk_widget_queue_draw(GTK_WIDGET(l->data));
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
            apply_background_image(filename);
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

static gboolean close_tab_idle(gpointer data) {
    CloseTabData *d = (CloseTabData *)data;
    GtkWidget *page = d->page;

    GtkWidget *bg_area = g_object_get_data(G_OBJECT(page), "bg-area");
    if (bg_area != NULL)
        g_bg_areas = g_slist_remove(g_bg_areas, bg_area);

    gint num = gtk_notebook_page_num(GTK_NOTEBOOK(g_notebook), page);
    if (num >= 0)
        gtk_notebook_remove_page(GTK_NOTEBOOK(g_notebook), num);

    if (gtk_notebook_get_n_pages(GTK_NOTEBOOK(g_notebook)) == 0)
        gtk_main_quit();

    g_free(d);
    return G_SOURCE_REMOVE;
}

static void on_child_exited(VteTerminal *terminal, gint status, gpointer user_data) {
    CloseTabData *d = g_new0(CloseTabData, 1);
    d->page = GTK_WIDGET(user_data);
    g_idle_add(close_tab_idle, d);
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

    // 4. เพิ่มเป็นแท็บใน notebook
    GtkWidget *label = gtk_label_new("Terminal");
    gint idx = gtk_notebook_append_page(GTK_NOTEBOOK(g_notebook), page, label);
    gtk_notebook_set_current_page(GTK_NOTEBOOK(g_notebook), idx);
    gtk_widget_show_all(page);

    // 5. เชื่อมต่อ Signals
    g_signal_connect(terminal, "child-exited", G_CALLBACK(on_child_exited), page);
    g_signal_connect(terminal, "window-title-changed",
                     G_CALLBACK(on_window_title_changed), window);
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
        -1, NULL, NULL, NULL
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
    gtk_window_set_title(GTK_WINDOW(window), WINDOW_TITLE);
    gtk_window_set_default_size(GTK_WINDOW(window), 960, 600);
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    // 2. Header bar (แถวเดียวกับปุ่มปิดหน้าต่าง) วางปุ่ม NewTab + เปลี่ยนรูป มุมซ้ายบน
    GtkWidget *header = gtk_header_bar_new();
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
    gtk_header_bar_set_title(GTK_HEADER_BAR(header), WINDOW_TITLE);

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

    gtk_window_set_titlebar(GTK_WINDOW(window), header);

    // 3. Notebook เก็บแท็บ terminal ทั้งหมด
    g_notebook = gtk_notebook_new();
    gtk_notebook_set_scrollable(GTK_NOTEBOOK(g_notebook), TRUE);
    gtk_container_add(GTK_CONTAINER(window), g_notebook);

    // 4. เปิดแท็บแรก
    create_terminal_tab(window);

    // ถ้าระบุพาธรูปตอนรัน เช่น ./uma /path/bg.jpg ก็ตั้งพื้นหลังให้เลย
    if (argc > 1)
        apply_background_image(argv[1]);

    gtk_widget_show_all(window);
    gtk_main();

    return 0;
}
