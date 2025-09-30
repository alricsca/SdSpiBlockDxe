#ifndef __SD_CARD_COMMON_H__
#define __SD_CARD_COMMON_H__

// SD Command definitions
#define SD_CMD0_GO_IDLE_STATE           0
#define SD_CMD2_ALL_SEND_CID            2
#define SD_CMD3_SEND_RELATIVE_ADDR      3
#define SD_CMD7_SELECT_DESELECT_CARD    7
#define SD_CMD8_SEND_IF_COND            8
#define SD_CMD9_SEND_CSD                9
#define SD_CMD12_STOP_TRANSMISSION      12
#define SD_CMD13_SEND_STATUS            13
#define SD_CMD16_SET_BLOCKLEN           16
#define SD_CMD17_READ_SINGLE_BLOCK      17
#define SD_CMD18_READ_MULTIPLE_BLOCK    18
#define SD_CMD24_WRITE_BLOCK            24
#define SD_CMD25_WRITE_MULTIPLE_BLOCK   25
#define SD_ACMD41_SD_SEND_OP_COND       41
#define SD_CMD55_APP_CMD                55
#define SD_CMD58_READ_OCR               58
#define SD_ACMD6_SET_BUS_WIDTH          6

// R1 Response Bits
#define R1_IDLE_STATE               (1 << 0)
#define R1_ERASE_RESET              (1 << 1)
#define R1_ILLEGAL_COMMAND          (1 << 2)
#define R1_COM_CRC_ERROR            (1 << 3)
#define R1_ERASE_SEQUENCE_ERROR     (1 << 4)
#define R1_ADDRESS_ERROR            (1 << 5)
#define R1_PARAMETER_ERROR          (1 << 6)

// OCR Register Bits
#define OCR_POWERUP_BIT             (1U << 31)
#define OCR_CCS_BIT                 (1U << 30) // Card Capacity Status bit

#define SD_BLOCK_SIZE               512

#endif // __SD_CARD_COMMON_H__
