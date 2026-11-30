#include <gtk/gtk.h>
#include <sqlite3.h>
#include <sys/stat.h>

static void on_folders_selected(GtkNativeDialog *chooser, int response, gpointer user_data) {
    (void)user_data;
    
    //print accept to console
    if (response != GTK_RESPONSE_ACCEPT) {
    g_object_unref(chooser);
    return;
    }

    g_print("Folder selection accepted\n");

    //get list of file paths
    GListModel *files = gtk_file_chooser_get_files(GTK_FILE_CHOOSER(chooser));
    
    //get file count
    guint count = g_list_model_get_n_items(files);

    //initialize the database  variables
    sqlite3 *db = NULL;
    sqlite3_stmt *stmt = NULL;

    //open the db
    int rc1 = sqlite3_open_v2("permissions.db", &db, SQLITE_OPEN_READWRITE, NULL);
    if (rc1!= SQLITE_OK) {
        fprintf(stderr, "Cannot open database: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        return -1;
    }

    //create and prepare the query
    const char *sql = "INSERT INTO protected_targets (path, original_mode) "
                  "VALUES (?, ?) ON CONFLICT(path) DO NOTHING;";
    int rc2 = sqlite3_prepare_v2(db, sql,-1, &stmt, NULL);
    if (rc2 != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        return -1;
    }

    //file info struct
    struct stat file_info;
    guint saved = 0;

    //loop through file selections and write to database
    for (int i = 0; i < count; i++) {
        
        //create GFile object and store its path
        GFile *folder = g_list_model_get_item(files, i);
        char *path = g_file_get_path(folder);
        
        //get file permission for "path"
        stat(path, &file_info);
        
        //write the path and mode to the database for this row
        sqlite3_bind_text(stmt, 1, path, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 2, file_info.st_mode & 07777);

        if (sqlite3_step(stmt) != SQLITE_DONE) {
            fprintf(stderr, "Failed to read protected_targets: %s\n", sqlite3_errmsg(db));
            break;
        }
        sqlite3_reset(stmt);
        saved++;
    }
    // fill out check mark
    if (count > 0 && saved == count) {
        gtk_check_button_set_active(GTK_CHECK_BUTTON(user_data), TRUE);
    }

    //close dependencies
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    g_object_unref(files);
    g_object_unref(chooser);
}

static void file_selector(GtkWidget *widget, gpointer user_data) {
    //1. open the file selector -> recieve filepath inputs
    GtkFileChooserNative *chooser = gtk_file_chooser_native_new("Select Directories to Lock", GTK_WINDOW(gtk_widget_get_root(widget)), GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER, "Select", "Cancel");
    gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(chooser), TRUE);
    g_signal_connect(chooser, "response", G_CALLBACK(on_folders_selected), user_data);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(chooser));
    //2. write filepaths to the path column in db
    //3. get permission for each file path and write permission to the column
    //4. check the box in the button
     
}

static void usb_selector(GtkWidget *widget, gpointer user_data) {
    //1. open drive selector -> receive VID PID and Serial from selected Drive 
    //2. write those values to usb.conf
    //3. check the box in the button
    
}

static void go_button_clicked(GtkWidget *widget,gpointer user_data){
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
    g_signal_connect(go_button, "clicked", G_CALLBACK(go_button_clicked),NULL);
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

