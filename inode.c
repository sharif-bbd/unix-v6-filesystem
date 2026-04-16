/**
 * @file inode.c
 * @brief represents the inode and has methods to read them 
 *
 * @date 20233
 */
#include <inttypes.h>
#include <string.h> // memset
#include "error.h"
#include "unixv6fs.h"
#include "mount.h"
#include "sector.h"
#include "inode.h"


#define TWO_BYTES 16


//reads the content of one particular inode and prints it
int inode_read(const struct unix_filesystem *u, uint16_t inr, struct inode *inode){

    //assert that the pointers aren't null
    M_REQUIRE_NON_NULL(u);
    M_REQUIRE_NON_NULL(inode) ;

    //checking that inr isn't out of range
    if (inr < ROOT_INUMBER || inr >= MAX_INODE) {
        return ERR_INODE_OUT_OF_RANGE ; 
    }

    //calculating the corresponding sector number
    struct inode sector[INODES_PER_SECTOR]; 
    const uint32_t sector_num = u->s.s_inode_start + inr / INODES_PER_SECTOR ; 

    //reading from the sector and checking that there are no  errors
    int error = sector_read(u->f, sector_num, sector); 
    if(error != ERR_NONE) return error; 

    //NOW WE SHOULD HAVE THE SECTOR WE WANT 

    //initialize the inode and taking it from the sector (seen as an array of inode)
    memset(inode, 0, sizeof(*inode)) ; 
    *inode = sector[inr % INODES_PER_SECTOR] ; 

    //checking that the inode read is allocated
    if (!(inode -> i_mode & IALLOC)){
        return ERR_UNALLOCATED_INODE ; 
    }

    return ERR_NONE ;

}

//prints all the inodes of a given filesystem 
int inode_scan_print(const struct unix_filesystem *u){

    //assert that the pointers aren't null and initialize the error
    M_REQUIRE_NON_NULL(u);
    int error = ERR_NONE ; 
    
    uint16_t i = ROOT_INUMBER ; 
    //count the number of allocated inodes to index them 
    uint16_t count = 0; 

    //While there are no errors (ERR_UNALLOCATED_INODE is accepted) and we are in the range
    //browse through the inodes
    while(error == ERR_NONE && i < MAX_INODE) {
    	//read a new inode
        struct inode inode; 
        const int error_read = inode_read(u, i, &inode); 
	
	//if there are no errors, print the inode and augment the inode counter
        if(error_read == ERR_NONE){
            ++ count; 
            pps_printf("inode %" PRIu16 " (%3s) len %" PRIu32 "\n", count, 
            		inode.i_mode & IFDIR ? SHORT_DIR_NAME : SHORT_FIL_NAME, 
            		inode_getsize(&inode)); 
	
	//else if the error isn't ERR_UNALLOCATED_INODE (which is accepted) return  the error
        }else if (error_read != ERR_UNALLOCATED_INODE){
            error = error_read ; 
        }
        ++ i; 
    }
       
    return error;
}

//identify the sector that corresponds to a given portion of a file
int inode_findsector(const struct unix_filesystem *u, const struct inode *i, 
                    int32_t file_sec_off)
{
    //assert that the pointers aren't null 
    M_REQUIRE_NON_NULL(u);
    M_REQUIRE_NON_NULL(i); 

    //checking that the inode i is allocated
    if (!(i -> i_mode & IALLOC)){
        return ERR_UNALLOCATED_INODE ; 
    }

    //checking that the file has valid size
    const int32_t file_size = inode_getsize(i); 
    if(file_size > BIG_FILE_MAX_SIZE){
        return ERR_FILE_TOO_LARGE ; 
    }

    //calculating the number of sector which the file needs with respect to 
    //its size and checking that file_sec_off is in the range [0, max_num_sector[
    const int32_t max_num_sector = (file_size + SECTOR_SIZE -1) / SECTOR_SIZE; 
    if(file_sec_off < 0 || file_sec_off >= max_num_sector){
        return ERR_OFFSET_OUT_OF_RANGE ; 
    }

    //simple case if the file is small
    if(file_size <= SMALL_FILE_MAX_SIZE) {
        return i->i_addr[file_sec_off]; 
    }

    //case where the file is big
    //calculate the index of the indirect sector and the index in the second sector
    const uint32_t indirect_sector_index = (uint32_t) file_sec_off / ADDRESSES_PER_SECTOR ; 
    const uint32_t deep_sector_num = i->i_addr[indirect_sector_index] ; 
    const uint32_t index_deep_sector = file_sec_off % ADDRESSES_PER_SECTOR ; 

    //reading the indirect sector and returning the part we're interested in and returning
    //potential errors
    uint16_t deep_sector [SECTOR_SIZE / sizeof(uint16_t)]; 
    const int error = sector_read(u->f, deep_sector_num, &deep_sector); 
    if(error != ERR_NONE) return error ; 

    //returning the value of deep_sector we're intersted in
    return deep_sector[index_deep_sector]; 

}

//write the content of an inode to disk
int inode_write(struct unix_filesystem *u, uint16_t inr, const struct inode *inode){

    //assert that the pointers aren't null
    M_REQUIRE_NON_NULL(u);
    M_REQUIRE_NON_NULL(inode) ;

    //checking that inr isn't out of range
    if (inr < ROOT_INUMBER || inr >= MAX_INODE) {
        return ERR_INODE_OUT_OF_RANGE ; 
    }

    //calculating the corresponding sector number
    struct inode sector[INODES_PER_SECTOR]; 
    const uint32_t sector_num = u->s.s_inode_start + inr / INODES_PER_SECTOR ; 

    //reading from the sector and checking that there are no  errors
    int error = sector_read(u->f, sector_num, sector); 
    if(error != ERR_NONE) return error; 
    
    //NOW WE SHOULD HAVE THE SECTOR WE WANT 

    //we update the sector with the inode value and write the updated sector on the disk
    sector[inr % INODES_PER_SECTOR] = *inode; 
    error = sector_write(u->f, sector_num, sector); 
    if(error != ERR_NONE) return error; 

    return ERR_NONE; 
}

//alloc a new inode (returns its inr if possible)
int inode_alloc(struct unix_filesystem *u){

    //assert that the pointer isn't null
    M_REQUIRE_NON_NULL(u); 

    //getting the new inode number available (and checking an available number exists)
    int inr = bm_find_next(u->ibm); 
    if (inr < 0) return ERR_BITMAP_FULL; 

    //we set the inode number in ibm and return itt
    bm_set(u->ibm, (uint64_t) inr); 
    return inr; 
}



int inode_setsize(struct inode *inode, int new_size){

    // Check that the inode parameter isn't null
    M_REQUIRE_NON_NULL(inode);

    //Check that the new size isn't negative
    if(new_size < 0) return ERR_BAD_PARAMETER;

    //shift the new size by 16 bits to the right to get the MSB of the size
    uint8_t new_size0 = (uint8_t) (((uint32_t) new_size) >> TWO_BYTES);

    // Cast the new size from 32 bits to 16 bits to keep the LSB of the size
    uint16_t new_size1 = (uint16_t) ((uint32_t) new_size);
    
    // Assign the LSB and MSB in the inode structure
    inode -> i_size0 = new_size0;
    inode -> i_size1 = new_size1;
    return ERR_NONE;
}