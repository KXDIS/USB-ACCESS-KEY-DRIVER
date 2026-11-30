#include <gtk/gtk.h>
#include <sqlite3.h>
#include <sys/stat.h>
#include <errno.h>
#include <sys/wait.h>
#include <glib/gstdio.h>
#include <libudev.h>
#include <stdio.h>


static int initialize_database(void) {
    sqlite3 *db = NULL;
    int rc = sqlite3_open_v2("permissions.db", &db,
                             SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);

    if (rc != SQLITE_OK) {
        fprintf(stderr, "Cannot open database: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        return -1;
    }

    //creates table locally on first run
    const char *sql = "CREATE TABLE IF NOT EXISTS protected_targets ("
                      "path TEXT PRIMARY KEY NOT NULL, "
                      "original_mode INTEGER NOT NULL)";

    rc = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Cannot create protected_targets: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        return -1;
    }

    sqlite3_close(db);
    return 0;
}

static void refresh_folder_list(GtkListBox *folder_list) {
    sqlite3 *db = NULL;
    sqlite3_stmt *stmt = NULL;

    if (sqlite3_open_v2("permissions.db", &db, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        g_printerr("Cannot open permissions.db: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        return;
    }

    const char *sql = "SELECT path FROM protected_targets ORDER BY path";
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        g_printerr("Cannot load folders: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        return;
    }

    // Clear the rows currently displayed in the window.
    GtkWidget *row;
    while ((row = gtk_widget_get_first_child(GTK_WIDGET(folder_list))) != NULL) {
        gtk_list_box_remove(folder_list, row);
    }

    // Display one folder path per row.
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const char *path = (const char *)sqlite3_column_text(stmt, 0);
        GtkWidget *label = gtk_label_new(path);
        gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
        gtk_list_box_append(folder_list, label);
    }

    if (rc != SQLITE_DONE) {
        g_printerr("Error reading folders: %s\n", sqlite3_errmsg(db));
    }

    GtkCheckButton *check = g_object_get_data(G_OBJECT(folder_list), "folder-check");
    if (gtk_widget_get_first_child(GTK_WIDGET(folder_list)) == NULL) {
        gtk_check_button_set_active(check, FALSE);
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
}

// Keep the stored mode until the folder has been restored successfully.
static gboolean remove_target(const char *path, char **message) {
    sqlite3 *db = NULL;
    sqlite3_stmt *stmt = NULL;
    struct stat info;
    gboolean removed = FALSE;

    if (sqlite3_open_v2("permissions.db", &db, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK)
        goto cleanup;

    if (sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) != SQLITE_OK)
        goto cleanup;

    const char *sql = "DELETE FROM protected_targets WHERE path = ? RETURNING original_mode";
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK ||
        sqlite3_bind_text(stmt, 1, path, -1, SQLITE_TRANSIENT) != SQLITE_OK)
        goto cleanup;

    int rc = sqlite3_step(stmt);
    if (rc == SQLITE_DONE)
        *message = g_strdup("This folder is already absent from the database.");
    if (rc != SQLITE_ROW)
        goto cleanup;

    mode_t original_mode = sqlite3_column_int(stmt, 0);
    if (g_stat(path, &info) != 0) {
        if (errno != ENOENT) {
            *message = g_strdup(g_strerror(errno));
            goto cleanup;
        }
    } else if ((info.st_mode & 07777) == 0 && g_chmod(path, original_mode) != 0) {
        *message = g_strdup(g_strerror(errno));
        goto cleanup;
    }

    if (sqlite3_step(stmt) == SQLITE_DONE &&
        sqlite3_exec(db, "COMMIT", NULL, NULL, NULL) == SQLITE_OK)
        removed = TRUE;

cleanup:
    if (!removed && *message == NULL)
        *message = g_strdup(sqlite3_errmsg(db));
    sqlite3_finalize(stmt);
    sqlite3_close(db); 
    return removed;
}

static void remove_selected(GtkButton *button, gpointer user_data) {
    GtkListBox *list = GTK_LIST_BOX(user_data);
    GtkListBoxRow *row = gtk_list_box_get_selected_row(list);
    if (row == NULL)
        return;

    const char *path = gtk_label_get_text(GTK_LABEL(gtk_list_box_row_get_child(row)));
    char *message = NULL;
    int status = 0;
    if (!g_spawn_command_line_sync("pgrep -x usbkeyd", NULL, NULL, &status, NULL) ||
        !WIFEXITED(status) || WEXITSTATUS(status) != 1) {
        message = g_strdup("Stop protection before removing folders.");
    } else if (remove_target(path, &message)) {
        refresh_folder_list(list);
        return;
    }

    GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(button))),
        GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "%s", message);
    g_signal_connect_swapped(dialog, "response", G_CALLBACK(gtk_window_destroy), dialog);
    gtk_window_present(GTK_WINDOW(dialog));
    g_free(message);
}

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
        return;
    }

    //create and prepare the query
    const char *sql = "INSERT INTO protected_targets (path, original_mode) "
                  "VALUES (?, ?) ON CONFLICT(path) DO NOTHING;";
    int rc2 = sqlite3_prepare_v2(db, sql,-1, &stmt, NULL);
    if (rc2 != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        return;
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
    refresh_folder_list(g_object_get_data(G_OBJECT(user_data), "folder-list"));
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

static gboolean save_usb_config(const char *drive_root)
{
    struct stat info;
    if (stat(drive_root, &info) != 0)
        return FALSE;

    struct udev *udev = udev_new();
    if (udev == NULL)
        return FALSE;

    struct udev_device *block =
        udev_device_new_from_devnum(udev, 'b', info.st_dev);

    if (block == NULL) {
        udev_unref(udev);
        return FALSE;
    }

    struct udev_device *usb =
        udev_device_get_parent_with_subsystem_devtype(
            block, "usb", "usb_device");

    const char *vid = usb
        ? udev_device_get_sysattr_value(usb, "idVendor") : NULL;
    const char *pid = usb
        ? udev_device_get_sysattr_value(usb, "idProduct") : NULL;
    const char *serial = usb
        ? udev_device_get_sysattr_value(usb, "serial") : NULL;

    gboolean success = FALSE;

    if (vid && pid && serial && serial[0] != '\0') {
        FILE *config = fopen("usb.conf", "w");

        if (config != NULL) {
            int written = fprintf(config,
                                  "VID=0x%s\nPID=0x%s\nSERIAL=%s\n",
                                  vid, pid, serial);
            int closed = fclose(config);
            success = written >= 0 && closed == 0;
        }
    }

    udev_device_unref(block);
    udev_unref(udev);
    return success;
}

static void show_usb_error(GtkWindow *parent)
{
    GtkWidget *dialog = gtk_message_dialog_new(
        parent,
        GTK_DIALOG_MODAL,
        GTK_MESSAGE_ERROR,
        GTK_BUTTONS_CLOSE,
        "%s",
        "Could not identify the USB drive or write usb.conf.");

    g_signal_connect_swapped(dialog, "response",
                             G_CALLBACK(gtk_window_destroy), dialog);
    gtk_window_present(GTK_WINDOW(dialog));
}

static void usb_chooser_response(GtkNativeDialog *native_dialog,
                                 int response,
                                 gpointer user_data)
{
    GtkCheckButton *check_button = GTK_CHECK_BUTTON(user_data);
    GtkWindow *parent = GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(check_button)));

    if (response == GTK_RESPONSE_ACCEPT) {
        GFile *selected_folder = gtk_file_chooser_get_file(
            GTK_FILE_CHOOSER(native_dialog));
        char *drive_root = selected_folder
            ? g_file_get_path(selected_folder) : NULL;

        if (drive_root == NULL || !save_usb_config(drive_root)) {
            show_usb_error(parent);
        } else {
            gtk_check_button_set_active(check_button, TRUE);
        }

        g_free(drive_root);
        g_clear_object(&selected_folder);
    }

    g_object_unref(native_dialog);
}

static void usb_selector(GtkWidget *widget, gpointer user_data)
{
    GtkWindow *parent = GTK_WINDOW(gtk_widget_get_root(widget));
    GtkFileChooserNative *dialog = gtk_file_chooser_native_new(
        "Choose the USB drive to use as the key",
        parent,
        GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
        "Select Drive",
        "Cancel");

    g_signal_connect(dialog, "response",
                     G_CALLBACK(usb_chooser_response), user_data);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(dialog));
}


static void go_button_clicked(GtkWidget *widget, gpointer user_data){

    //bring file_check and usb_check into this function
    GtkCheckButton *file_check = g_object_get_data(G_OBJECT(widget), "file-check");
    GtkCheckButton *usb_check = g_object_get_data(G_OBJECT(widget), "usb-check");
    
    // get checkbox booleans
    bool file_selected = gtk_check_button_get_active(file_check);
    bool usb_selected = gtk_check_button_get_active(usb_check);
    
    

    // check if both checkboxes are true
    if (file_selected == 1 && usb_selected == 1){
        //run start script    
        int status = system("bash ./start.sh");
    
        // check if script ran
        if (status == -1){
            g_printerr("CONFIG: Start script failed to load ");
        }else {
            g_printerr("CONFIG: Script finished with status: %d\n", status);
        }
        
    } else if (file_selected == 0 && usb_selected == 1) {
        g_printerr("CONFIG: Please select files before proceeding");
    } else if (file_selected == 1 && usb_selected == 0){
        g_printerr("CONFIG: Please select USB device before proceeding. ");
    } else if (file_selected == 0 && usb_selected == 0){
        g_printerr("CONFIG: Please select files and usb drive before proceeding.");
    } else {
        g_printerr("CONFIG: Unknown error occurred");
    }
    
}

static void stop_button_clicked(GtkButton *button, gpointer user_data){
    (void)button;
    (void)user_data;

    int status = system("bash ./stop.sh");
    if (status != 0){
        g_printerr("CONFIG: Stop script failed\n");
    }
}

static void on_activate(GtkApplication *app, gpointer user_data) {
    
    if (initialize_database() == -1) return;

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
    g_signal_connect(usb_select, "clicked", G_CALLBACK(usb_selector), usb_check);

    //Go button
    GtkWidget *go_button = gtk_button_new_with_label("Go");
    gtk_widget_set_size_request(go_button, 100, 48);
    g_signal_connect(go_button, "clicked", G_CALLBACK(go_button_clicked),NULL);
    GtkWidget *overlay = gtk_overlay_new();
    gtk_window_set_child(GTK_WINDOW(window), overlay);

    // attach file_check and usb_check to the go button
    g_object_set_data(G_OBJECT(go_button), "file-check", file_check);
    g_object_set_data(G_OBJECT(go_button), "usb-check", usb_check);
   

    GtkWidget *stop_button = gtk_button_new_with_label("Stop");
    gtk_widget_set_size_request(stop_button, 100, 48);
    g_signal_connect(stop_button, "clicked", G_CALLBACK(stop_button_clicked), NULL);

    // align Stop and Go to the bottom right
    GtkWidget *button_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_append(GTK_BOX(button_row), stop_button);
    gtk_box_append(GTK_BOX(button_row), go_button);
    gtk_widget_set_halign(button_row, GTK_ALIGN_END);
    gtk_widget_set_valign(button_row, GTK_ALIGN_END);
    gtk_widget_set_margin_end(button_row, 16);
    gtk_widget_set_margin_bottom(button_row, 16);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), button_row);

    // box for the two buttons
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
    gtk_overlay_set_child(GTK_OVERLAY(overlay), box);

    //appends button to the box
    gtk_box_append(GTK_BOX(box), file_select);
    GtkWidget *folder_list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(folder_list), GTK_SELECTION_SINGLE);
    gtk_box_append(GTK_BOX(box), folder_list);
    g_object_set_data(G_OBJECT(folder_list), "folder-check", file_check);
    g_object_set_data(G_OBJECT(file_check), "folder-list", folder_list);
    refresh_folder_list(GTK_LIST_BOX(folder_list));
    GtkWidget *remove_button = gtk_button_new_with_label("Remove selected folder");
    g_signal_connect(remove_button, "clicked", G_CALLBACK(remove_selected), folder_list);
    gtk_box_append(GTK_BOX(box), remove_button);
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

