#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "unixv6fs.h"
#include "filev6.h"
#include "mount.h"
#include "direntv6.h"
#include "error.h"
#include "inode.h"


int direntv6_opendir(const struct unix_filesystem *u, uint16_t inr, struct directory_reader *d){
    // Check if the parameters are NULL
    M_REQUIRE_NON_NULL(u); 
    M_REQUIRE_NON_NULL(d); 

    //reading the fv6 with inode of index inr 
    struct filev6 fv6; 
    int error = filev6_open(u, inr, &fv6);
    if(error != ERR_NONE) return error; 

    //checking that the inode represents a directory 
    if(!(fv6.i_node.i_mode & IFDIR)) return ERR_INVALID_DIRECTORY_INODE; 
    
    //initialize the directory reader
    *d = (struct directory_reader) {.fv6 = fv6, .dirs = {{0, ""}}, .cur = 0, .last = 0};         

    return ERR_NONE; 

}


int direntv6_readdir(struct directory_reader *d, char *name, uint16_t *child_inr){
    // Check if the parameters are NULL
    M_REQUIRE_NON_NULL(d); 
    M_REQUIRE_NON_NULL(name); 
    M_REQUIRE_NON_NULL(child_inr); 

    //checking if we have to reload a sector or not
    if(d->cur == d->last){
        struct direntv6 tmp [DIRENTRIES_PER_SECTOR]; 
        int bytes_read = filev6_readblock(&(d->fv6), tmp); 

        //checking if an error occured
        if(bytes_read < 0 ) return bytes_read; 
        //checking if we've reached the end of the file
        if(bytes_read == 0) return ERR_NONE; 

        //if no error happened, update dirs, cur and last
        d->last = bytes_read / (int) sizeof(struct direntv6); 
        d->cur = 0; 
        memcpy(d->dirs, tmp, DIRENTRIES_PER_SECTOR * sizeof(struct direntv6)); 
    }

    //copy the name of the file in the name (OUT) argument, and making sure that it
    //isn't non-null terminating, then copy the inode number
    strncpy(name, d->dirs[d->cur].d_name, DIRENT_MAXLEN); 
    name[DIRENT_MAXLEN] = '\0'; 
    *child_inr = d->dirs[d->cur].d_inumber; 
    ++ d->cur; 
    return 1 ;

}


//debugging routine; print a subtree (note: recursive)
int direntv6_print_tree(const struct unix_filesystem *u, uint16_t inr, const char *prefix){

    // Check if the parameters are NULL 
    M_REQUIRE_NON_NULL(u);
    M_REQUIRE_NON_NULL(prefix); 

    //get the directory_reader and checking for errors
    struct directory_reader d;
    int err = direntv6_opendir(u, inr, &d);
    if(err != ERR_NONE) return err;
    
    //allocate memory to store the new prefix (+ 2 for '/' and '/0') and initialize child's infos
    const size_t prefix_size = strlen(prefix);
    char* new_prefix = calloc(prefix_size + DIRENT_MAXLEN + 2, sizeof(char));
    char name[DIRENT_MAXLEN + 1];
    uint16_t child_inr = 0;

    // Printing the current prefix (which is a directory)
    pps_printf("%s /", SHORT_DIR_NAME);
    pps_printf("%s\n", prefix);

    // initializing an inner error then loop while there are still more children to go through
    int in_err = ERR_NONE ; 
    
    while(in_err == ERR_NONE && (err = direntv6_readdir(&d, name, &child_inr)) == 1){

        // Concatenate the prefix and the name of the current child into a new prefix 
        //with '/' and '/0' appended for the recursive call
        snprintf(new_prefix, prefix_size + DIRENT_MAXLEN + 2, "%s%s/", prefix, name);
        in_err = direntv6_print_tree(u, child_inr, new_prefix);

        // checking if the current child is a file, if yes print its name
        if(in_err == ERR_INVALID_DIRECTORY_INODE){
            pps_printf("%s /", SHORT_FIL_NAME);
            pps_printf("%.*s\n", ((int) strlen(new_prefix)) - 1, new_prefix);
            in_err = ERR_NONE ; 
        }  

    }

    // We free the allocated memory and return the error 
    free(new_prefix);
    new_prefix = NULL;
    return in_err == ERR_NONE ? err : in_err;
}


int direntv6_dirlookup_core(const struct unix_filesystem *u, const uint16_t inr, const char *entry, const size_t entry_size){
    
    //check if arguments are null
    M_REQUIRE_NON_NULL(u);
    M_REQUIRE_NON_NULL(entry);

    //if the entry size is 0, we have already found our inode
    if (entry_size == 0) return inr; 

    // Creating another pointer that will point at the first character of entry after the slashes
    // If there is no such character it means we are looking for the directory we are already in
    const char* clean_entry = entry;
    const char slash = '/';
    while(strncmp(&slash, clean_entry, sizeof(char)) == 0){
        clean_entry += 1;
    }
    if(strlen(clean_entry) == 0) return inr; 

    //Getting the directory reader corresponding to the targeted inode and checking for errors
    struct directory_reader d;
    int err = direntv6_opendir(u, inr, &d);
    if(err != ERR_NONE) return err;

    // Creating an array and uint16_t to store the name of the next child and its inode number
    char name[DIRENT_MAXLEN + 1];
    uint16_t child_inr = 0;


    // loop while we still have other children to search
    while(((err = direntv6_readdir(&d, name, &child_inr)) == 1)){

        // If the name of the next children is the same as the 1st prefix in our entry
        const size_t name_size= strlen(name);
        if((strncmp(name, clean_entry, name_size) == 0) && 
            (clean_entry[name_size] == slash || clean_entry[name_size] == '\0')){

            // strchr is used to skip the first prefix in our next entry for the recursive call
            // by searching the next '/', if there are none, we found the inode (= child_inr)
            const char * next_entry = strchr(clean_entry, slash);
            if (next_entry == NULL) return child_inr; 
            return direntv6_dirlookup_core(u, child_inr,  next_entry, strlen(next_entry));
        }
        
    }

    // If we get here, it means the file was not found
    return ERR_NO_SUCH_FILE ; 
}

int direntv6_dirlookup(const struct unix_filesystem *u, uint16_t inr, const char *entry){
    //check if arguments are null 
    M_REQUIRE_NON_NULL(u);
    M_REQUIRE_NON_NULL(entry);

    return direntv6_dirlookup_core(u, inr, entry, strlen(entry));
}

int direntv6_create(struct unix_filesystem *u, const char *entry, uint16_t mode){

    // check if arguments are null
    M_REQUIRE_NON_NULL(u);
    M_REQUIRE_NON_NULL(entry);

    const char slash = '/'; 

    // obtain the child and its length from the absolute path and check that
    // a child actually exists 
    const char* child = strrchr(entry, slash); 
    if(child == NULL) return ERR_BAD_PARAMETER; 
    size_t child_length = strlen(child) - 1; //-1 to not take the '/' into account

    //verify that the child name is not just the slash, then make it point to the 
    //first character after the slash
    if(child_length == 0) return ERR_BAD_PARAMETER; 
    child += 1; 

    if(child_length > DIRENT_MAXLEN) return ERR_FILENAME_TOO_LONG; 

    //obtain the size of the parent's path
    const size_t parent_length = (size_t) (child - entry);

    //allocate memory to store the parent and get the parent path from entry
    char* parent = calloc(parent_length + 1, sizeof(char)); 
    if(parent == NULL) return ERR_NOMEM;
    strncpy(parent, entry, parent_length);
    
    //obtaining the parent_inr and checking for errors and if it exists 
    int err = direntv6_dirlookup(u, ROOT_INUMBER, parent);
    if(err < ERR_NONE){
        free(parent); 
        return err; 
    } 
    //if no error occured we can safely consider the return value as an inode number
    uint16_t parent_inr = (uint16_t) err; 

    //checking that the child doesn't exist
    err = direntv6_dirlookup(u, parent_inr, child);
    if (err != ERR_NO_SUCH_FILE) {
        free(parent); 
        return (err >= ROOT_INUMBER) ? 
                        ERR_FILENAME_ALREADY_EXISTS : err;
    }

    //writing the new inode for the child on the disk
    struct filev6 child_fv6; 
    err = filev6_create(u, mode, &child_fv6); 
    if(err != ERR_NONE){
        free(parent); 
        return err;
    } 
    
    //creating a direntv6 structure storing the child's informations
    struct direntv6 dv6; 
    memset(&dv6, 0, sizeof(dv6)); 
    dv6.d_inumber = child_fv6.i_number;
    strncpy(dv6.d_name, child, child_length);

    // creating a filev6 structure storing the parent's information while checking for errors
    struct filev6 fv6;
    err = filev6_open(u, parent_inr, &fv6);
    if (err != ERR_NONE) {
        free(parent); 
        return err;
    }

    //writing on the disk the content of the direntv6 and checking that no error occurred
    err = filev6_writebytes(&fv6, &dv6, sizeof(dv6));
    free(parent); 

    return (err < ERR_NONE) ? err : child_fv6.i_number; 
}

int direntv6_addfile(struct unix_filesystem *u, const char* entry, uint16_t mode, char* buf, size_t size){
    //Check the parameter aren't null
    M_REQUIRE_NON_NULL(u);
    M_REQUIRE_NON_NULL(entry);
    M_REQUIRE_NON_NULL(buf);

    // Create the file in the hierarchy and get its inode number while checking for errors
    int err =  direntv6_create(u, entry, mode);
    if(err < ERR_NONE) return err; 
    
    //since no error occured we can safely consider the return value as an inode number
    uint16_t child_inr = (uint16_t) err; 

    //Get the filev6 of the child and write it on the disk
    struct filev6 fv6;
    err = filev6_open(u, child_inr, &fv6);
    if(err != ERR_NONE) return err;
    err = filev6_writebytes(&fv6, buf, size);
    return err;
}

