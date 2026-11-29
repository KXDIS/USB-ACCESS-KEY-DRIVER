#include <gtk/gtk.h>

static void file_selector(GtkWidget *widget, gpointer user_data) {
    //1. open the file selector -> recieve filepath inputs
    //2. write filepaths to the path column in db
    //3. get permission for each file path and write permission to the column
    //4. check the box in the button
     
}

static void usb_selector(GtkWidget *widget, gpointer user_data) {
    //1. open drive selector -> receive VID PID and Serial from selected Drive 
    //2. write those values to usb.conf
    //3. check the box in the button
    
}

static void go_button(GtkWidget *widget,gpointer user_data){
    //1. if both boxes checked, allow to proceed
    //2. run start.sh
    
}

static void on_activate(GtkApplication *app, gpointer user_data) {
    // Window
    GtkWidget *window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "PlugCrypt");
    gtk_window_set_default_size(GTK_WINDOW(window), 800, 600);
    
    
    // File Selector Button
    GtkWidget *file_select = gtk_button_new();
    GtkWidget *file_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *file_label = gtk_label_new("Select Directories to Lock");
    GtkWidget *file_check = gtk_check_button_new();
    gtk_widget_set_hexpand(file_label, TRUE);
    gtk_label_set_xalign(GTK_LABEL(file_label), 0.0f);
    gtk_widget_set_can_target(file_check, FALSE);
    gtk_widget_set_focusable(file_check, FALSE);
    gtk_box_append(GTK_BOX(file_row), file_label);
    gtk_box_append(GTK_BOX(file_row), file_check);
    gtk_button_set_child(GTK_BUTTON(file_select), file_row);
    gtk_widget_set_size_request(file_select, 240, 48);
    g_signal_connect(file_select, "clicked", G_CALLBACK(file_selector), file_check);


    // USB insert button
    GtkWidget *usb_select = gtk_button_new();
    GtkWidget *usb_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *usb_label = gtk_label_new("Insert the USB KEY");
    GtkWidget *usb_check = gtk_check_button_new();
    gtk_widget_set_hexpand(usb_label, TRUE);
    gtk_label_set_xalign(GTK_LABEL(usb_label), 0.0f);
    gtk_widget_set_can_target(usb_check, FALSE);
    gtk_widget_set_focusable(usb_check, FALSE);
    gtk_box_append(GTK_BOX(usb_row), usb_label);
    gtk_box_append(GTK_BOX(usb_row), usb_check);
    gtk_button_set_child(GTK_BUTTON(usb_select), usb_row);
    gtk_widget_set_size_request(usb_select, 240, 48);
    g_signal_connect(usb_select, "clicked", G_CALLBACK(usb_selector),NULL);

    //Go button
    GtkWidget *go_button = gtk_button_new_with_label("Go");
    gtk_widget_set_size_request(go_button, 100, 48);
    g_signal_connect(go_button, "clicked", G_CALLBACK(go_button),NULL);
    GtkWidget *overlay = gtk_overlay_new();
    gtk_window_set_child(GTK_WINDOW(window), overlay);
   

    // align go button to bottom right
    gtk_widget_set_halign(go_button,GTK_ALIGN_END);
    gtk_widget_set_valign(go_button,GTK_ALIGN_END);
    gtk_widget_set_margin_end(go_button,16);
    gtk_widget_set_margin_bottom(go_button,16);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), go_button);

    // box for the two buttons
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
    gtk_overlay_set_child(GTK_OVERLAY(overlay), box);

    //appends button to the box
    gtk_box_append(GTK_BOX(box), file_select);
    gtk_box_append(GTK_BOX(box), usb_select);

    //Displays all widgets in window
    gtk_window_present(GTK_WINDOW(window));
    
}



int main(int argc, char **argv) {

    GtkApplication *app = gtk_application_new("com.PlugCrypt.www", G_APPLICATION_FLAGS_NONE);

    g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);

    int status = g_application_run(G_APPLICATION(app), argc, argv);

    g_object_unref(app);
    return status;
 
}
/***************SCENES ****************
1. Prompt User to insert their USB
2. After USB inserted, Have a <...> seelct drive to use as key
*/

