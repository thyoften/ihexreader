#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>

char buffer[1000]; //enough for 255 bytes data records
//Header size before data, computed as number of chars 1 (:) + 2 (number of bytes) + 4 (address) + 2 (record type)= 9
#define HEADER_SIZE 9

typedef enum {
    E_NO_CHARACTERS
   ,E_MISSING_CHECKSUM
   ,E_MISSING_DATA
   ,E_INVALID_CHARACTER
   ,E_INVALID_RECORD_BEGIN
   ,E_INVALID_HEADER
   ,E_CANNOT_ALLOC_DATA
   ,E_UNKNOWN
   ,E_UNKNOWN_RT
   ,E_CHECKSUM
   ,RECORD_OK_DATA
   ,RECORD_OK_EOF
} ihex_error_t;

typedef enum {
    RT_DATA
   ,RT_EOF
} record_type_t;

typedef struct {
    uint8_t count;
    record_type_t record_type;
    uint16_t address;
    uint8_t checksum;
    uint8_t rec_checksum;
    uint8_t* data;
} record_t;

//TODO: improve this!
char    hex_data[16] = {'0','1','2','3','4','5','6','7','8','9','A','B','C','D','E','F'};
int8_t  dec_data[16] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};

uint8_t hex_to_dec(char a)
{
    for(int i = 0;i<16;i++)
    {
        if(hex_data[i] == toupper(a))
            return dec_data[i];
    }
    return 99;
}

uint8_t hex_to_dec2(char a, char b)
{
    int8_t h_nibble = hex_to_dec(a);
    int8_t l_nibble = hex_to_dec(b);
    return (uint8_t)((h_nibble << 4) | l_nibble);
}

uint16_t hex_to_dec4(char a, char b, char c, char d){
    return (uint16_t)(hex_to_dec2(a,b) << 8 | hex_to_dec2(c,d));
}

ihex_error_t process_record(record_t* new_record)
{
    if(strlen(buffer) <= 0)
    {
        return E_NO_CHARACTERS;
    }

    uint8_t num_bytes = 0, rec_checksum = 0;
    uint16_t address = 0;
    uint8_t record_type = 99;
    uint16_t calc_checksum = 0;

    if(buffer[0] != ':')
        return E_INVALID_RECORD_BEGIN;

    if(strlen(buffer) < HEADER_SIZE)
    {
        return E_INVALID_HEADER;
    }

    num_bytes   = hex_to_dec2(buffer[1], buffer[2]);
    address     = hex_to_dec4(buffer[3], buffer[4], buffer[5], buffer[6]);
    record_type = hex_to_dec2(buffer[7], buffer[8]);

    new_record->count       = num_bytes;
    new_record->address     = address;
    new_record->record_type = record_type;

    //Perform additional processing depending on record type
    //If we have a data record, read all the bytes and compute/check the checksum at the end
    //If we have a EOF record, terminate.
    if(record_type == RT_DATA){
        if(strlen(buffer) < HEADER_SIZE + num_bytes)
            return E_MISSING_DATA;

        new_record->data = (uint8_t*)calloc(num_bytes, sizeof(uint8_t));

        if(!new_record->data)
            return E_CANNOT_ALLOC_DATA;

        int data_index = 0;
        for(int i=HEADER_SIZE;i<HEADER_SIZE+(num_bytes*2);i+=2)
        {
            uint8_t data = hex_to_dec2(buffer[i], buffer[i+1]);
            new_record->data[data_index++] = data;
            calc_checksum += data;
        }

        int checksum_base = HEADER_SIZE +(num_bytes * 2);

        if(strlen(buffer) <= checksum_base)
            return E_MISSING_CHECKSUM;

        rec_checksum  = hex_to_dec2(buffer[checksum_base], buffer[checksum_base + 1]);
        calc_checksum += num_bytes + record_type + (uint8_t)(address & 0xFF) + (uint8_t)((address & 0xFF00) >> 8);
        calc_checksum = (uint8_t)((~calc_checksum + 1)) & 0xFF;

        new_record->checksum     = calc_checksum;
        new_record->rec_checksum = rec_checksum;

        if(rec_checksum != calc_checksum)
        {
            return E_CHECKSUM;
        }
    }

    if(record_type == RT_DATA)
        return RECORD_OK_DATA;
    else if(record_type == RT_EOF)
        return RECORD_OK_EOF;
    else
        return E_UNKNOWN_RT;
}

void print_error(ihex_error_t err)
{
    switch(err)
    {
        case E_NO_CHARACTERS:
            printf("No characters found in record. Record skipped.\n");
        break;
        case E_MISSING_CHECKSUM:
            printf("No checksum found at end of record.\n");
        break;
        case E_MISSING_DATA:
            printf("Missing data or number of bytes and actual data are not aligned.\n");
        break;
        case E_INVALID_RECORD_BEGIN:
            printf("Record does not begin with ':'.\n");
        break;
        case E_INVALID_CHARACTER:
            printf("Invalid non-hex data found in record.\n");
        break;
        case E_INVALID_HEADER:
            printf("Invalid header was found (number of bytes, address or record type not found)\n");
        break;
        case E_CHECKSUM:
            printf("Calculated checksum does not match with record checksum. Record therefore is not valid.\n");
        break;
        case E_CANNOT_ALLOC_DATA:
            printf("Cannot allocate data for record.");
        break;
        case E_UNKNOWN_RT:
            printf("Invalid or unsupported record type.\n");
        case E_UNKNOWN:
        default:
            printf("Unknown error.\n");
        break;
    }
}

void print_record(record_t rec, int padding_bytes)
{
    if(rec.record_type == RT_DATA)
    {
        printf("%04X: ", rec.address);
        for(int i=0;i<rec.count;i++)
        {
            printf("%02X ",rec.data[i]);
        }

        for(int i=0;i<padding_bytes;i++)
            printf("00 ");

        printf("\n");
    } else {
        printf("EOF record\n");
    }
}

//Insertion sort because yes
void sort_records(record_t* records, int n_records)
{
    //Do not sort the EOF record.
    for(int i=1;i<n_records-1;i++)
    {
        for(int j=i;j>0 && records[j-1].address > records[j].address;j--)
        {
            record_t temp = records[j];
            records[j] = records[j-1];
            records[j-1] = temp;
        }
    }
}

int get_padding_bytes(uint16_t next_addr, uint16_t cur_addr, uint8_t num_bytes)
{
    return (next_addr - cur_addr) > num_bytes ? (next_addr - cur_addr) - num_bytes : 0;
}

void write_as_binary(char* bin_file_name, record_t* records, int n_records)
{
    FILE *f_bin = fopen(bin_file_name, "wb");

    if(!f_bin)
    {
        printf("Cannot open file for binary output: %s\n", bin_file_name);
        return;
    }

    for(int i=0;i<n_records;i++)
    {
        int padding_bytes = 0;

        if(i != n_records - 1)
            padding_bytes = get_padding_bytes(records[i+1].address, records[i].address, records[i].count);
        else
            padding_bytes = 0;

        for(int j=0;j<records[i].count;j++)
        {
            fwrite(&records[i].data[j], sizeof(uint8_t), 1, f_bin);
        }

        for(int j=0;j<padding_bytes;j++)
            fwrite(&(int[]){0}, sizeof(uint8_t), 1, f_bin);
    }
    fclose(f_bin);
}

int main(int argc, char* argv[])
{
    if(argc <= 1)
    {
        printf("%s: no input file.\nUsage: %s [Intel 8-bit HEX file] [-p | -b [Output binary file]]\n", argv[0], argv[0]);
        return EXIT_FAILURE;
    }

    record_t* records;
    int num_records = 0;
    FILE* f_hex = fopen(argv[1], "r");

    if(!f_hex)
    {
        printf("Error occurred while trying to access file: %s\n", argv[1]);
        return EXIT_FAILURE;
    } else {
        //process file
        printf("Processing file: %s\n", argv[1]);
        //Read the number of ':' characters to get the number of records to allocate
        while(!feof(f_hex))
        {
            char c = fgetc(f_hex);
            if(c == ':')
                num_records++;

            //Check for invalid characters
            if(c != ':' && c != '\n' && c != EOF && !isxdigit(c)) {
                print_error(E_INVALID_CHARACTER);
                fclose(f_hex);
                return EXIT_FAILURE;
            }
        }
        //Rewind the file for the real processing
        fseek(f_hex, 0, SEEK_SET);
        printf("File has %d records.\n", num_records);

        records = (record_t*)calloc(num_records, sizeof(record_t));

        if(!records)
        {
            printf("Cannot allocate memory for records.\n");
            fclose(f_hex);
            return EXIT_FAILURE;
        }

        int cur_record = 0;

        while(fgets(buffer, 1000, f_hex))
        {
            if(buffer[0] == '\n')
                continue;

            record_t new_record = {0,99,0,0,0,NULL};
            ihex_error_t err = process_record(&new_record);

            records[cur_record] = new_record;
            cur_record++;

            if(err != RECORD_OK_DATA && err != RECORD_OK_EOF)
            {
                printf("Error: ");
                print_error(err);
                printf("Due to an error, only %d records out of %d are available.\n",cur_record - 1, num_records);
                printf("All the other records were not loaded.\n");
                num_records = cur_record - 1; //update actual valid records
                break;
            }

            if(err == RECORD_OK_EOF)
                break;
        }
        sort_records(records, num_records);
        printf("End of processing: reached end of file or EOF record.\n");
        //close file
        fclose(f_hex);
    }

    printf("\n");

    for(int i=2;i<argc;i++)
    {
        if(strcmp(argv[i], "-p") == 0)
        {
            int padding_bytes = 0;
            for(int i=0;i<num_records;i++)
            {
                if(i != num_records - 1)
                    padding_bytes = get_padding_bytes(records[i+1].address, records[i].address, records[i].count);
                else
                    padding_bytes = 0;

                print_record(records[i], padding_bytes);
            }
        } else if(strcmp(argv[i], "-b") == 0)
        {
            write_as_binary(argv[i+1], records, num_records);
            i++;
        } else {
            printf("Unknown option: %s\n", argv[i]);
        }
    }

    //Cleanup
    for(int i=0;i<num_records;i++)
    {
        free(records[i].data);
    }
    free(records);

    return EXIT_SUCCESS;
}
