#include <port/PortEndian.h>

// Files of NW4R SND. The structures are in nw4r/snd. A reference (Util::DataRef)
// has a kind, a type and an offset.

namespace {

// Turns the offset of a DataRef. The byte before it tells the type, and is no
// number
u32 Reference(PortEndian& rFile, u32 reference) {
    return rFile.Word(reference + 0x4);
}

// Turns a file up to the size in its header
struct SoundFile : PortEndian {
    // The header of sequences, banks and wave sounds
    explicit SoundFile(void* pFile)
        : PortEndian(pFile, PortEndian::ReadWord(pFile, 8)) {
        FileHeader();
        Words(0x10, 4); // Offset and size of two blocks
    }
};

// The four letters and the size of a block
void Block(PortEndian& rFile, u32 block) {
    rFile.Words(block, 2);
}

// The factors of the decoder and where it starts (AdpcmInfo)
void Adpcm(PortEndian& rFile, u32 info) {
    rFile.Halves(info, 23);
}

// One sound of an instrument or an effect. The samples themselves stay as they
// are, and PortSoundMixer.cpp turns them while it plays
void Wave(PortEndian& rFile, u32 wave) {
    rFile.Half(wave + 0x4);
    rFile.Words(wave + 0x8, 5);

    const u32 channels = wave + rFile.Word(wave + 0x10);
    for (u32 i = 0; i < rFile.Byte(wave + 0x2); i++) {
        const u32 channel = wave + rFile.Word(channels + i * 4);
        rFile.Words(channel, 7);
        if (rFile.Word(channel + 0x4) != 0) {
            Adpcm(rFile, wave + rFile.Word(channel + 0x4));
        }
    }
}

// One entry of a bank: a sound, or a table that chooses by key or velocity
void Region(PortEndian& rFile, u32 base, u32 reference, int depth) {
    const u8 type = rFile.Byte(reference + 0x1);
    if (depth > 2 || type < 1 || type > 3) {
        return;
    }
    const u32 data = base + Reference(rFile, reference);

    if (type == 1) {
        rFile.Word(data);
        rFile.Word(data + 0x10);
    } else if (type == 2) {
        const u32 count = rFile.Byte(data);
        const u32 regions = data + (count + 1 + 3) / 4 * 4;
        for (u32 i = 0; i < count; i++) {
            Region(rFile, base, regions + i * 8, depth + 1);
        }
    } else {
        const u32 min = rFile.Byte(data);
        const u32 max = rFile.Byte(data + 0x1);
        for (u32 i = 0; min + i <= max; i++) {
            Region(rFile, base, data + 0x4 + i * 8, depth + 1);
        }
    }
}

} // namespace

/******************************************************************************
 * Sound archive
 ******************************************************************************/
void PortEndianSoundArchiveHeader(void* pHeader) {
    if (PortEndian::IsTurnedFile(pHeader)) {
        return;
    }
    PortEndian header(pHeader, 0x28);
    header.FileHeader();
    header.Words(0x10, 6);
}

// The names of the sounds, and four trees that find a name
void PortEndianSoundArchiveNames(void* pBlock, u32 size) {
    if (PortEndian::ReadWord(pBlock, 0) != FOURCC('S', 'Y', 'M', 'B')) {
        return;
    }
    PortEndian block(pBlock, size);
    Block(block, 0);

    // Offsets start behind the block header
    const u32 base = 8;
    block.Words(base, 5);

    const u32 names = base + block.Word(base);
    block.Words(names + 4, block.Word(names));

    for (u32 i = 1; i < 5; i++) {
        const u32 offset = block.Word(base + i * 4);
        if (offset == 0) {
            continue;
        }
        const u32 tree = base + offset;
        block.Word(tree);
        const u32 count = block.Word(tree + 4);
        for (u32 j = 0; j < count; j++) {
            const u32 node = tree + 8 + j * 0x14;
            block.Halves(node, 2);
            block.Words(node + 0x4, 4);
        }
    }
}

// The tables of sounds, banks, players, files and groups
void PortEndianSoundArchiveInfo(void* pBlock, u32 size) {
    if (PortEndian::ReadWord(pBlock, 0) != FOURCC('I', 'N', 'F', 'O')) {
        return;
    }
    PortEndian block(pBlock, size);
    Block(block, 0);
    const u32 base = 8;

    // Sounds
    u32 table = base + Reference(block, base);
    for (u32 i = 0; i < block.Word(table); i++) {
        const u32 sound = base + Reference(block, table + 4 + i * 8);
        block.Words(sound, 3);
        block.Words(sound + 0x20, 2);

        const u32 param3d = Reference(block, sound + 0xC);
        if (param3d != 0) {
            block.Word(base + param3d);
        }

        const u32 info = base + Reference(block, sound + 0x18);
        switch (block.Byte(sound + 0x18 + 0x1)) {
        case 1: // Sequence
            block.Words(info, 3);
            break;
        case 3: // Wave sound
            block.Words(info, 2);
            break;
        }
    }

    // Banks
    table = base + Reference(block, base + 0x8);
    for (u32 i = 0; i < block.Word(table); i++) {
        block.Words(base + Reference(block, table + 4 + i * 8), 2);
    }

    // Players
    table = base + Reference(block, base + 0x10);
    for (u32 i = 0; i < block.Word(table); i++) {
        const u32 player = base + Reference(block, table + 4 + i * 8);
        block.Word(player);
        block.Word(player + 0x8);
    }

    // Files
    table = base + Reference(block, base + 0x18);
    for (u32 i = 0; i < block.Word(table); i++) {
        const u32 file = base + Reference(block, table + 4 + i * 8);
        block.Words(file, 3);
        Reference(block, file + 0xC);

        const u32 positions = base + Reference(block, file + 0x14);
        for (u32 j = 0; j < block.Word(positions); j++) {
            block.Words(base + Reference(block, positions + 4 + j * 8), 2);
        }
    }

    // Groups
    table = base + Reference(block, base + 0x20);
    for (u32 i = 0; i < block.Word(table); i++) {
        const u32 group = base + Reference(block, table + 4 + i * 8);
        block.Words(group, 2);
        Reference(block, group + 0x8);
        block.Words(group + 0x10, 4);

        const u32 items = base + Reference(block, group + 0x20);
        for (u32 j = 0; j < block.Word(items); j++) {
            block.Words(base + Reference(block, items + 4 + j * 8), 5);
        }
    }

    block.Halves(base + Reference(block, base + 0x28), 7);
}

/******************************************************************************
 * Files of the archive
 ******************************************************************************/
void PortEndianSequence(void* pFile) {
    if (PortEndian::IsTurnedFile(pFile)) {
        return;
    }
    // The commands are bytes, and the parser reads them as such
    SoundFile file(pFile);
    file.BlockHeaders();
    file.Word(file.Word(0x10) + 0x8);
}

// The instruments, with a tree for the ranges of keys and loudness, and their
// waves
void PortEndianBank(void* pFile) {
    if (PortEndian::IsTurnedFile(pFile)) {
        return;
    }
    SoundFile file(pFile);
    file.BlockHeaders();

    // Offsets start at the table, not at the block
    u32 base = file.Word(0x10) + 8;
    for (u32 i = 0; i < file.Word(base); i++) {
        Region(file, base, base + 4 + i * 8, 0);
    }

    base = file.Word(0x18) + 8;
    if (file.Word(0x18) != 0) {
        for (u32 i = 0; i < file.Word(base); i++) {
            Wave(file, base + Reference(file, base + 4 + i * 8));
        }
    }
}

void PortEndianWaveSound(void* pFile) {
    if (PortEndian::IsTurnedFile(pFile)) {
        return;
    }
    SoundFile file(pFile);
    file.BlockHeaders();

    const u32 base = file.Word(0x10) + 8;
    for (u32 i = 0; i < file.Word(base); i++) {
        const u32 sound = base + Reference(file, base + 4 + i * 8);

        const u32 info = base + Reference(file, sound);
        file.Word(info);
        Reference(file, info + 0xC);
        Reference(file, info + 0x14);

        const u32 tracks = base + Reference(file, sound + 0x8);
        for (u32 j = 0; j < file.Word(tracks); j++) {
            Reference(file, tracks + 4 + j * 8);
        }

        const u32 notes = base + Reference(file, sound + 0x10);
        for (u32 j = 0; j < file.Word(notes); j++) {
            const u32 note = base + Reference(file, notes + 4 + j * 8);
            file.Word(note);
            file.Half(note + 0x8);
            file.Word(note + 0x10);
        }
    }

    const u32 waves = file.Word(0x18);
    if (waves == 0) {
        return;
    }
    if (file.Half(0x6) == 0x0100) {
        // The old block has no count. The offsets end where the first wave starts
        const u32 end = file.Word(waves + 0x8);
        for (u32 offset = 0x8; offset < end; offset += 4) {
            Wave(file, waves + file.Word(waves + offset));
        }
    } else {
        for (u32 i = 0; i < file.Word(waves + 0x8); i++) {
            Wave(file, waves + file.Word(waves + 0xC + i * 4));
        }
    }
}

void PortEndianStreamHeader(void* pFile) {
    if (PortEndian::IsTurnedFile(pFile)) {
        return;
    }
    PortEndian header(pFile, 0x28);
    header.FileHeader();
    header.Words(0x10, 6);
}

// The header block has the tracks and the channels. The rest are samples
void PortEndianStream(void* pFile) {
    PortEndianStreamHeader(pFile);

    const u32* pHeader = static_cast<const u32*>(pFile);
    u8* pHead = static_cast<u8*>(pFile) + pHeader[4];
    if (PortEndian::ReadWord(pHead, 0) != FOURCC('H', 'E', 'A', 'D')) {
        return;
    }
    PortEndian head(pHead, pHeader[5]);
    Block(head, 0);
    const u32 base = 8;

    const u32 data = base + Reference(head, base);
    head.Halves(data + 0x4, 2);
    head.Words(data + 0x8, 11);

    const u32 tracks = base + Reference(head, base + 0x8);
    for (u32 i = 0; i < head.Byte(tracks); i++) {
        Reference(head, tracks + 4 + i * 8);
    }

    const u32 channels = base + Reference(head, base + 0x10);
    for (u32 i = 0; i < head.Byte(channels); i++) {
        const u32 channel = base + Reference(head, channels + 4 + i * 8);
        const u32 adpcm = Reference(head, channel);
        if (head.Byte(data) == 2 && adpcm != 0) {
            Adpcm(head, base + adpcm);
        }
    }
}
