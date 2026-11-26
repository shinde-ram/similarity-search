#include <iostream>
#include <string>
#include <filesystem>
#include <cstdio>
#include <unistd.h>    // ftruncate
#include <sys/types.h> // off_t

#include <unicode/unistr.h>
#include <unicode/brkiter.h>
#include <unicode/errorcode.h>
#include <unicode/ubrk.h>

#include "../libraries/lib.h"

using namespace std;
using namespace icu;

int documentNumber = 1;

// After peprocssing all document this will remove the temp last 8 byte from each file
void finalizeInvertedIndex(const string &dirName)
{
    for (const auto &entry : filesystem::directory_iterator(dirName))
    {
        if (!entry.is_regular_file())
            continue;

        FILE *file = fopen(entry.path().c_str(), "r+b");

        if (file == nullptr)
        {
            cout << entry.path() << endl;
            perror("fopen");
            continue;
        }

        fseek(file, 0, SEEK_END);
        long fileSize = ftell(file);

        if (fileSize < 21)
        {
            cout << "Invalid index file: " << entry.path() << endl;
            fclose(file);
            continue;
        }

        fseek(file, -12, SEEK_END);

        uint32_t lastDocumentID;
        uint32_t lastCount;
        uint32_t totalBytes;

        if (fread(&lastDocumentID, sizeof(uint32_t), 1, file) != 1 || fread(&lastCount, sizeof(uint32_t), 1, file) != 1 || fread(&totalBytes, sizeof(uint32_t), 1, file) != 1)
        {
            cout << "Failed to read temporary header: " << entry.path() << endl;
            fclose(file);
            continue;
        }

        long temporaryHeaderPosition = fileSize - 12;
        long permanentCountPosition = temporaryHeaderPosition - totalBytes - sizeof(uint32_t);

        if (permanentCountPosition < 4)
        {
            cout << "Invalid permanent count position: " << entry.path() << endl;
            fclose(file);
            continue;
        }

        fseek(file, permanentCountPosition, SEEK_SET);
        if (fwrite(&lastCount, sizeof(uint32_t), 1, file) != 1)
        {
            cout << "Failed to update permanent count: " << entry.path() << endl;
            fclose(file);
            continue;
        }

        fflush(file);
        int fd = fileno(file);
        if (ftruncate(fd, temporaryHeaderPosition) != 0)
        {
            perror("ftruncate");
            fclose(file);
            continue;
        }
        fclose(file);
    }
}

// Print given inverted index file in a understandable struture.
void printInvertedIndex(const string &path)
{
    FILE *file = fopen(path.c_str(), "rb");
    if (file == nullptr)
    {
        cout << path << endl;
        perror("fopen");
        return;
    }

    fseek(file, 0, SEEK_END);
    long fileSize = ftell(file);
    if (fileSize < 12)
    {
        cout << "Invalid index file\n";
        fclose(file);
        return;
    }

    fseek(file, 0, SEEK_SET);
    long position = 0;
    while (position < fileSize)
    {
        uint32_t documentID;
        uint32_t count;

        if (fread(&documentID, sizeof(uint32_t), 1, file) != 1)
            break;

        if (fread(&count, sizeof(uint32_t), 1, file) != 1)
            break;

        cout << "\nDocument ID : " << documentID << endl;
        cout << "Occurrences : " << count << endl;
        cout << "Offsets     : ";

        for (uint32_t i = 0; i < count; i++)
        {
            uint64_t offset = readOffset(file);
            if (offset == UINT64_MAX)
            {
                cout << "\nInvalid index file\n";
                fclose(file);
                return;
            }
            cout << offset;
            if (i + 1 < count)
                cout << ", ";
        }
        cout << "\n";
        position = ftell(file);
    }
    fclose(file);
}

// Returns number of bytes required to store given offset value.
uint8_t getRequiredBytes(uint64_t offset)
{
    if (offset <= 0x1FULL)              // 5 bits
        return 1;

    if (offset <= 0x1FFFULL)            // 13 bits
        return 2;

    if (offset <= 0x1FFFFFULL)          // 21 bits
        return 3;

    if (offset <= 0x1FFFFFFFULL)        // 29 bits
        return 4;

    if (offset <= 0x1FFFFFFFFFULL)      // 37 bits
        return 5;

    if (offset <= 0x1FFFFFFFFFFFULL)    // 45 bits
        return 6;

    if (offset <= 0x1FFFFFFFFFFFFFULL)  // 53 bits
        return 7;

    if (offset <= 0x1FFFFFFFFFFFFFFFULL) // 61 bits
        return 8;

    return 0;
}

// Write offset in varible bytes.
uint8_t writeOffset(FILE *file, uint64_t offset)
{
    uint8_t byteReq = getRequiredBytes(offset);

    if (byteReq == 0)
        return 0;

    uint8_t firstByte =
        ((byteReq - 1) << 5) |
        (offset & 0x1F);

    fwrite(&firstByte, 1, 1, file);

    offset >>= 5;

    for (uint8_t i = 1; i < byteReq; i++)
    {
        uint8_t byte = offset & 0xFF;
        fwrite(&byte, 1, 1, file);

        offset >>= 8;
    }

    return byteReq;
}

// Add word entry in the invertedIndexed file.
void makeEntry(const string &word, const string &invertedIndexDir, uint32_t documentID, uint64_t offset)
{
    string path = invertedIndexDir + "/" + word + ".txt";
    FILE *file = fopen(path.c_str(), "r+b");

    if (file == nullptr)
    {
        file = fopen(path.c_str(), "w+b");
        if (file == nullptr)
        {
            perror("fopen");
            return;
        }

        uint32_t count = 1;
        fwrite(&documentID, sizeof(uint32_t), 1, file);
        fwrite(&count, sizeof(uint32_t), 1, file);

        uint8_t byteReq = writeOffset(file, offset);
        uint32_t totalBytes = byteReq;

        fwrite(&documentID, sizeof(uint32_t), 1, file);
        fwrite(&count, sizeof(uint32_t), 1, file);
        fwrite(&totalBytes, sizeof(uint32_t), 1, file);

        fclose(file);
        return;
    }
    fseek(file, -12, SEEK_END);

    uint32_t lastDocumentID;
    uint32_t count;
    uint32_t totalBytes;

    fread(&lastDocumentID, sizeof(uint32_t), 1, file);
    fread(&count, sizeof(uint32_t), 1, file);
    fread(&totalBytes, sizeof(uint32_t), 1, file);

    if (lastDocumentID == documentID)
    {
        fseek(file, -12, SEEK_END);
        uint8_t byteReq = writeOffset(file, offset);
        if (byteReq == 0)
        {
            fclose(file);
            return;
        }

        count++;
        totalBytes += byteReq;

        fwrite(&documentID, sizeof(uint32_t), 1, file);
        fwrite(&count, sizeof(uint32_t), 1, file);
        fwrite(&totalBytes, sizeof(uint32_t), 1, file);
    }
    else
    {
        // Position of old temporary header
        fseek(file, -12, SEEK_END);
        long temporaryHeaderPosition = ftell(file);

        // Find permanent count of previous document
        long permanentCountPosition = temporaryHeaderPosition - totalBytes - sizeof(uint32_t);

        // Finalize previous document count
        fseek(file, permanentCountPosition, SEEK_SET);

        if (fwrite(&count, sizeof(uint32_t), 1, file) != 1)
        {
            cerr << "Failed to update previous document count\n";
            fclose(file);
            return;
        }

        // Go to old temporary header position
        fseek(file, temporaryHeaderPosition, SEEK_SET);

        uint32_t newCount = 1;

        // New permanent header
        fwrite(&documentID, sizeof(uint32_t), 1, file);
        long newCountPosition = ftell(file);

        fwrite(&newCount, sizeof(uint32_t), 1, file);

        // First offset
        uint8_t byteReq = writeOffset(file, offset);

        if (byteReq == 0)
        {
            fclose(file);
            return;
        }

        uint32_t newTotalBytes = byteReq;

        long newRecordEnd = temporaryHeaderPosition + sizeof(uint32_t) + sizeof(uint32_t) + byteReq;

        fflush(file);
        int fd = fileno(file);

        if (ftruncate(fd, newRecordEnd) != 0)
        {
            perror("ftruncate");
            fclose(file);
            return;
        }

        // Go to end after truncation
        fseek(file, 0, SEEK_END);

        // New temporary header
        fwrite(&documentID, sizeof(uint32_t), 1, file);
        fwrite(&newCount, sizeof(uint32_t), 1, file);
        fwrite(&newTotalBytes, sizeof(uint32_t), 1, file);
    }
    fclose(file);
}

// Add corpus document name and assign a index to it.
int createDocumentIdx(string documentIdxFile, string fileName)
{
    FILE *indexFile = fopen(documentIdxFile.c_str(), "ab");
    if (indexFile == NULL)
    {
        cerr << "File Not open" << endl;
        exit(0);
    }

    fwrite(&documentNumber, sizeof(int), 1, indexFile);
    uint8_t size = static_cast<uint8_t>(fileName.size());
    fwrite(&size, sizeof(uint8_t), 1, indexFile);
    fwrite(fileName.c_str(), sizeof(char), size, indexFile);
    fclose(indexFile);
    cout << "Index added " << fileName << " - " << documentNumber << endl;
    documentNumber++;
    return documentNumber - 1;
}

// Scan whole input directory and create files for each unique words.
void createInvertedIndex(string dirName, string invertedIndexDir, string documentIdxFile)
{
    UErrorCode status = U_ZERO_ERROR;
    BreakIterator *iterator = BreakIterator::createWordInstance(Locale::getEnglish(), status);

    if (U_FAILURE(status))
    {
        cerr << "Failed to create BreakIterator\n";
        return;
    }

    for (const auto &entry : filesystem::directory_iterator(dirName))
    {
        if (!entry.is_regular_file())
            continue;

        cout << "\nFile name is " << entry.path().filename() << endl;
        int docId = createDocumentIdx(documentIdxFile, entry.path().filename().string());

        FILE *file = fopen(entry.path().c_str(), "r");
        if (file == nullptr)
        {
            cerr << "Could not open file\n";
            continue;
        }

        char *line = nullptr;
        size_t len = 0;
        while (true)
        {
            long lineOffset = ftell(file);
            if (getline(&line, &len, file) == -1)
                break;

            // Remove newline if present
            string str(line);
            if (!str.empty() && str.back() == '\n')
                str.pop_back();

            // UTF-8 → ICU UnicodeString
            UnicodeString text = UnicodeString::fromUTF8(str);
            iterator->setText(text);

            int32_t start = iterator->first();
            while (start != BreakIterator::DONE)
            {
                int32_t end = iterator->next();
                if (end == BreakIterator::DONE)
                    break;

                int32_t ruleStatus = iterator->getRuleStatus();
                if (ruleStatus != UBRK_WORD_NONE)
                {
                    UnicodeString word = text.tempSubStringBetween(start, end);

                    string utf8Word;
                    word.toUTF8String(utf8Word);

                    UnicodeString beforeWord = text.tempSubStringBetween(0, start);
                    string beforeWordUtf8;
                    beforeWord.toUTF8String(beforeWordUtf8);

                    uint64_t realOffset = static_cast<uint64_t>(lineOffset) + static_cast<uint64_t>(beforeWordUtf8.size());
                    makeEntry(utf8Word, invertedIndexDir, docId, realOffset);
                    // cout << utf8Word << " - " << realOffset << endl;
                }
                start = end;
            }
        }
        free(line);
        fclose(file);
    }
    finalizeInvertedIndex(invertedIndexDir);
    delete iterator;
}

// It gives me the original document name with searching provided id
string getDocNameById(string documentIdxListPath, uint32_t id)
{
    FILE *file = fopen(documentIdxListPath.c_str(), "rb");
    if (file == nullptr)
    {
        perror("documentIdxList");
        return "";
    }

    uint32_t documentID;
    uint8_t nameSize;
    while (fread(&documentID, sizeof(uint32_t), 1, file) == 1)
    {
        if (fread(&nameSize, sizeof(uint8_t), 1, file) != 1)
            break;

        // Read name
        char name[256];
        if (nameSize >= sizeof(name))
        {
            cout << "Invalid document name size\n";
            fclose(file);
            return "";
        }

        if (fread(name, sizeof(char), nameSize, file) != nameSize)
            break;
        name[nameSize] = '\0';
        // Check document ID
        if (documentID == id)
        {
            fclose(file);
            return string(name);
        }
    }
    fclose(file);
    // Document ID not found
    return "";
}

int main()
{
    string dirName = "../data";
    string invertedIndexDir = "./invertedIndex";
    string documentIdxFile = "./preprocess/documentIdxList.txt";

    remove(documentIdxFile.c_str());
    for (const auto &entry : filesystem::directory_iterator(invertedIndexDir))
        filesystem::remove_all(entry.path());

    createInvertedIndex(dirName, invertedIndexDir, documentIdxFile);
    // printInvertedIndex("./invertedIndex/ram.txt");

    // cout << "name is : " << getDocNameById(documentIdxFile, 2) << endl;
    return 0;
}