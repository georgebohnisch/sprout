#include "download.h"
#include "glue.h"
#include <string.h>

int choose_download(const Release *asset, FSSpec *dest) {
    StandardFileReply reply = {0};
    Str31 name;
    name[0] = snprintf((char *)name + 1, 31, "Sprout-%s.bin", asset->version);
    /* Entered only from the outer loop. Keep the same restricted service
       available as during modal dialogs in other applications. */
    modal_wait(true);
    StandardPutFile((Byte *)"\022Save MacBinary as:", name, &reply);
    modal_wait(false);
    if (!reply.sfGood)
        return userCanceledErr;
    if (reply.sfReplacing)
        return dupFNErr;
    *dest = reply.sfFile;
    if (private_leaf((const char *)dest->name + 1, dest->name[0]))
        return paramErr;
    return noErr;
}

int begin_download(Download *file, const FSSpec *dest) {
    file->destination = *dest;
    file->hash = psa_hash_operation_init();
    int err = stage_file(&file->destination, &file->stage, 'BINA', 'SITx');
    if (err)
        return err;
    file->staged = true;
    err = FSpOpenDF(&file->stage, fsWrPerm, &file->fd);
    return err ? err : psa_hash_setup(&file->hash, PSA_ALG_SHA_256);
}

static int flush_block(Download *file) {
    int32_t n = file->buffered;
    if (!n)
        return 0;
    int err = FSWrite(file->fd, &n, file->block);
    if (err || (size_t)n != file->buffered)
        return err ? err : dskFulErr;
    file->buffered = 0;
    return psa_hash_update(&file->hash, file->block, n);
}

int write_download(Download *file, const uint8_t *p, size_t n) {
    while (n) {
        size_t count = sizeof file->block - file->buffered;
        if (count > n)
            count = n;
        memcpy(file->block + file->buffered, p, count);
        file->buffered += count;
        p += count;
        n -= count;
        if (file->buffered == sizeof file->block) {
            int err = flush_block(file);
            if (err)
                return err;
        }
    }
    return 0;
}

int finish_download(Download *file, const Release *asset) {
    int err = flush_block(file);
    int closed = FSClose(file->fd);
    file->fd = 0;
    if (err || closed)
        return err ? err : closed;
    uint8_t hash[32];
    size_t count;
    if (psa_hash_finish(&file->hash, hash, sizeof hash, &count) || count != sizeof hash ||
        memcmp(hash, asset->sha256, sizeof hash))
        return BadDigest;
    int16_t fd;
    err = FSpOpenDF(&file->stage, fsRdPerm, &fd);
    if (err)
        return err;
    uint8_t header[128];
    int32_t length;
    ForkInfo info;
    err = GetEOF(fd, &length);
    if (!err)
        err = read_exact(fd, header, sizeof header);
    closed = FSClose(fd);
    if (err || closed)
        return err ? err : closed;
    if ((uint32_t)length != asset->size || !macbinary_parse(header, length, &info) ||
        memcmp(header + 1, "\006Sprout", 7) || memcmp(info.kind, "APPL", 4) ||
        memcmp(info.creator, "McPk", 4) || !info.data || !info.resources)
        return BadPackage;
    /* Same directory. FSpRename refuses to replace a file that appeared
       while the request was in flight. */
    err = FSpRename(&file->stage, file->destination.name);
    if (!err) {
        file->staged = false;
        if (FlushVol(NULL, file->destination.vRefNum))
            return SavedNotFlushed;
    }
    return err;
}

void discard_download(Download *file) {
    psa_hash_abort(&file->hash);
    if (file->fd)
        FSClose(file->fd);
    if (file->staged)
        FSpDelete(&file->stage);
}
