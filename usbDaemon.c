#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <signal.h>
#include <sys/stat.h>
#include <sqlite3.h>
#include <libudev.h>
#include <stdlib.h>
#include <sys/sysmacros.h>


// global SIGTERM flag (while loop in main runs when stop = 0)
volatile sig_atomic_t stop = 0;


// handler to change sigterm value when program is stopped (updates the global "stop" variable)
void handle_sigterm(int sigterm) {
    stop = sigterm;
}

// Create a file in the kernel that the module will read. This file returns (Y) if the key is in, (N) if the key is not. 
#define KEY_STATE_FILE "/sys/module/usbkey/parameters/key_present"
#define CONFIG_FILE "filelist.conf"

// struct for file paths, permissions
typedef struct { 
    char path[256];
    mode_t mode;
} FileEntry;

// initialize FileEntry array (global)
static FileEntry entries[100];

//fill FileEntry array with sqlite database values for reuse
int load_file_entries(){
    
    sqlite3 *db = NULL;
    sqlite3_stmt *stmt = NULL;

    // open the db file
    int rc1= sqlite3_open_v2("permissions.db", &db, SQLITE_OPEN_READONLY, NULL);    

    if (rc1!= SQLITE_OK) {
        fprintf(stderr, "Cannot open database: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        return -1;
    }

    // create and prepare the query
    const char *sql = "SELECT path, original_mode FROM protected_targets";
    int rc2 = sqlite3_prepare_v2(db, sql,-1, &stmt, NULL);

    if (rc2 != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);
        return -1;
    }
    
    // walk through database rows and copy to array
    int rc3;
    int i = 0;
    while ((rc3 = sqlite3_step(stmt)) == SQLITE_ROW) {
        
        if (i > 99) {
            fprintf(stderr, "FILE: Too many paths in %s (maximum 100)\n", CONFIG_FILE);
            sqlite3_finalize(stmt);
            sqlite3_close(db);
            return -1;
        }
        
        // path empty or too big
        const unsigned char *path = sqlite3_column_text(stmt, 0);
        int path_length = sqlite3_column_bytes(stmt, 0);
        if (path == NULL || path_length == 0 || (size_t)path_length >= sizeof entries[i].path) {
            fprintf(stderr, "Invalid path in protected_targets at row %d\n", i + 1);
            sqlite3_finalize(stmt);
            sqlite3_close(db);
            return -1;
        }
        // copy path to array
        strcpy(entries[i].path, path);

        // copy mode to array
        entries[i].mode = sqlite3_column_int(stmt, 1);
        
        i++;
        }
        if (rc3 != SQLITE_DONE) {
            fprintf(stderr, "Failed to read protected_targets: %s\n", sqlite3_errmsg(db));
            sqlite3_finalize(stmt);
            sqlite3_close(db);
            return -1;
        }

        sqlite3_finalize(stmt);
        sqlite3_close(db);
        return i;
}


// READ KEY STATE
int read_key_state (void){

    //First, read the file using fopen(xxx , "r").
    FILE *f = fopen(KEY_STATE_FILE, "r");

    //Return if there is no file for troubleshooting
    if (f== NULL){
        return -1;
    }

    //Read the first character of the file
    //Returns ASCII value of Y or N
    //Since fget returns an 
    int c = fgetc(f);
    
    fclose(f);

    return c == 'Y';

}


// MOUNT STATE
int read_mount_state(unsigned int device_major, unsigned int device_minor) {
    FILE *mounts = fopen("/proc/self/mountinfo", "r");

    if (mounts == NULL) {
        perror("DAEMON: Error opening mountinfo");
        return -1;
    }

    char *line = NULL;
    size_t line_size = 0;
    int mounted = 0;

    // walk through the mounted devices one line at a time
    while (getline(&line, &line_size, mounts) != -1) {
        unsigned int row_major;
        unsigned int row_minor;

        // skip the first two fields and read the device number (example: 8:17)
        int fields = sscanf(line, "%*u %*u %u:%u", &row_major, &row_minor);
        if (fields == 2 && row_major == device_major && row_minor == device_minor) {
            mounted = 1;
            break;
        }
    }

    // if the read stopped early, report the error
    if (mounted == 0 && !feof(mounts)) {
        perror("DAEMON: Error reading mountinfo");
        mounted = -1;
    }

    free(line);
    fclose(mounts);
    return mounted;
}

// check if the configured USB drive or one of its partitions is mounted
int read_usb_mount_state(struct udev *udev, unsigned long vid,
                         unsigned long pid, const char *serial){
    struct udev_enumerate *devices = udev_enumerate_new(udev);
    if (devices == NULL) {
        return -1;
    }

    // get the disks and partitions
    if (udev_enumerate_add_match_subsystem(devices, "block") < 0 ||
        udev_enumerate_scan_devices(devices) < 0) {
        udev_enumerate_unref(devices);
        return -1;
    }

    int mounted = 0;
    struct udev_list_entry *entry;

    udev_list_entry_foreach(entry, udev_enumerate_get_list_entry(devices)) {
        const char *path = udev_list_entry_get_name(entry);
        struct udev_device *block = udev_device_new_from_syspath(udev, path);
        if (block == NULL) {
            continue;
        }

        // find the USB parent for this disk or partition
        struct udev_device *usb =
            udev_device_get_parent_with_subsystem_devtype(block, "usb", "usb_device");

        if (usb != NULL) {
            const char *vendor = udev_device_get_sysattr_value(usb, "idVendor");
            const char *product = udev_device_get_sysattr_value(usb, "idProduct");
            const char *key_serial = udev_device_get_sysattr_value(usb, "serial");

            if (vendor && product && key_serial &&
                strtoul(vendor, NULL, 16) == vid &&
                strtoul(product, NULL, 16) == pid &&
                strcmp(key_serial, serial) == 0) {

                dev_t number = udev_device_get_devnum(block);
                mounted = read_mount_state(major(number), minor(number));
            }
        }

        udev_device_unref(block);

        if (mounted != 0) {
            break;
        }
    }

    udev_enumerate_unref(devices);
    return mounted;
}

// UNLOCK FILES
void unlock_files(int entry_count){
        
    for(int i = 0; i < entry_count; i++) {
        if (chmod(entries[i].path, entries[i].mode) == 0) {
        printf("FILE: file unlock success at %s\n", entries[i].path);
        } else {
        printf("FILE: file unlock failed at %s\n", entries[i].path);
        }
    }
}

// LOCK FILES
void lock_files(int entry_count){

    for(int i = 0; i < entry_count; i++) {
        if (chmod(entries[i].path, 0000) == 0) {
        printf("FILE: file lock success at %s\n", entries[i].path);
        } else {
        printf("FILE: file lock failed at %s\n", entries[i].path);
        }
    }
}


// MAIN
int main (int argc, char *argv[]){

    if (argc != 4) {
    fprintf(stderr, "DAEMON: Expected VID, PID, and serial\n");
    return 1;
    }

    unsigned long vid = strtoul(argv[1], NULL, 16);
    unsigned long pid = strtoul(argv[2], NULL, 16);
    const char *serial = argv[3];

    // handle locking on program shutdown (used at bottom of main)
    struct sigaction action = {0};
    action.sa_handler = handle_sigterm;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    sigaction(SIGTERM, &action, NULL);

    // load the file entries in CONFIG_FILE into the array to be used iun locking/unlocking mechanisms
    int entry_count = load_file_entries();
    if (entry_count == -1) {
        fprintf(stderr, "DAEMON: FAILED TO LOAD PROTECTED PATHS, STARTUP ABORTED\n");
        return 1;
    }

    struct udev *udev = udev_new();
    if (udev == NULL) {
    fprintf(stderr, "DAEMON: Could not start udev\n");
    return 1;
    }
    

    // TEMPORARY - lock when run - for testing
    lock_files(entry_count);

    int last_access_allowed = 0;

    //set loop to constantly read the state of what USB is currently inserted (until stop.sh is ran)

    while (!stop) {
        int key_state = read_key_state();
        int mount_state = 0;
        if (key_state == 1) {
            mount_state = read_usb_mount_state(udev, vid, pid, serial);
        }
        int access_allowed = (key_state == 1 && mount_state == 1);

        if (access_allowed != last_access_allowed) {
            if (access_allowed) {
                printf("DAEMON: KEY MOUNTED, UNLOCKING FILES...\n");
                unlock_files(entry_count);
            } else {
                printf("DAEMON: KEY REMOVED OR UNMOUNTED, LOCKING FILES...\n");
                lock_files(entry_count);
            }

            last_access_allowed = access_allowed;
            fflush(stdout);
        }

        sleep(1);
    }

    // lock files on exit
    printf("DAEMON: SIGTERM recieved, locking files and shutting down...\n");
    lock_files(entry_count);
    udev_unref(udev);

    return 0;

}

