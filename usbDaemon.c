#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <signal.h>
#include <sys/stat.h>
#include <sqlite3.h>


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

//fill FileEntry array with CONFIG_FILE values for reuse
int load_file_entries(){
    //open and read the file in the CONFIG_FILE variable
    FILE *config = fopen(CONFIG_FILE, "r");
    
    //if can't open file print error
    if (config == NULL) {
        perror("FILE: Error opening file\n");
        return -1;
    }

    //create line variable (array of chars)
    char line [256];
    int i = 0;
    //walk through the file one line at a time
    while (fgets(line, sizeof(line), config) != NULL) {
        
        // clean line input
        if (strchr(line, '\n') == NULL && !feof(config)) {
            fprintf(stderr, "FILE: Path too long, skipping line\n");
            int ch;
            while ((ch = fgetc(config)) != '\n' && ch != EOF); // Flush rest of line
            continue;
        }

        // strip trailing newline ('\n') and return ('\r')
        line[strcspn(line, "\r\n")] = '\0';

        // skip empty lines or comment lines starting with '#'
        if (line[0] == '\0' || line[0] == '#') {
            continue;
        }
        //checks if array is out of space
        if (i > 99) {
            fprintf(stderr, "FILE: Too many paths in %s (maximum 100)\n", CONFIG_FILE);
            fclose(config);
            return -1;
        }
        struct stat file_info;
        if (stat(line, &file_info) == -1) {
            perror(line);
            fclose(config);
            return -1;
        }
        //writes to the entries struct array
        strcpy(entries[i].path, line);
        entries[i].mode = file_info.st_mode;
        i++;

        
    }

    fclose(config);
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
int main (void){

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
    

    // TEMPORARY - lock when run - for testing
    lock_files(entry_count);

    int last_state = -2;

    //set loop to constantly read the state of what USB is currently inserted (until stop.sh is ran)
    while (!stop){
        
        // read the key state for the following if statement
        int state =  read_key_state();

        if(state != last_state){ 
            if (state == -1){
                printf("DAEMON: KERNEL MODULE IS NOT LOADED\n");
                
            }else if(state == 1){
                printf("DAEMON: KEY DETECTED, UNLOCKING FILES...\n");
                
            }else {
                printf("DAEMON: KEY IS NOT INSERTED\n");
            }
            
            //lock or unlock files
            if (state == 1){
                unlock_files(entry_count);
                printf("DAEMON: FILES UNLOCKED\n");
            }else{
                lock_files(entry_count);
                printf("DAEMON: FILES LOCKED\n");
            }
        
        fflush(stdout);

        //remember state for next loop iteration.
        last_state = state;
        }

        //wait another second to check again
        sleep(1);
    
    }

    // lock files on exit
    printf("DAEMON: SIGTERM recieved, shutting down\n");
    lock_files(entry_count);

    return 0;

}

