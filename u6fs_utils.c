/**
 * @file u6fs_utils.c
 * @brief Utilities (mostly dump) for UV6 filesystem
 * @author Aurélien Soccard / EB
 * @date 2022
 */

#include <string.h> // memset
#include <inttypes.h>
#include <openssl/sha.h>
#include "mount.h"
#include "sector.h"
#include "error.h"
#include "u6fs_utils.h"
#include "inode.h"
#include "filev6.h"
#include "bmblock.h"





int utils_print_superblock(const struct unix_filesystem *u)
{
    M_REQUIRE_NON_NULL(u);
    pps_printf("**********FS SUPERBLOCK START**********\n");
    pps_printf("%-20s: %" PRIu16 "\n", "s_isize",       u->s.s_isize      );
    pps_printf("%-20s: %" PRIu16 "\n", "s_fsize",       u->s.s_fsize      );
    pps_printf("%-20s: %" PRIu16 "\n", "s_fbmsize",     u->s.s_fbmsize    );
    pps_printf("%-20s: %" PRIu16 "\n", "s_ibmsize",     u->s.s_ibmsize    );
    pps_printf("%-20s: %" PRIu16 "\n", "s_inode_start", u->s.s_inode_start);
    pps_printf("%-20s: %" PRIu16 "\n", "s_block_start", u->s.s_block_start);
    pps_printf("%-20s: %" PRIu16 "\n", "s_fbm_start",   u->s.s_fbm_start  );
    pps_printf("%-20s: %" PRIu16 "\n", "s_ibm_start",   u->s.s_ibm_start  );
    pps_printf("%-20s: %" PRIu8 "\n", "s_flock",        u->s.s_flock      );
    pps_printf("%-20s: %" PRIu8 "\n", "s_ilock",        u->s.s_ilock      );
    pps_printf("%-20s: %" PRIu8 "\n", "s_fmod",         u->s.s_fmod       );
    pps_printf("%-20s: %" PRIu8 "\n", "s_ronly",        u->s.s_ronly      );
    pps_printf("%-20s: [%" PRIu16 "] %" PRIu16 "\n", "s_time", u->s.s_time[0], u->s.s_time[1]);
    pps_printf("**********FS SUPERBLOCK END**********\n");
    return ERR_NONE;
}

static void utils_print_SHA_buffer(unsigned char *buffer, size_t len)
{
    unsigned char sha[SHA256_DIGEST_LENGTH];
    SHA256(buffer, len, sha);
    for (int i = 0; i < SHA256_DIGEST_LENGTH; ++i) {
        pps_printf("%02x", sha[i]);
    }
    pps_printf("\n");
}


// printing the content of the inode passed in argument
int utils_print_inode(const struct inode *in){
    pps_printf("**********FS INODE START**********\n"); 
    //checking if the pointer to the inode is null
    if(in == NULL){
        pps_printf("NULL ptr");
    }else{
        pps_printf("%-s: %" PRIu16 "\n", "i_mode",    in->i_mode);
        pps_printf("%-s: %" PRIu8 "\n", "i_nlink",    in->i_nlink);
        pps_printf("%-s: %" PRIu8 "\n", "i_uid",    in->i_uid);
        pps_printf("%-s: %" PRIu8 "\n", "i_gid",    in->i_gid);
        pps_printf("%-s: %" PRIu8 "\n", "i_size0",    in->i_size0);
        pps_printf("%-s: %" PRIu16 "\n", "i_size1",    in->i_size1);
        pps_printf("%-s: %" PRIu16 "\n", "size", inode_getsize(in));
    }
    pps_printf("**********FS INODE END************\n");
    return ERR_NONE;

}

// Print to stdout the first sector of a file
int utils_cat_first_sector(const struct unix_filesystem *u, uint16_t inr){

    //checking the pointer of the unix_filesystem isn't null
    M_REQUIRE_NON_NULL(u);

    //Opening the file as a filev6
    struct filev6 file;
    int error = filev6_open(u, inr, &file);
    
    //Checking that no error occurred during the opening
    if(error != ERR_NONE){
        pps_printf("filev6_open failed for inode #%d.\n", inr);
        return error; 
    }else{
        pps_printf("\nPrinting inode #%d:\n", inr);
        // Printing the content of the inode and checking that noo error occured
        error = utils_print_inode(&(file.i_node));
        if(error != ERR_NONE) return error; 
    }
    
    // Checking if the inode is a directory
    if(file.i_node.i_mode & IFDIR){
        pps_printf("which is a directory.\n");
    }else{

        //Printing the 1st sector of the file
        pps_printf("the first sector of data of which contains:\n");
        uint8_t buffer[SECTOR_SIZE];
        const int size = filev6_readblock(&file, buffer);
        // Checking that the reading of the block completed successfully
        if(size < ERR_NONE) return size; 
        //Printing the content of the sector
        pps_printf("%.*s----", size, buffer);

    }
    
    return ERR_NONE;
}

int utils_print_shafile(const struct unix_filesystem *u, uint16_t inr){
    // Checking that the unix_filesystem isn't NULL
    M_REQUIRE_NON_NULL(u);

    //Opening the file as a filev6 and checking for errors
    struct filev6 file;
    int error = filev6_open(u, inr, &file);
    if(error != ERR_NONE )return error;
   
    //if no errors occured, begin printing the SHA
    pps_printf("SHA inode %hu: ", inr);

    //Checking if the inode n°inr is a directory
    if(file.i_node.i_mode & IFDIR){
        pps_printf("%s\n", SHORT_DIR_NAME);
    }else{
        //Number of sectors that compose 8KiB
        const uint8_t max_num_sector = UTILS_HASHED_LENGTH / SECTOR_SIZE;

        //Making initializations for the while loop
        uint8_t buffer[UTILS_HASHED_LENGTH]; 
        size_t i = 0; 
        size_t total_bytes_read = 0; 
        int NOT_END_OF_FILE = 1; //indicates if we have reached the end of the file
        
        //Reading max 8 KiB worth of data one sector at a time 
        while(i < max_num_sector && error == ERR_NONE && NOT_END_OF_FILE){

            // Reading a sector from the file
            uint8_t buf[SECTOR_SIZE];
            const int bytes_read = filev6_readblock(&file, &buf);

            // Checking no problem occurred while reading the file
            if(bytes_read < 0) return bytes_read; 
           
            //stopping the loop if we have reached the end of the file   
            if(bytes_read == 0){
                NOT_END_OF_FILE = 0; 
                
            //else we append the bytes read to the string of size 8KiB 
            }else{
                for(size_t j = 0; j < (size_t) bytes_read; ++j){
                    buffer[total_bytes_read + j] = buf[j]; 
                }
                total_bytes_read += (size_t) bytes_read ; 
            }
            ++i; 

        }

        //Printing the SHA256 hashing of the string 
        utils_print_SHA_buffer(buffer, total_bytes_read);
    }

    return ERR_NONE;
}

//prints the sha of all files 
int utils_print_sha_allfiles(const struct unix_filesystem *u){
    // Checking argument isn't NULL
    M_REQUIRE_NON_NULL(u);

    pps_printf("Listing inodes SHA\n");

    //Looping over all the inodes and Printing the file
    for(uint16_t i = ROOT_INUMBER; i < MAX_INODE ; ++i){
        const int error = utils_print_shafile(u, i);
        // Catching all errors except for ERR_UNALLOCATED_INODE
        if(error != ERR_NONE && error != ERR_UNALLOCATED_INODE) return error;
    }
    return ERR_NONE;
}


#define sector_name "SECTORS"
#define inode_name "INODES"

//prints the bitmaps of the unix filesystem
int utils_print_bitmaps(const struct unix_filesystem *u){
    //checking that the filesystem isn't NULL
    M_REQUIRE_NON_NULL(u); 

    //using bm_print and returning err_none since bm_print cannot lead to errors
    bm_print(inode_name, u->ibm); 
    bm_print(sector_name, u->fbm); 
    return ERR_NONE; 
}
