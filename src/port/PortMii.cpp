#include <port/PortEndian.h>
#include <port/PortMii.h>
#include <port/PortPath.h>

#include <RVLFaceLib/RFLi_Config.h>
#include <RVLFaceLib/RFLi_DataUtility.h>
#include <RVLFaceLib/RFLi_Database.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <cwctype>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// The folder "miis" of the player, and the Mii database of the game. The game
// finds its records by the place of a Mii in the database, so a Mii keeps its
// place while its file is in the folder. A Mii without a file loses it.
//
// The database is a file of the Wii (RFL_DB.dat) in the folder "save", in the
// byte order of the Wii.

namespace {

const wchar_t* const FOLDER = L"miis";
const wchar_t* const DATABASE = L"save\\shared2\\menu\\FaceLib\\RFL_DB.dat";

const u32 MII_SIZE = sizeof(RFLiCharData);
const u32 STORE_SIZE = sizeof(RFLiStoreData);
const u32 HIDDEN_SIZE = RFLi_HDB_DATA_MAX * sizeof(RFLiHiddenCharData);
const u32 MII_OFFSET = offsetof(RFLiDatabase, rawData);
const u32 FILE_SIZE_MAX = 0x100000;

const u32 MAGIC_OFFICIAL = 0x524E4F44; // "RNOD"
const u32 MAGIC_HIDDEN = 0x524E4844;   // "RNHD"

const int FILE_MAX = 256;

typedef wchar_t PathBuffer[PORT_PATH_MAX];

// Too large for the stack
struct State {
    RFLiDatabase database;
    bool found[RFL_DATABASE_SIZE]; // whether the folder has the Mii of a place
    wchar_t names[FILE_MAX][MAX_PATH];
    u8 file[FILE_SIZE_MAX];
};

// Names the file that a message is about
void Report(const wchar_t* pName, const char* pMessage) {
    std::fprintf(stderr, "miis\\%ls: %s\n", pName, pMessage);
}

// Returns the size, or 0 if the file cannot be read or is too large
u32 ReadAll(const wchar_t* pPath, void* pOut, u32 max) {
    const HANDLE handle =
        CreateFileW(pPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle == INVALID_HANDLE_VALUE) {
        return 0;
    }
    LARGE_INTEGER size;
    DWORD done = 0;
    if (!GetFileSizeEx(handle, &size) || size.QuadPart > max ||
        !ReadFile(handle, pOut, static_cast<DWORD>(size.QuadPart), &done,
                  NULL) ||
        done != size.QuadPart) {
        done = 0;
    }
    CloseHandle(handle);
    return done;
}

// An empty database, as the face library makes it
void Clear(RFLiDatabase& rDatabase) {
    std::memset(&rDatabase, 0, sizeof(rDatabase));
    rDatabase.identifier = MAGIC_OFFICIAL;
    rDatabase.isolation = TRUE;
    rDatabase.hidden.identifier = MAGIC_HIDDEN;
    rDatabase.hidden.head = -1;
    rDatabase.hidden.tail = -1;
    for (int i = 0; i < RFLi_HDB_DATA_MAX; i++) {
        rDatabase.hidden.data[i].next = -1;
        rDatabase.hidden.data[i].prev = -1;
    }
}

// The library expects that the checksum over everything is zero. That needs the
// order of the Wii for the checksum itself, which is at the end
void SetChecksum(RFLiDatabase& rDatabase) {
    rDatabase.hidden.crc = 0;
    const u16 crc = RFLiCalculateCRC(&rDatabase, sizeof(rDatabase));
    rDatabase.hidden.crc = static_cast<u16>(crc >> 8 | crc << 8);
}

// Replaces the database only when the new one is complete
bool Write(const RFLiDatabase& rDatabase) {
    PathBuffer path, copy;
    if (!PortPathNextToProgram(path, DATABASE) ||
        !PortPathNextToProgram(copy, L"save\\shared2\\menu\\FaceLib\\RFL_DB.new")) {
        return false;
    }
    for (wchar_t* p = std::wcschr(path, L'\\') + 1; *p != L'\0'; p++) {
        if (*p == L'\\') {
            *p = L'\0';
            CreateDirectoryW(path, NULL);
            *p = L'\\';
        }
    }

    const HANDLE handle = CreateFileW(copy, GENERIC_WRITE, 0, NULL,
                                      CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD done = 0;
    bool written = WriteFile(handle, &rDatabase, sizeof(rDatabase), &done, NULL) &&
                   done == sizeof(rDatabase);
    // The Miis from other consoles come after it. There are none
    LARGE_INTEGER end;
    end.QuadPart = sizeof(rDatabase) + HIDDEN_SIZE;
    written = written && SetFilePointerEx(handle, end, NULL, FILE_BEGIN) &&
              SetEndOfFile(handle) && FlushFileBuffers(handle);
    CloseHandle(handle);
    return written && MoveFileExW(copy, path, MOVEFILE_REPLACE_EXISTING);
}

// Whether there is a Mii at this place
bool IsUsed(const RFLiCharData& rMii) {
    return RFLiIsValidID(&rMii.createID);
}

// The place of a Mii in the database, or -1
int Find(const RFLiDatabase& rDatabase, const RFLCreateID& rID) {
    for (int i = 0; i < RFL_DATABASE_SIZE; i++) {
        if (std::memcmp(&rDatabase.rawData[i].createID, &rID, sizeof(rID)) == 0) {
            return i;
        }
    }
    return -1;
}

// The first place without a Mii, or -1
int FindFree(const RFLiDatabase& rDatabase) {
    for (int i = 0; i < RFL_DATABASE_SIZE; i++) {
        if (!IsUsed(rDatabase.rawData[i])) {
            return i;
        }
    }
    return -1;
}

// Tools can write a Mii without an ID, but the game needs one for the records.
// The name of the file gives it, so it is the same at each start
void MakeID(RFLCreateID& rID, const wchar_t* pName) {
    unsigned long long hash = 0xCBF29CE484222325;
    for (; *pName != L'\0'; pName++) {
        hash = (hash ^ std::towlower(*pName)) * 0x100000001B3;
    }
    u32 words[2] = {static_cast<u32>(hash >> 32), static_cast<u32>(hash)};
    words[0] |= RFLi_CREATE_ID_MASK_NOT_SPECIAL;
    words[0] &= ~RFLi_CREATE_ID_MASK_TEMPORARY;
    std::memcpy(&rID, words, sizeof(rID));
}

// Asks the face library. It would refuse the Mii later, and the game would show
// none
bool IsValid(const RFLiCharData& rMii) {
    RFLiCharInfo info;
    RFLiConvertRaw2Info(&rMii, &info);
    return RFLiCheckValidInfo(&info);
}

/**
 * @brief Adds a Mii in the byte order of the Wii
 * @param place Place that the Mii should get if it is new, or -1
 */
void Add(State& rState, const void* pMii, const wchar_t* pName, int place) {
    RFLiCharData mii;
    std::memcpy(&mii, pMii, sizeof(mii));
    PortEndianFaceData(&mii);

    if (!RFLiIsValidID(&mii.createID) || RFLiIsTemporaryID(&mii.createID)) {
        MakeID(mii.createID, pName);
    }
    int index = Find(rState.database, mii.createID);
    if (!IsValid(mii)) {
        Report(pName, "not a Mii that the game can show");
        if (index >= 0) {
            rState.found[index] = true; // keep the last good version
        }
        return;
    }

    if (index >= 0 && rState.found[index]) {
        RFLiCharData& rOther = rState.database.rawData[index];
        if (std::memcmp(&rOther, &mii, sizeof(mii)) == 0) {
            return; // twice the same
        }
        // Two different Miis with one ID, as some tools make them
        MakeID(mii.createID, pName);
        index = Find(rState.database, mii.createID);
        if (index >= 0 && rState.found[index]) {
            Report(pName, "another Mii has the same ID");
            return;
        }
    }

    if (index < 0) {
        index = place >= 0 && !IsUsed(rState.database.rawData[place])
                    ? place
                    : FindFree(rState.database);
    }
    if (index < 0) {
        Report(pName, "no room, 100 Miis are the most");
        return;
    }
    rState.database.rawData[index] = mii;
    rState.found[index] = true;
}

// Returns whether the file could be read
bool AddFile(State& rState, const wchar_t* pName) {
    PathBuffer path;
    wchar_t relative[MAX_PATH + 8];
    std::swprintf(relative, MAX_PATH + 8, L"%ls\\%ls", FOLDER, pName);
    const u32 size = PortPathNextToProgram(path, relative)
                         ? ReadAll(path, rState.file, FILE_SIZE_MAX)
                         : 0;
    if (size == 0) {
        Report(pName, "cannot read it");
        return false;
    }

    if (size == MII_SIZE || size == STORE_SIZE) {
        Add(rState, rState.file, pName, -1);
        return true;
    }

    if (size >= MII_OFFSET + RFL_DATABASE_SIZE * MII_SIZE &&
        PortEndian::ReadWord(rState.file, 0) == MAGIC_OFFICIAL) {
        for (int i = 0; i < RFL_DATABASE_SIZE; i++) {
            const u8* pMii = rState.file + MII_OFFSET + i * MII_SIZE;
            const u8* pID = pMii + offsetof(RFLiCharData, createID);
            if (PortEndian::ReadWord(pID, 0) != 0 ||
                PortEndian::ReadWord(pID, 4) != 0) {
                Add(rState, pMii, pName, i);
            }
        }
        return true;
    }

    Report(pName, "not a Mii of a Wii (74 or 76 bytes) and not its RFL_DB.dat");
    return true;
}

// For qsort. The order of the files must be the same at each start
int CompareNames(const void* pLeft, const void* pRight) {
    return _wcsicmp(static_cast<const wchar_t*>(pLeft),
                    static_cast<const wchar_t*>(pRight));
}

// Returns the number of files, or -1 without the folder
int ReadNames(State& rState) {
    PathBuffer path;
    wchar_t pattern[16];
    std::swprintf(pattern, 16, L"%ls\\*", FOLDER);
    if (!PortPathNextToProgram(path, pattern)) {
        return -1;
    }
    WIN32_FIND_DATAW data;
    const HANDLE handle = FindFirstFileW(path, &data);
    if (handle == INVALID_HANDLE_VALUE) {
        return -1;
    }
    int num = 0;
    do {
        if (data.dwFileAttributes &
            (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN)) {
            continue;
        }
        if (num == FILE_MAX) {
            Report(data.cFileName, "too many files, the rest is left out");
            break;
        }
        std::wcscpy(rState.names[num++], data.cFileName);
    } while (FindNextFileW(handle, &data));
    FindClose(handle);
    std::qsort(rState.names, num, sizeof(rState.names[0]), CompareNames);
    return num;
}

// Reads the database and the folder, adds new Miis, removes those without a
// file, and writes the database if something changed
void Update(State& rState) {
    const int fileNum = ReadNames(rState);
    if (fileNum < 0) {
        return;
    }

    PathBuffer path;
    if (!PortPathNextToProgram(path, DATABASE)) {
        return;
    }
    RFLiDatabase& rDatabase = rState.database;
    const u32 size = ReadAll(path, rState.file, FILE_SIZE_MAX);
    if (size == 0 && GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
        std::fprintf(stderr, "miis: cannot read %ls\n", path);
        return;
    }
    if (size >= 4 && PortEndian::ReadWord(rState.file, 0) == MAGIC_OFFICIAL) {
        // Do not write over the file of a Wii
        std::fprintf(stderr, "miis: %ls is from a Wii. Move it to the folder "
                             "miis\n", path);
        return;
    }
    if (size >= sizeof(rDatabase) &&
        RFLiCalculateCRC(rState.file, sizeof(rDatabase)) == 0) {
        std::memcpy(&rDatabase, rState.file, sizeof(rDatabase));
    } else {
        Clear(rDatabase);
    }

    bool complete = true;
    for (int i = 0; i < fileNum; i++) {
        complete = AddFile(rState, rState.names[i]) && complete;
    }

    int num = 0;
    for (int i = 0; i < RFL_DATABASE_SIZE; i++) {
        RFLiCharData& rMii = rDatabase.rawData[i];
        // The game deletes the records of a Mii that is gone. So keep it if its
        // file may be one of those that could not be read
        if (complete && !rState.found[i]) {
            std::memset(&rMii, 0, sizeof(rMii));
        }
        num += IsUsed(rMii);
    }

    SetChecksum(rDatabase);
    if (size >= sizeof(rDatabase) &&
        std::memcmp(&rDatabase, rState.file, sizeof(rDatabase)) == 0) {
        std::fprintf(stderr, "miis: %d Miis\n", num);
    } else if (Write(rDatabase)) {
        std::fprintf(stderr, "miis: %d Miis, list updated\n", num);
    } else {
        std::fprintf(stderr, "miis: cannot write %ls\n", path);
    }
}

} // namespace

void PortMiiTurnRemote(void* pData) {
    // RFLiCtrlBuf. Its header does not go together with the one of Windows
    const u32 COPY_SIZE = 0x2F0;
    const u32 MIIS = 8;
    const u32 DELETED = 0x2EC;
    const u32 CHECKSUM = 0x2EE;

    for (int i = 0; i < 2; i++) {
        u8* pCopy = static_cast<u8*>(pData) + i * COPY_SIZE;
        if (RFLiCalculateCRC(pCopy, COPY_SIZE) != 0) {
            std::memset(pCopy, 0, COPY_SIZE);
            continue;
        }
        {
            PortEndian copy(pCopy, COPY_SIZE);
            copy.Word(0);
            copy.Halves(4, 2);
            copy.Half(DELETED);
        }
        for (int j = 0; j < RFL_CONTROLLERDB_SIZE; j++) {
            PortEndianFaceData(pCopy + MIIS + j * MII_SIZE);
        }
        std::memset(pCopy + CHECKSUM, 0, 2);
        const u16 crc = RFLiCalculateCRC(pCopy, COPY_SIZE);
        pCopy[CHECKSUM] = static_cast<u8>(crc >> 8);
        pCopy[CHECKSUM + 1] = static_cast<u8>(crc);
    }
}

void PortMiiUpdateDatabase(void) {
    static bool sDone;
    if (sDone) {
        return;
    }
    sDone = true;

    State* pState = static_cast<State*>(std::calloc(1, sizeof(State)));
    if (pState != NULL) {
        Update(*pState);
        std::free(pState);
    }
}
