/**
 * @file u6fs.c
 * @brief Command line interface
 *
 * @author Édouard Bugnion, Ludovic Mermod
 * @date 2022
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "error.h"
#include "mount.h"
#include "u6fs_utils.h"
#include "inode.h"
#include "direntv6.h"
#include "u6fs_fuse.h"


int add_cmd(struct unix_filesystem* u, char* argv[]); 


/* *************************************************** *
 * TODO WEEK 04-07: Add more messages                  *
 * *************************************************** */
static void usage(const char *execname, int err)
{
    if (err == ERR_INVALID_COMMAND) {
        pps_printf("Available commands:\n");
        pps_printf("%s <disk> sb\n", execname);
        pps_printf("%s <disk> inode\n", execname);             
        pps_printf("%s <disk> cat1 <inr>\n", execname);
        pps_printf("%s <disk> shafiles\n", execname); 
        pps_printf("%s <disk> tree\n", execname); 
        pps_printf("%s <disk> fuse <mountpoint>\n", execname); 
        pps_printf("%s <disk> bm\n", execname); 
        pps_printf("%s <disk> mkdir </path/to/newdir>\n", execname); 
        pps_printf("%s <disk> add <dest> <src>\n", execname); 
        
    } else if (err > ERR_FIRST && err < ERR_LAST) {
        pps_printf("%s: Error: %s\n", execname, ERR_MESSAGES[err - ERR_FIRST]);
    } else {
        pps_printf("%s: Error: %d (UNDEFINED ERROR)\n", execname, err);
    }
}

#define CMD(a, b) (strcmp(argv[2], a) == 0 && argc == (b))

/* *************************************************** *
 * TODO WEEK 04-11: Add more commands                  *
 * *************************************************** */
/**
 * @brief Runs the command requested by the user in the command line, or returns ERR_INVALID_COMMAND if the command is not found.
 *
 * @param argc (int) the number of arguments in the command line
 * @param argv (char*[]) the arguments of the command line, as passed to main()
 */
int u6fs_do_one_cmd(int argc, char *argv[])
{
    if (argc < 3) return ERR_INVALID_COMMAND;

    struct unix_filesystem u = {0};
    int error = mountv6(argv[1], &u), err2 = 0;

    if (error != ERR_NONE) {
        debug_printf("Could not mount fs%s", "\n");
        return error;
    }

    if (CMD("sb", 3)) {
        error = utils_print_superblock(&u);
    } else if (CMD("inode", 3)){
        error = inode_scan_print(&u);    
    } else if (CMD ("cat1", 4)) {
    	error = utils_cat_first_sector(&u, (uint16_t) atoi(argv[3])) ;     
    } else if (CMD("shafiles", 3)){
    	error = utils_print_sha_allfiles(&u) ; 
    } else if (CMD("tree", 3)) {
        error = direntv6_print_tree(&u, ROOT_INUMBER, ""); 
    } else if (CMD("fuse", 4)) {
        error = u6fs_fuse_main(&u, argv[3]); 
    } else if (CMD("bm", 3)) {
        error = utils_print_bitmaps(&u); 
    } else if (CMD("mkdir", 4)) {
        int inr = direntv6_create(&u, argv[3], IFDIR); 
        error = (inr < ERR_NONE) ? inr : ERR_NONE; 
    } else if (CMD("add", 5)) {
        error = add_cmd(&u, argv);
    } else {
    	error = ERR_INVALID_COMMAND;
    }

    err2 = umountv6(&u);
    return (error == ERR_NONE ? err2 : error);
}

int add_cmd(struct unix_filesystem* u, char* argv[]){

    //making the non null requirement and initializing an error
    M_REQUIRE_NON_NULL(u);
    int err = ERR_NONE;

    //setting the mode of our file so that it can be executable readable and writable
    uint16_t mode = IEXEC|IREAD|IWRITE;

    // Open the source file from the local system to read its bytes
    FILE* f = fopen(argv[4], "rb");
    if(f == NULL) return ERR_NO_SUCH_FILE;

    // Get the length of the file by computing the length between the end and 
    // beginning of the file
    err = fseek(f, 0, SEEK_END);
    if(err != ERR_NONE) return ERR_IO;
    size_t length = (size_t) ftell(f);
    err = fseek(f, 0, SEEK_SET);
    if(err != ERR_NONE) return ERR_IO;

    // Check that the length of the source file is within the allowed boundaries
    if(length > SMALL_FILE_MAX_SIZE) return ERR_FILE_TOO_LARGE;

    // Initialize a buffer to store the content of the source file 
    char * buf = calloc(length, sizeof(uint8_t));
    if(buf == NULL) return ERR_NOMEM;

    // Read the source file and store the content in the buffer and checking that
    // all the file has been read
    size_t read = fread(buf, sizeof(uint8_t), length, f);
    if(read != length) {
        free(buf);
        return ERR_IO;
    } 

    // copy the source file to the destination given in argv[3] in our filesystem
    err = direntv6_addfile(u, argv[3], mode, buf, length);

    // Free the memory allocated for the buffer now that it is no longer needed
    free(buf);
    return err;
}

#ifndef FUZZ
/**
 * @brief main function, runs the requested command and prints the resulting error if any.
 */
int main(int argc, char *argv[])
{
    int ret = u6fs_do_one_cmd(argc, argv);
    if (ret != ERR_NONE) {
        usage(argv[0], ret);
    }
    return ret;
}
#endif
