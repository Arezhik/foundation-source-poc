/*****************************************************************************
 *
 * Copyright (c) 2008-2010, CoreCodec, Inc.
 * SPDX-License-Identifier: BSD-3-Clause
 *
 ****************************************************************************/

#include "file.h"
#include "streams.h"

#include <stdlib.h>
#include <string.h>

/* Unconfigured SFLAG_BUFFERED streams keep the historical 4 KiB window. */
#define BUFSTREAM_DEFAULT_SIZE 4096

typedef struct bufstream
{
    stream Base;
    stream* Stream;
    size_t ReadPos;
    size_t ReadSize;
    size_t WritePos; /* cursor in Buffer while a write is pending */
    size_t WriteEnd; /* dirty high-water; flush writes Buffer[0, WriteEnd) */
    size_t BufSize;
    uint8_t* Buffer;

} bufstream;

/* Write mode: the child sits at the file offset of Buffer[0], WriteEnd bytes
 * are dirty, and the logical cursor is WritePos (which may be less than
 * WriteEnd after an in-buffer seek). Read mode: WriteEnd is 0 and the child
 * is ahead by the unread tail. Idle: both caches empty and the child is the
 * logical position. */

static filepos_t BufLogical(bufstream* p, filepos_t Inner)
{
    if (p->WriteEnd > 0)
        return Inner + (filepos_t)p->WritePos;
    if (p->ReadSize >= p->ReadPos)
        return Inner - (filepos_t)(p->ReadSize - p->ReadPos);
    return Inner;
}

static err_t BufEnsure(bufstream* p)
{
    if (p->Buffer)
        return ERR_NONE;
    if (p->BufSize == 0)
        p->BufSize = BUFSTREAM_DEFAULT_SIZE;
    p->Buffer = (uint8_t*)malloc(p->BufSize);
    if (!p->Buffer)
    {
        p->BufSize = 0;
        return ERR_OUT_OF_MEMORY;
    }
    return ERR_NONE;
}

static NOINLINE err_t BufFlush(bufstream* p)
{
    err_t Err;
    size_t Written = 0;
    filepos_t Back;

    if (!p->Stream || p->WriteEnd == 0)
        return ERR_NONE;

    Err = Stream_Write(p->Stream, p->Buffer, p->WriteEnd, &Written);
    if (Written < p->WriteEnd)
    {
        /* Keep the dirty image aligned with the child so a later flush
         * retries the same bytes instead of appending a partial. */
        if (Written > 0 &&
            Stream_Seek(p->Stream, -(filepos_t)Written, SEEK_CUR) == INVALID_FILEPOS_T)
            return ERR_WRITE;
        return (Err != ERR_NONE) ? Err : ERR_WRITE;
    }

    /* Child is just past the dirty bytes. Step back onto the cursor when
     * an in-buffer seek left WritePos short of WriteEnd. */
    Back = (filepos_t)p->WritePos - (filepos_t)p->WriteEnd;
    if (Back != 0 &&
        Stream_Seek(p->Stream, Back, SEEK_CUR) == INVALID_FILEPOS_T)
    {
        p->ReadPos = 0;
        p->ReadSize = 0;
        p->WritePos = 0;
        p->WriteEnd = 0;
        return ERR_WRITE;
    }

    p->ReadPos = 0;
    p->ReadSize = 0;
    p->WritePos = 0;
    p->WriteEnd = 0;
    return ERR_NONE;
}

static err_t BufStream(bufstream* p,dataid UNUSED_PARAM(Id),stream** Data,size_t UNUSED_PARAM(Size))
{
    BufFlush(p);
    p->Stream = Data?*Data:NULL;
    p->ReadPos = 0;
    p->ReadSize = 0;
    p->WritePos = 0;
    p->WriteEnd = 0;
    return ERR_NONE;
}

static err_t BufSetSize(bufstream* p,dataid UNUSED_PARAM(Id),const size_t* Data,size_t Size)
{
    size_t NewSize;
    uint8_t* NewBuf;

    if (!Data || Size != sizeof(size_t))
        return ERR_INVALID_DATA;
    NewSize = *Data;
    if (NewSize == 0)
        return ERR_INVALID_PARAM;
    /* Resizing under a live cache would desync the child from Buffer[0]. */
    if (p->WriteEnd != 0 || p->ReadPos != 0 || p->ReadSize != 0 || p->WritePos != 0)
        return ERR_INVALID_PARAM;
    if (p->Buffer && p->BufSize == NewSize)
        return ERR_NONE;

    NewBuf = (uint8_t*)malloc(NewSize);
    if (!NewBuf)
        return ERR_OUT_OF_MEMORY;
    free(p->Buffer);
    p->Buffer = NewBuf;
    p->BufSize = NewSize;
    return ERR_NONE;
}

err_t BufStream_SetSize(stream* Stream, size_t Bytes)
{
    if (!Stream || Bytes == 0)
        return ERR_INVALID_PARAM;
    return Node_SET(Stream, BUFSTREAM_BUFSIZE, &Bytes);
}

static void BufDelete(bufstream* p)
{
    BufFlush(p);
    free(p->Buffer);
    p->Buffer = NULL;
    if (p->Stream)
        NodeDelete((node*)p->Stream);
}

static err_t BufRead(bufstream* p,uint8_t* Data,size_t Size,size_t* Readed)
{
    err_t Err;
    size_t Pos = 0;
    size_t Left;

    Err = BufEnsure(p);
    if (Err != ERR_NONE)
    {
        if (Readed)
            *Readed = 0;
        return Err;
    }

    /* Pending writes share Buffer with the read cache. Serve a read that
     * still lands in the dirty range from memory, then flush so the child
     * sits on the cursor before any underlying read. */
    while (Pos < Size && p->WriteEnd > p->WritePos)
    {
        size_t Chunk = Size - Pos;
        if (Chunk > p->WriteEnd - p->WritePos)
            Chunk = p->WriteEnd - p->WritePos;
        memcpy(Data+Pos, p->Buffer+p->WritePos, Chunk);
        p->WritePos += Chunk;
        Pos += Chunk;
    }
    if (Pos < Size && p->WriteEnd > 0)
    {
        Err = BufFlush(p);
        if (Err != ERR_NONE)
        {
            if (Readed)
                *Readed = Pos;
            return Err;
        }
    }

    while ((Left = (Size - Pos)) > 0)
    {
        if (p->ReadSize <= p->ReadPos)
        {
            if (Left > p->BufSize)
            {
                size_t Got = 0;
                Err = Stream_Read(p->Stream,Data+Pos,Left,&Got);
                /* The child moved, so the old window is no longer the
                 * bytes immediately behind the cursor. */
                if (Got > 0)
                {
                    p->ReadPos = 0;
                    p->ReadSize = 0;
                }
                if (Readed)
                    *Readed = Pos+Got;
                return Err;
            }

            p->ReadPos = 0;
            p->ReadSize = 0; /* do not reuse a stale count if Read fails to set it */
            Err = Stream_Read(p->Stream,p->Buffer,p->BufSize,&p->ReadSize);
            if (p->ReadSize > p->BufSize)
                p->ReadSize = 0;
            if (p->ReadSize == 0)
            {
                if (Err == ERR_NONE)
                    Err = ERR_END_OF_FILE;
                break;
            }
        }

        if (Left > p->ReadSize - p->ReadPos)
            Left = p->ReadSize - p->ReadPos;

        memcpy(Data+Pos,p->Buffer+p->ReadPos,Left);
        Pos += Left;
        p->ReadPos += Left;
    }

    if (Readed)
        *Readed = Pos;

    if (Pos >= Size)
        Err = ERR_NONE; //override possible end of file in later of the buffer
    return Err;
}

static err_t BufWrite(bufstream* p,const uint8_t* Data,size_t Size,size_t* Written)
{
    err_t Err;
    size_t Pos = 0;
    size_t Left;

    Err = BufEnsure(p);
    if (Err != ERR_NONE)
    {
        if (Written)
            *Written = 0;
        return Err;
    }

    /* A read-ahead leaves the child past the logical cursor. Rewind before
     * the first write so the dirty range starts at the right offset. */
    if (p->WriteEnd == 0 && (p->ReadSize > 0 || p->ReadPos > 0))
    {
        if (p->ReadSize > p->ReadPos &&
            Stream_Seek(p->Stream, -(filepos_t)(p->ReadSize - p->ReadPos), SEEK_CUR) == INVALID_FILEPOS_T)
        {
            if (Written)
                *Written = 0;
            return ERR_WRITE;
        }
        p->ReadPos = 0;
        p->ReadSize = 0;
    }

    while ((Left = (Size - Pos)) > 0)
    {
        size_t Space;
        size_t Chunk;

        if (p->WriteEnd == 0 && Left > p->BufSize)
        {
            size_t Got = 0;
            Err = Stream_Write(p->Stream,Data+Pos,Left,&Got);
            Pos += Got;
            break;
        }

        if (p->WritePos >= p->BufSize)
        {
            Err = BufFlush(p);
            if (Err != ERR_NONE)
                break;
            continue;
        }

        Space = p->BufSize - p->WritePos;
        Chunk = Left < Space ? Left : Space;
        memcpy(p->Buffer+p->WritePos,Data+Pos,Chunk);
        p->WritePos += Chunk;
        if (p->WritePos > p->WriteEnd)
            p->WriteEnd = p->WritePos;
        Pos += Chunk;
    }

    if (Written)
        *Written = Pos;
    if (Pos == Size)
        Err = ERR_NONE;
    return Err;
}

/* Logical position includes unflushed writes and excludes read-ahead.
 * A seek that stays inside the dirty range only moves WritePos; the tail
 * past the cursor stays dirty so a later flush does not drop it. Any other
 * reposition flushes that range first. SEEK_CUR 0 does not flush. */
static filepos_t BufSeek(bufstream* p, filepos_t Pos, int SeekMode)
{
    filepos_t Inner, Logical, Target, BufBegin;

    if (!p->Stream)
        return INVALID_FILEPOS_T;

    Inner = Stream_Seek(p->Stream, 0, SEEK_CUR);
    if (Inner == INVALID_FILEPOS_T)
        return INVALID_FILEPOS_T;

    Logical = BufLogical(p, Inner);

    if (SeekMode == SEEK_CUR && Pos == 0)
        return Logical;

    if (SeekMode == SEEK_END)
    {
        filepos_t End;
        /* Pending writes may extend the file. Commit them before asking
         * the child for its end. */
        if (p->WriteEnd > 0 && BufFlush(p) != ERR_NONE)
            return INVALID_FILEPOS_T;
        End = Stream_Seek(p->Stream, Pos, SEEK_END);
        if (End == INVALID_FILEPOS_T)
            return INVALID_FILEPOS_T;
        p->ReadPos = 0;
        p->ReadSize = 0;
        p->WritePos = 0;
        p->WriteEnd = 0;
        return End;
    }

    if (SeekMode == SEEK_SET)
        Target = Pos;
    else if (SeekMode == SEEK_CUR)
        Target = Logical + Pos;
    else
        return INVALID_FILEPOS_T;

    if (Target < 0)
        return INVALID_FILEPOS_T;

    if (p->WriteEnd > 0 &&
        Target >= Inner && Target <= Inner + (filepos_t)p->WriteEnd)
    {
        p->WritePos = (size_t)(Target - Inner);
        p->ReadPos = 0;
        p->ReadSize = 0;
        return Target;
    }

    if (p->WriteEnd > 0 && BufFlush(p) != ERR_NONE)
        return INVALID_FILEPOS_T;

    if (p->WriteEnd == 0 && p->ReadSize > 0 && p->ReadSize >= p->ReadPos)
    {
        BufBegin = Logical - (filepos_t)p->ReadPos;
        if (Target >= BufBegin && Target <= BufBegin + (filepos_t)p->ReadSize)
        {
            p->ReadPos = (size_t)(Target - BufBegin);
            return Target;
        }
    }

    {
        filepos_t NewPos = Stream_Seek(p->Stream, Target, SEEK_SET);
        if (NewPos == INVALID_FILEPOS_T)
            return INVALID_FILEPOS_T;
        p->ReadPos = 0;
        p->ReadSize = 0;
        p->WritePos = 0;
        p->WriteEnd = 0;
        return NewPos;
    }
}

META_START(BufStream_Class,BUFSTREAM_CLASS)
META_CLASS(SIZE,sizeof(bufstream))
META_CLASS(DELETE,BufDelete)
META_VMT(TYPE_FUNC,stream_vmt,Read,BufRead)
META_VMT(TYPE_FUNC,stream_vmt,Write,BufWrite)
META_VMT(TYPE_FUNC,stream_vmt,Seek,BufSeek)
META_PARAM(SET,BUFSTREAM_STREAM,BufStream)
META_PARAM(SET,BUFSTREAM_BUFSIZE,BufSetSize)
META_END(STREAM_CLASS)
