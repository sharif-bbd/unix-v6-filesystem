/**
 * @file sector.c
 * @brief writes/reads data on the disk
 * 
 * @author 
 * @date 14-03-2023
*/

#include <stdint.h>
#include <stdio.h>
#include "unixv6fs.h"
#include "error.h"

// Reads the content from a given sector
int sector_read(FILE *f, uint32_t sector, void *data){

    // Checking if the arguments are Null
    M_REQUIRE_NON_NULL(f);
    M_REQUIRE_NON_NULL(data);

    // Setting the position in the file to be able to read the targetted sector
    const uint32_t position_sector = SECTOR_SIZE * sector;
    const int seek_check = fseek(f, position_sector , SEEK_SET );
    if(seek_check != ERR_NONE) return ERR_IO; 
    
    // Reading the whole sector 
    const size_t read_check = fread(data, sizeof(uint8_t), SECTOR_SIZE, f);
    
    // Checking that no error was raised during the reading of the sector
    if(read_check != SECTOR_SIZE) return ERR_IO;

    return ERR_NONE;
}

//write data to a specified sector
int sector_write(FILE *f, uint32_t sector, const void *data){

    // Checking if the arguments are NULL
    M_REQUIRE_NON_NULL(f);
    M_REQUIRE_NON_NULL(data);

    // Setting the position in the file to be able to read the targetted sector
    const uint32_t position_sector = SECTOR_SIZE * sector;
    const int seek_check = fseek(f, position_sector , SEEK_SET);
    if(seek_check != ERR_NONE) return ERR_IO; 

    // Writing the whole sector 
    const size_t write_check = fwrite(data, sizeof(uint8_t), SECTOR_SIZE, f);

    // Checking that no error was raised during the reading of the sector
    if(write_check != SECTOR_SIZE) return ERR_IO;
    
    return ERR_NONE;
}
