/**
 * @file mount.c
 * @brief mounts the filesystem
 *
 * @author Ludovic Mermod / Aurélien Soccard / Edouard Bugnion
 * @date 2022
 */

#include <string.h> // memset()
#include <inttypes.h>
#include <stdlib.h> //free()

#include "error.h"
#include "mount.h"
#include "sector.h"
#include "util.h" // for TO_BE_IMPLEMENTED() -- remove later
#include "unixv6fs.h"
#include "inode.h"

//prototype of helper function
void free_bmblock(struct bmblock_array **xbm); 


int mountv6(const char *filename, struct unix_filesystem *u)
{
    // Checking that the arguments aren't NULL
    M_REQUIRE_NON_NULL(filename);
    M_REQUIRE_NON_NULL(u);
    
    // Initializing the structure to 0
    memset(u, 0, sizeof(*u));

    // Opening the file in read/write binary mode
    u->f = fopen(filename, "rb+");

    // Check that no errors were raised during the opening of the file
    if(u->f == NULL) return ERR_IO;
    
    //bootblock is used to store the data read from the BOOTBLOCK 
    //so we need to make sure it is of big enough size
    uint8_t bootblock[SECTOR_SIZE];

    // Reading the BOOTBLOCK
    const int read_check_nb = sector_read((u->f), BOOTBLOCK_SECTOR, bootblock);

    // Checking that the read was successful and that the magic number is the same as expected
    if(read_check_nb != ERR_NONE){
        fclose(u->f);
        return read_check_nb;
    }else if(bootblock[BOOTBLOCK_MAGIC_NUM_OFFSET] != BOOTBLOCK_MAGIC_NUM){
        fclose(u->f);
        return ERR_BAD_BOOT_SECTOR;
    }

    // Assigning the content of the SUPERBLOCK_SECTOR to the superblock structure element of struct u
    const int read_check_super = sector_read((u->f), SUPERBLOCK_SECTOR, &(u->s)); 

    // Checking that the read of SUPERBLOCK was successful
    if(read_check_super != ERR_NONE){
        fclose(u->f);
        return read_check_super;
    }

    //allocating the inode bmblock array and checking that no failure occured
    u->ibm = bm_alloc(ROOT_INUMBER, u->s.s_isize * INODES_PER_SECTOR);
    if(u->ibm == NULL){
        fclose(u->f); 
        return ERR_NOMEM; 
    }

    //allocation the sector bmblock and checking the no failure occured
    u->fbm = bm_alloc(u->s.s_block_start, u->s.s_fsize);
    if(u->fbm == NULL){
        fclose(u->f); 
        free_bmblock(&(u->ibm)); 
        return ERR_NOMEM; 
    }


    //filling bmblock arrays
    for(uint16_t i = ROOT_INUMBER; i < u->s.s_isize * INODES_PER_SECTOR; ++i){
        //filling the inode array
        struct inode inode;
        const int check_inode = inode_read(u, i, &inode);

        //if the inode isn't unallocated we set it and its corresponding sector(s)
        if(check_inode != ERR_UNALLOCATED_INODE){
            bm_set(u->ibm, (uint64_t) i);

            //setting the sectors
            int32_t offset = 0; 
            int sector_num = 0; 
            //loop on all sectors of the inode while the offset isn't out of range
            //or no other errors happen in inode_findsector
            while((sector_num = inode_findsector(u, &inode, offset)) >= ERR_NONE){
                //if no error occured, we set the sector we found and increment the offset
                bm_set(u->fbm, (uint64_t) sector_num); 
                ++offset;                 
            }

            //if the file corresponding to the inode is a big one, we also have to set
            //the indirect sectors. (note that if an error such as ERR_FILE_TOO_LARGE occured 
            //the offset's value will still be 0 so we won't set any indirect sector)
            if(inode_getsize(&inode) > SMALL_FILE_MAX_SIZE) {
                for(size_t s = 0; s <= (size_t) ((offset -1) / ADDRESSES_PER_SECTOR); ++s){
                    bm_set(u->fbm, (uint64_t) inode.i_addr[s]); 
                }  
            }

        }
    }
    return ERR_NONE;
}


int umountv6(struct unix_filesystem *u)
{
    // Checking that the argument isn't NULL
    M_REQUIRE_NON_NULL(u);

    //freeing the memory of ibm and fbm
    free_bmblock(&(u->ibm));
    free_bmblock(&(u->fbm)); 

    // Closing the file
    const int close_check = fclose(u->f);

    // Checking that the close was successful
    if(close_check != ERR_NONE){
        return ERR_IO;
    }
    
    return ERR_NONE;
}

//helper function to free the memory of bmblock arrays
void free_bmblock(struct bmblock_array **xbm){
    if(*xbm != NULL){
        free(*xbm); 
        *xbm = NULL; 
    }
}


