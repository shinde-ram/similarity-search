#include<iostream>
#include<inttypes.h>

#include "lib.h"
using namespace std;

uint64_t readOffset(FILE *file)
{
    uint8_t firstByte;

    if (fread(&firstByte, 1, 1, file) != 1)
        return UINT64_MAX;

    // Extract 3-bit length code
    uint8_t byteReq = (firstByte >> 5) + 1;

    // Extract first 5 bits of offset
    uint64_t offset = firstByte & 0x1F;

    // Read remaining bytes
    for (uint8_t i = 1; i < byteReq; i++)
    {
        uint8_t byte;

        if (fread(&byte, 1, 1, file) != 1)
            return UINT64_MAX;

        offset |= (static_cast<uint64_t>(byte) << (5 + (i - 1) * 8));
    }

    return offset;
}