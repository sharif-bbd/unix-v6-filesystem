/**
 * @file u6fs_fuse.c
 * @brief interface to FUSE (Filesystem in Userspace)
 *
 * @date 2022
 * @author Édouard Bugnion, Ludovic Mermod
 *  Inspired from hello.c from:
 *    FUSE: Filesystem in Userspace
 *    Copyright (C) 2001-2007  Miklos Szeredi <miklos@szeredi.hu>
 *
 *  This program can be distributed under the terms of the GNU GPL.
 */

#define FUSE_USE_VERSION 26
#define _DEFAULT_SOURCE // to remove vscode errors tilde 
#define ERR_FILLER 1
#include <fuse.h>
#include <string.h>
#include <fcntl.h>

#include <stdlib.h> // for exit()
#include "mount.h"
#include "error.h"
#include "inode.h"
#include "direntv6.h"
#include "u6fs_utils.h"
#include "u6fs_fuse.h"
#include "util.h"

static struct unix_filesystem* theFS = NULL; // usefull for tests

int fs_getattr(const char *path, struct stat *stbuf)
{   
    // checking that the arguments aren't NULL
    M_REQUIRE_NON_NULL(path); 
    M_REQUIRE_NON_NULL(stbuf); 
    M_REQUIRE_NON_NULL(theFS); 

    // getting the inode number while checking for errors
    int err = direntv6_dirlookup(theFS, ROOT_INUMBER, path);
    if (err < ERR_NONE) return err; 
    // now considering the return value of dirlookup as an inode number
    const uint16_t inr = (uint16_t) err; 

    // getting the inode from its number while checking for errors
    struct inode inode; 
    err = inode_read(theFS, inr, &inode); 
    if(err != ERR_NONE) return err ; 

    // initializing and completing the stat structure
    memset(stbuf, 0, sizeof(struct stat));
    stbuf->st_ino = inr; 
    stbuf->st_mode = S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH; 
    stbuf->st_mode |= (inode.i_mode & IFDIR) ? S_IFDIR : S_IFREG;
    stbuf->st_nlink = inode.i_nlink; 
    stbuf->st_uid = inode.i_uid; 
    stbuf->st_gid = inode.i_gid; 
    stbuf->st_size = inode_getsize(&inode); 
    stbuf->st_blksize = SECTOR_SIZE; 
    stbuf->st_blocks = inode_getsectorsize(&inode) / SECTOR_SIZE; 
    
    return ERR_NONE; 
}

// Insert directory entries into the directory structure, which is also passed to it as buf
int fs_readdir(const char *path, void *buf, fuse_fill_dir_t filler, off_t offset _unused, struct fuse_file_info *fi)
{
    // checking that the arguments aren't NULL
    M_REQUIRE_NON_NULL(path); 
    M_REQUIRE_NON_NULL(buf); 
    M_REQUIRE_NON_NULL(filler); 
    M_REQUIRE_NON_NULL(fi); 
    M_REQUIRE_NON_NULL(theFS); 

    // getting the inode number of the file while checking for errors
    int err = direntv6_dirlookup(theFS, ROOT_INUMBER, path);
    if (err < ERR_NONE) return err; 
    // now considering the return value of dirlookup as an inode number
    const uint16_t inr = (uint16_t) err; 

    // opening the directory reader while checking for errors
    struct directory_reader d; 
    err =  direntv6_opendir(theFS, inr, &d);
    if(err != ERR_NONE) return err; 

    // filling the buffer for the two special directories
    filler(buf, ".", NULL, 0);
    filler(buf, "..", NULL, 0);

    // looping on all children of the directory to fill the buffer
    char child_name[DIRENT_MAXLEN + 1];
    uint16_t child_inr = 0; 
    int in_err = ERR_NONE; 
    while(in_err == ERR_NONE && (err = direntv6_readdir(&d, child_name, &child_inr)) == 1){
        in_err = filler(buf, child_name, NULL, 0); 
    }

    //returning a potential error from filler or direntv6_readdir
    return in_err == ERR_FILLER ? ERR_NOMEM : err; 
}

int fs_read(const char *path, char *buf, size_t size, off_t offset, struct fuse_file_info *fi)
{
    // checking that the arguments aren't NULL
    M_REQUIRE_NON_NULL(path); 
    M_REQUIRE_NON_NULL(buf); 
    M_REQUIRE_NON_NULL(fi); 
    M_REQUIRE_NON_NULL(theFS); 

    // getting the inode number of the file while checking for errors 
    int err = direntv6_dirlookup(theFS, ROOT_INUMBER, path);
    if (err < ERR_NONE) return err; 
    // now considering the return value of dirlookup as an inode number
    const uint16_t inr = (uint16_t) err; 

    // Opening the file as a filev6 while checking for errors 
    struct filev6 file;
    err = filev6_open(theFS, inr, &file);
    if(err != ERR_NONE) return err; 

    // updating the offset of the file
    err = filev6_lseek(&file, (int32_t) offset); 
    if(err != ERR_NONE) return err;  

    // iterating to read the file sector by sector while the file is not to its end,
    // no errors occurred, and we haven't read more than 64Ko
    size_t buffer_offset = 0; 
    uint8_t buffer[SECTOR_SIZE];
    while(buffer_offset < size 
            && (err = filev6_readblock(&file, buffer)) > 0){      

        // since no errors occured, we consider the output of readblock
        // as a number of bytes     
        size_t bytes_read = (size_t) err; 

        // we cannot copy more bytes than the place left in the buffer
        bytes_read = MIN(bytes_read, size - buffer_offset);
        memcpy(buf + buffer_offset, buffer, bytes_read);     
        buffer_offset += bytes_read; 
         
    }

    //returning a potential error or the number of bytes read
    return err < ERR_NONE ? err : (int) buffer_offset;
}

static struct fuse_operations available_ops = {
    .getattr = fs_getattr,
    .readdir = fs_readdir,
    .read    = fs_read,
};

int u6fs_fuse_main(struct unix_filesystem *u, const char *mountpoint)
{
    M_REQUIRE_NON_NULL(mountpoint);

    theFS = u;  // /!\ GLOBAL ASSIGNMENT
    const char *argv[] = {
        "u6fs",
        "-s",               // * `-s` : single threaded operation
        "-f",              // foreground operation (no fork).  alternative "-d" for more debug messages
        "-odirect_io",      //  no caching in the kernel.
#ifdef DEBUG
        "-d",
#endif
        //  "-ononempty",    // unused
        mountpoint
    };
    // very ugly trick when a cast is required to avoid a warning
    void *argv_alias = argv;

    utils_print_superblock(theFS);
    int ret = fuse_main(sizeof(argv) / sizeof(char *), argv_alias, &available_ops, NULL);
    theFS = NULL; // /!\ GLOBAL ASSIGNMENT
    return ret;
}

#ifdef CS212_TEST
void fuse_set_fs(struct unix_filesystem *u)
{
    theFS = u;
}
#endif
