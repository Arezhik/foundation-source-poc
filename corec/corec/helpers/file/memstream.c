/*****************************************************************************
 *
 * Copyright (c) 2008-2010, CoreCodec, Inc.
 * SPDX-License-Identifier: BSD-3-Clause
 *
 ****************************************************************************/

#include "file.h"
#include "streams.h"

typedef struct memstream
{
    stream Base;
    filepos_t VirtualOffset;
    const uint8_t* Ptr;
    size_t Pos;
    size_t Size;

} memstream;


/* VMT slot is err_t (*)(void *, void *, size_t, size_t *). */
static err_t MemRead(void *raw, void *Data, size_t Size, size_t *Readed)
{
    memstream *p = (memstream *)raw;
    err_t Err = ERR_NONE;
    size_t Pos = p->Pos;
    assert(Pos <= p->Size);

    if (Size > p->Size - Pos)
    {
        Size = p->Size - Pos;
        Err = ERR_END_OF_FILE;
    }

    memcpy(Data,p->Ptr+Pos,Size);
    p->Pos = Pos+Size;

    if (Readed)
        *Readed = Size;

    return Err;
}

/* VMT slot is err_t (*)(void *, const void *, size_t, size_t *). */
static err_t MemWrite(void *raw, const void *Data, size_t Size, size_t *Written)
{
    memstream *p = (memstream *)raw;
    *Written = 0;
    if (Size + p->Pos > p->Size)
        return ERR_INVALID_PARAM;
    assert(p->Ptr!=NULL);
    memcpy((uint8_t*)p->Ptr + p->Pos, Data, Size);
    p->Pos += Size;
    *Written = Size;
    return ERR_NONE;
}

/* VMT slot is filepos_t (*)(void *, filepos_t, int). */
static filepos_t MemSeek(void *raw, filepos_t VirtualPos, int SeekMode)
{
    memstream *p = (memstream *)raw;
    switch (SeekMode)
    {
    default:
    case SEEK_SET: break;
    case SEEK_CUR: VirtualPos += p->Pos + p->VirtualOffset; break;
    case SEEK_END: VirtualPos += p->Size + p->VirtualOffset; break;
    }

    // TODO: these safety checks should return an error
    if (VirtualPos<0)
    {
        assert(VirtualPos>=0);
        VirtualPos=0;
    }

    if (VirtualPos>(filepos_t)p->Size + p->VirtualOffset)
    {
        assert(VirtualPos<=(filepos_t)p->Size);
        VirtualPos=p->Size + p->VirtualOffset;
    }

    p->Pos = (size_t)(VirtualPos - p->VirtualOffset);
    return VirtualPos;
}

static err_t MemLength(memstream* p, dataid UNUSED_PARAM(Id), filepos_t* Data, size_t UNUSED_PARAM(Size))
{
    *Data = p->Size;
    return ERR_NONE;
}

/* META_PARAM SET is err_t (*)(node *, dataid, const void *, size_t). */
static err_t MemData(node *raw, dataid UNUSED_PARAM(Id), const void *Data, size_t Size)
{
    memstream *p = (memstream *)raw;
    assert(Size==0 || Data!=NULL);
    p->Ptr = (const uint8_t*)Data;
    p->Size = Size;
    p->Pos = 0;
    return ERR_NONE;
}

META_START(MemStream_Class,MEMSTREAM_CLASS)
META_CLASS(SIZE,sizeof(memstream))
META_VMT(TYPE_FUNC,stream_vmt,Read,MemRead)
META_VMT(TYPE_FUNC,stream_vmt,Write,MemWrite)
META_VMT(TYPE_FUNC,stream_vmt,Seek,MemSeek)
META_PARAM(GET,STREAM_LENGTH,MemLength)
META_PARAM(SET,MEMSTREAM_DATA,MemData)
META_DATA(TYPE_FILEPOS,MEMSTREAM_OFFSET,memstream,VirtualOffset)
META_DATA_RDONLY(TYPE_PTR,MEMSTREAM_PTR,memstream,Ptr)
META_END(STREAM_CLASS)
