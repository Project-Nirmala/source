#include <gtk/gtk.h>

static void
on_window_destroy(GtkWidget *widget, gpointer user_data)
{
    (void)widget;
    (void)user_data;

    gtk_main_quit();
}

static void
on_close_clicked(GtkWidget *button, gpointer user_data)
{
    GtkWidget *window;

    (void)button;
    window = GTK_WIDGET(user_data);

    if (window != NULL) {
        gtk_widget_destroy(window);
    }
}

int
main(int argc, char **argv)
{
    GtkWidget *window;
    GtkWidget *header;
    GtkWidget *box;
    GtkWidget *label;
    GtkWidget *button;

    gtk_init(&argc, &argv);

    window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    if (window == NULL) {
        return 1;
    }

    header = gtk_header_bar_new();
    if (header == NULL) {
        gtk_widget_destroy(window);
        return 1;
    }

    gtk_header_bar_set_title(GTK_HEADER_BAR(header), "Hello GTK 3");
    gtk_header_bar_set_decoration_layout(GTK_HEADER_BAR(header),
                                         ":maximize,close");
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
    gtk_window_set_titlebar(GTK_WINDOW(window), header);

    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    if (box == NULL) {
        gtk_widget_destroy(window);
        return 1;
    }

    label = gtk_label_new("Hello, GTK 3 on Nirmala!");
    if (label == NULL) {
        gtk_widget_destroy(window);
        return 1;
    }

    button = gtk_button_new_with_label("Close");
    if (button == NULL) {
        gtk_widget_destroy(window);
        return 1;
    }

    gtk_window_set_title(GTK_WINDOW(window), "Hello GTK 3");
    gtk_window_set_default_size(GTK_WINDOW(window), 360, 180);
    gtk_window_set_position(GTK_WINDOW(window), GTK_WIN_POS_CENTER);
    gtk_container_set_border_width(GTK_CONTAINER(window), 20);

    gtk_box_pack_start(GTK_BOX(box), label, TRUE, TRUE, 8);
    gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 8);
    gtk_container_add(GTK_CONTAINER(window), box);

    g_signal_connect(window, "destroy",
                     G_CALLBACK(on_window_destroy), NULL);
    g_signal_connect(button, "clicked",
                     G_CALLBACK(on_close_clicked), window);

    gtk_widget_show_all(window);
    gtk_main();

    return 0;
}
