#include <string.h> //for memset
#include <stdlib.h> //for calloc
#include "unixv6fs.h"
#include "mount.h"
#include "filev6.h"
#include "error.h"
#include "inode.h"
#include "sector.h"
#include "bmblock.h"
#include "util.h"

#define OFFSET_INIT 0
#define END_OF_FILE 0

int filev6_writesector(struct filev6 *fv6, const void * buf, size_t len); 


// open the file corresponding to a given inode set offset to zero
int filev6_open(const struct unix_filesystem *u, uint16_t inr, struct filev6 *fv6){

    // NON-NULL requirements
    M_REQUIRE_NON_NULL(u); 
    M_REQUIRE_NON_NULL(fv6); 

    // creating a new inode which will be the inode of the file we want to open and
    // reading the content of that inode with inode_read while checking that no errors occur
    struct inode fv6_inode; 
    const int error = inode_read(u, inr , &fv6_inode); 
    if(error != ERR_NONE) return error ; 

    *fv6 = (struct filev6) {.u = (struct unix_filesystem *) u, .i_number = inr,
                             .i_node = fv6_inode, .offset = OFFSET_INIT}; 

    return ERR_NONE; 
}

int filev6_readblock(struct filev6 *fv6, void *buf){

    // NON NULL pointers requirements
    M_REQUIRE_NON_NULL(buf); 
    M_REQUIRE_NON_NULL(fv6);  

    const uint32_t FILEV6_MAX_INODE = INODES_PER_SECTOR * fv6->u->s.s_isize;

    //checking that the inode which we want to read is in range
    if (fv6->i_number < ROOT_INUMBER || fv6->i_number >= FILEV6_MAX_INODE) {
        return ERR_INODE_OUT_OF_RANGE ; 
    }

    // checking that the inode which we want to read is allocated
    if (!(fv6 -> i_node.i_mode & IALLOC)){
        return ERR_UNALLOCATED_INODE ; 
    } 

    // checking if the end of the file has been reached 
    const int32_t inode_size = inode_getsize(&(fv6->i_node)); 
    if(inode_size == fv6->offset) return END_OF_FILE ; 

    // getting the number of the sector to read and checking that no errors occur
    const int sector_num = inode_findsector(fv6->u, &(fv6->i_node), fv6->offset/ SECTOR_SIZE);
    // checking for errors
    if(sector_num < ERR_NONE) return sector_num ; 

    // reading the sector and checking if an error occured
    const int error = sector_read(fv6->u->f, (uint32_t) sector_num, buf); 
    if(error != ERR_NONE) return error; 

    // Computing the number of bytes read
    const int bytes_left_to_read = inode_size - fv6->offset; 
    const int bytes_read = MIN(SECTOR_SIZE, bytes_left_to_read); 

    // updating the offset
    fv6->offset += bytes_read; 
    return bytes_read; 
    
}

int filev6_lseek(struct filev6 *fv6, int32_t offset){

    // NON NULL pointers requirements 
    M_REQUIRE_NON_NULL(fv6); 

    // checking that the offset is a multiple of SECTOR_SIZE
    const int32_t inode_size = inode_getsize(&(fv6->i_node)); 
    if(offset % SECTOR_SIZE != 0 && offset != inode_size){
        return ERR_BAD_PARAMETER; 
    }
       
    // checking that the offset is in range and updating the offset
    if(offset >= 0 && offset <= inode_size){
        fv6->offset = offset; 
    }else{
        return ERR_OFFSET_OUT_OF_RANGE; 
    }

    return ERR_NONE; 
    
}

int filev6_create(struct unix_filesystem *u, uint16_t mode, struct filev6 *fv6){

    //NON NULL pointers requirements 
    M_REQUIRE_NON_NULL(u); 
    M_REQUIRE_NON_NULL(fv6); 

    //allocating an inode and getting an inode index (if the ibm bitmap isn't full)
    int err = inode_alloc(u); 
    if(err < ERR_NONE) return err; 

    //the return value of inode_alloc can now safely be considered as an inode number
    uint16_t inr = (uint16_t) err; 

    //initialize the inode we want to write with mode and 0s elsewhere
    struct inode i; 
    memset(&i, 0, sizeof(i)); 
    i.i_mode = mode | IALLOC; 

    //write this new inode to the disk while checking for errors
    err = inode_write(u, inr, &i);
    if(err != ERR_NONE) return err; 

    //updating the filev6 and returning with no errors
    *fv6 = (struct filev6) {.u = (struct unix_filesystem *) u, .i_number = inr, 
                                .i_node = i, .offset = OFFSET_INIT}; 
    return ERR_NONE; 
}

int filev6_writebytes(struct filev6 *fv6, const void *buf, size_t len){

    //making the non-NULL requirements 
    M_REQUIRE_NON_NULL(fv6); 
    M_REQUIRE_NON_NULL(buf); 
    int err = ERR_NONE; 

    //initializing pointer that points to the first byte we haven't written yet
    //initializing a variable representing how many bytes we still have to write
    const uint8_t * start_pointer = (const uint8_t *) buf; 
    size_t not_treated = len; 

    //write all bytes sector by sector
    while(not_treated > 0){
        //compute the numbers of bytes to write at once min(not_treated, sector_size)
        size_t to_treat = (not_treated >= SECTOR_SIZE) ? SECTOR_SIZE : not_treated; 

        //write to_treat bytes of start_pointer in a new sector and check for errors
        int treated = filev6_writesector(fv6, start_pointer, to_treat); 
        if(treated < ERR_NONE) return treated; 

        //update the size of the inode with this new written part
        err = inode_setsize(&(fv6->i_node), inode_getsize(&(fv6->i_node)) + treated);
        if(err != ERR_NONE) return err; 

        //update our pointer and bytes counter
        not_treated -= (size_t) treated;    
        start_pointer += (size_t) treated; 
    }

    //updating the inode in the disk 
    err = inode_write(fv6->u, fv6->i_number, &(fv6->i_node)); 
    return err;    
}

int filev6_writesector(struct filev6 *fv6, const void * buf, size_t len){

    //checking for Null pointers and initializing the error
    M_REQUIRE_NON_NULL(fv6); 
    M_REQUIRE_NON_NULL(buf); 
    int err = ERR_NONE; 

    //getting the inode size, and checking that we are given a small file
    int32_t inode_size = inode_getsize(&(fv6->i_node)); 
    if(inode_size > SMALL_FILE_MAX_SIZE) return ERR_FILE_TOO_LARGE; 

    //computing the address of the sector in which we will
    // write (might be an empty or partially written sector)
    size_t addr = (size_t) inode_size / SECTOR_SIZE; 

    //checking if the size of the file is a multiple of SECTOR_SIZE
    size_t written_part = inode_size % SECTOR_SIZE; 
    if(written_part != 0){  
        //here we have to complete a partially written sector

        //getting the sector_number fromm the address and reading it
        uint32_t sector_num = fv6->i_node.i_addr[addr]; 
        uint8_t sector [SECTOR_SIZE]; 
        err = sector_read(fv6->u->f, sector_num, sector); 

        //computing the numbers of bytes to write 
        size_t to_write = (len < SECTOR_SIZE - written_part) ? 
                                        len : SECTOR_SIZE - written_part; 

        //fill the remaining part of the sector and write it back                                
        const uint8_t * check = memcpy(sector + written_part, buf, to_write); 
        if(check == NULL) return ERR_IO; 
        err = sector_write(fv6->u->f, sector_num, sector); 
        if(err != ERR_NONE) return err; 
        
        //returning the number of written bytes
        return (int) to_write; 

    }else{
        //here the size of the file is a multiple of SECTOR_SIZE 

        //getting a new available sector and set it
        int sector_num = bm_find_next(fv6->u->fbm); 
        if(sector_num < 0) return ERR_BITMAP_FULL; 
        bm_set(fv6->u->fbm, (uint64_t) sector_num); 
        
        //creating a buffer of sector size in case buf is smaller than that at that point
        uint8_t buf_512 [SECTOR_SIZE]; 
        memset(buf_512,  0, SECTOR_SIZE); 
        uint8_t * check = memcpy(buf_512, buf, len); 
        if(check == NULL) return ERR_IO;

        //writing a new sector on the disk and checking for errors
        err = sector_write(fv6->u->f, (uint32_t) sector_num, buf_512); 
        if(err != ERR_NONE) return err; 
        fv6->i_node.i_addr[addr] = (uint16_t) sector_num; 

        //compute the number of written bytes
        int written = (int) (len < SECTOR_SIZE) ? (int) len : SECTOR_SIZE; 

        //return the number of written bytes
        return written; 
    }

}
