/**
 *  This program takes in a 722 byte binary file corresponding to a Dolby SR*D film block, then
 *  performs reed-solomon error correction and deinterleaving and outputs a 512 byte binary
 *  file corresponding to the "printmaster frame" for that film block.
 *
 *  This will need to be optimized for performance before incorporating into an actual SRD decoder
 */

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <correct.h>

#include "srd_block_offsets.h"

uint8_t film_block[722];
uint8_t printmaster_block[512];

void load_film_block(uint8_t *film_block, FILE *fptr) {
    fread(film_block, 722, sizeof(uint8_t), fptr);
    return;
}

void get_outer_block(uint8_t *film_block, int block_num, uint8_t *encoded_block) {
    int byte_num;
    for (int i = 0; i < 87; i++) {
        byte_num = outer_code_offsets[(block_num * 87) + i];
        if (byte_num == 0) {
            encoded_block[i] = 0x00;
        } else {
            encoded_block[i] = film_block[byte_num - 1];
        }
    }
    return;
}

void write_outer_block(uint8_t *film_block, int block_num, uint8_t *decoded_block) {
    int byte_num;
    for (int i = 0; i < 67; i++) {
        byte_num = outer_code_offsets[(block_num * 87) + i];
        if (byte_num != 0) {
            film_block[byte_num - 1] = decoded_block[i];
        }
    }
    return;
}

void get_inner_block(uint8_t *film_block, int block_num, uint8_t *encoded_block) {
    int byte_num;
    for (int i = 0; i < 177; i++) {
        byte_num = inner_code_offsets[(block_num * 177) + i];
        if (byte_num == 0) {
            encoded_block[i] = 0x00;
        } else {
            encoded_block[i] = film_block[byte_num - 1];
        }
    }
    return;
}

void write_inner_block(uint8_t *film_block, int block_num, uint8_t *decoded_block) {
    int byte_num;
    for (int i = 0; i < 157; i++) {
        byte_num = inner_code_offsets[(block_num * 177) + i];
        if (byte_num != 0) {
            film_block[byte_num - 1] = decoded_block[i];
        }
    }
    return;
}

void write_printmaster_block(uint8_t *film_block, uint8_t *printmaster_block) {
    //Write static sync word - this does not come from the film
    printmaster_block[0] = 0x37;
    printmaster_block[1] = 0x2B;
    printmaster_block[2] = 0x38;
    printmaster_block[3] = 0x69;

    //De-interleave the film block data into the printmaster format
    int byte_num_upper;
    int byte_num_lower;
    for (int i = 0; i < 254; i++) {
        byte_num_upper = (deinterleave_offsets[i] & 0xFFC000) >> 14;
        byte_num_lower = deinterleave_offsets[i] & 0x0003FF;
        printmaster_block[(i * 2) + 4] = film_block[byte_num_lower - 1];
        printmaster_block[(i * 2) + 5] = film_block[byte_num_upper - 1]; 
    }
    return;
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        printf("No input file specified\n");
        return -1;
    }
    //Parse input filename
    char *filename = argv[1];

    //Attempt to open input file
    FILE *fptr = fopen(filename, "rb");
    if (fptr == NULL) {
        fprintf(stderr, "Cannot open file\n");
        exit(-1);
    }

    //Load film block values from file
    load_film_block(film_block, fptr);

    //Set up reed-solomon decoder
    correct_reed_solomon *rs = correct_reed_solomon_create(correct_rs_primitive_polynomial_8_7_2_1_0, 120, 1, 20);

    if (!rs) {
        fprintf(stderr, "Failed to create RS decoder\n");
        return 1;
    }

    //Outer code decoding
    ssize_t result;
    uint8_t encoded_outer[87];
    uint8_t decoded_outer[67];
    for(int block_num_outer = 0; block_num_outer < 8; block_num_outer++) {
        get_outer_block(film_block, block_num_outer, encoded_outer);
        result = correct_reed_solomon_decode(rs, encoded_outer, 87, decoded_outer);
        if (result < 0) {
            printf("Uncorrectable Block\n");
        } else {
            write_outer_block(film_block, block_num_outer, decoded_outer);
        }
    }

    //Inner code decoding
    uint8_t encoded_inner[177];
    uint8_t decoded_inner[157];
    for(int block_num_inner = 0; block_num_inner < 3; block_num_inner++) {
        get_inner_block(film_block, block_num_inner, encoded_inner);
        result = correct_reed_solomon_decode(rs, encoded_inner, 177, decoded_inner);
        if (result < 0) {
            printf("Uncorrectable Block\n");
        } else {
            write_inner_block(film_block, block_num_inner, decoded_inner);
        }
    }

    //Deinterleave data into printmaster format
    write_printmaster_block(film_block, printmaster_block);
    
    //Attempt to open output file
    FILE *fout = fopen("output.bin", "wb");
    if (fout == NULL) {
        fprintf(stderr, "Cannot open file\n");
        exit(-1);
    }
    fwrite(printmaster_block, 512, sizeof(uint8_t), fout);

    //Print error corrected printmaster block
    for (int i = 0; i < 512; i++) {
        if (i % 32 == 0) {
            printf("\n");
        }
        printf("%02X ", printmaster_block[i]);
    }
    printf("\n");

    correct_reed_solomon_destroy(rs);
    return 0;
}