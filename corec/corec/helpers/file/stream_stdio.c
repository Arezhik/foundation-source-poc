/*****************************************************************************
 *
 * Copyright (c) 2008-2010, CoreCodec, Inc.
 * SPDX-License-Identifier: BSD-3-Clause
 *
 ****************************************************************************/

#define _POSIX_C_SOURCE 200809L

#include "file.h"
#include "streams.h"

#include <stdio.h>
#if defined(TARGET_WIN)
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif

#define STDIO_CLASS  FOURCC('S','T','I','O')

typedef struct stdio_stream
{
    stream Base;
    FILE *Stream;

} stdio_stream;

/* Stream_Write calls this as err_t (*)(void *, const void *, size_t, size_t *). */
static err_t Write(void *raw,const void* Data,size_t Size,size_t* Written)
{
    stdio_stream *p = (stdio_stream *)raw;
    size_t written;
    if (!Written)
        Written = &written;
    *Written = fwrite(Data,1,Size,p->Stream);
    return (*Written == Size) ? ERR_NONE : ERR_DEVICE_ERROR;
}

/* Stream_Read calls this as err_t (*)(void *, void *, size_t, size_t *). */
static err_t Read(void *raw, void* Data, size_t Size, size_t* Readed)
{
    stdio_stream *p = (stdio_stream *)raw;
    size_t readed;
    if (!Readed)
        Readed = &readed;
    *Readed = fread(Data,1,Size,p->Stream);
    return (*Readed == Size) ? ERR_NONE : ERR_DEVICE_ERROR;
}

/* Stream_ReadOneOrMore calls this as err_t (*)(void *, void *, size_t, size_t *). */
static err_t ReadOneOrMore(void *raw, void* Data, size_t UNUSED_PARAM(Size), size_t* Readed)
{
    stdio_stream *p = (stdio_stream *)raw;
    char *Ch = (char *)Data;
    *Ch = (char)fgetc(p->Stream);
    if (Readed)
        *Readed = 1;
    return ERR_NONE;
}

/* Stream_Flush calls this as err_t (*)(void *). */
static err_t Flush(void *raw)
{
    stdio_stream *p = (stdio_stream *)raw;
    return fflush(p->Stream)==0 ? ERR_NONE : ERR_DEVICE_ERROR;
}

static err_t CreateStdIn(node *raw)
{
    stdio_stream *p = (stdio_stream *)raw;
#if defined(TARGET_WIN)
    _setmode(_fileno(stdin),_O_BINARY);
#endif
    p->Stream = stdin;
    return ERR_NONE;
}

static err_t GetTty(stdio_stream *p, dataid UNUSED_PARAM(Id), bool_t *Value, size_t UNUSED_PARAM(Size))
{
#if defined(TARGET_WIN)
    *Value = _isatty(_fileno(p->Stream))!=0;
#else
    *Value = isatty(fileno(p->Stream))!=0;
#endif
    return ERR_NONE;
}

static err_t CreateStdOut(node *raw)
{
    stdio_stream *p = (stdio_stream *)raw;
#if defined(TARGET_WIN)
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    p->Stream = stdout;
    return ERR_NONE;
}

static err_t CreateStdErr(node *raw)
{
    stdio_stream *p = (stdio_stream *)raw;
#if defined(TARGET_WIN)
    _setmode(_fileno(stderr),_O_BINARY);
#endif
    p->Stream = stderr;
    return ERR_NONE;
}

META_START(Stdio_Class,STDIO_CLASS)
META_CLASS(FLAGS,CFLAG_ABSTRACT)
META_CLASS(SIZE,sizeof(stdio_stream))
META_VMT(TYPE_FUNC,stream_vmt,Write,Write)
META_VMT(TYPE_FUNC,stream_vmt,Read,Read)
META_VMT(TYPE_FUNC,stream_vmt,ReadOneOrMore,ReadOneOrMore)
META_VMT(TYPE_FUNC,stream_vmt,Flush,Flush)
META_END_CONTINUE(STREAM_CLASS)

META_START_CONTINUE(STDIN_ID)
META_CLASS(FLAGS,CFLAG_SINGLETON)
META_CLASS(CREATE,CreateStdIn)
META_PARAM(TYPE,STREAM_ISTTY,TYPE_BOOLEAN)
META_PARAM(GET,STREAM_ISTTY,GetTty)
META_END_CONTINUE(STDIO_CLASS)

META_START_CONTINUE(STDOUT_ID)
META_CLASS(FLAGS,CFLAG_SINGLETON)
META_CLASS(CREATE,CreateStdOut)
META_END_CONTINUE(STDIO_CLASS)

META_START_CONTINUE(STDERR_ID)
META_CLASS(FLAGS,CFLAG_SINGLETON)
META_CLASS(CREATE,CreateStdErr)
META_END(STDIO_CLASS)
