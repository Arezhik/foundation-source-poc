/*
 * Copyright (c) 2008-2010, Matroska (non-profit organisation)
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <stdlib.h>
#include "ebml2/ebml.h"
#include "internal.h"
#include <corec/helpers/file/streams.h>
#include <corec/helpers/parser/parser.h>
#include <string.h>

err_t EBML_UniStringSetValue(ebml_string *Element,const tchar_t *Value)
{
    char Data[2048];
    if (!Node_IsPartOf(Element,EBML_UNISTRING_CLASS))
        return ERR_INVALID_DATA;
    Node_ToUTF8(Element,Data,sizeof(Data)-1,Value);
    Data[sizeof(Data)-1] = 0;
    return EBML_StringSetValue(Element,Data);
}

err_t EBML_StringSetValue(ebml_string *Element,const char *Value)
{
    char *buffer;
    filepos_t len;

    /* Allocate first. A failed malloc must leave the previous value in place. */
    len = strlen(Value);
    buffer = malloc((size_t)len + 1);
    if (buffer == NULL)
        return ERR_OUT_OF_MEMORY;
    strncpy(buffer, Value, (size_t)len + 1);
    if (Element->Base.bValueIsSet && Element->Buffer)
        free((char*)Element->Buffer);
    Element->Buffer = buffer;
    Element->Base.DataSize = len;
    Element->Base.bValueIsSet = 1;
    Element->Base.bNeedDataSizeUpdate = 0;
    return ERR_NONE;
}

void EBML_StringGet(ebml_string *Element,tchar_t *Out, size_t OutLen)
{
    if (!Element->Buffer)
    {
        if (OutLen)
            *Out = 0;
    }
    else
    {
        if (Node_IsPartOf(Element,EBML_UNISTRING_CLASS))
            Node_FromUTF8(Element,Out,OutLen,Element->Buffer);
        else
            Node_FromStr(Element,Out,OutLen,Element->Buffer);
    }
}

/* VMT slot is err_t (*)(void *, stream *, const ebml_parser_context *, bool_t, int, size_t). */
static err_t ReadData(void *raw, struct stream *Input, const ebml_parser_context *UNUSED_PARAM(ParserContext), bool_t UNUSED_PARAM(AllowDummyElt), int Scope, size_t UNUSED_PARAM(DepthCheckCRC))
{
    ebml_string *Element = (ebml_string *)raw;
    err_t Result;
    char *Buffer = NULL;

    Element->Base.bValueIsSet = 0;

    /* A second read, or a read after a set value, must drop the old text.
       Later paths, including a short read and SCOPE_NO_DATA, start clean. */
    if (Element->Buffer)
    {
        free((char*)Element->Buffer);
        Element->Buffer = NULL;
    }

    if (Scope == SCOPE_NO_DATA)
        return ERR_NONE;

    if (Stream_Seek(Input,EBML_ElementPositionData((ebml_element*)Element),SEEK_SET)==INVALID_FILEPOS_T)
    {
        Result = ERR_READ;
        goto failed;
    }
#if MAX_FILEPOS >= SIZE_MAX
    if ((filepos_t)Element->Base.DataSize > (filepos_t)(SIZE_MAX - 1))
#else
    if ((size_t)Element->Base.DataSize > (size_t)(SIZE_MAX - 1))
#endif
    {
        Result = ERR_OUT_OF_MEMORY;
        goto failed;
    }

    Buffer = malloc((size_t)Element->Base.DataSize+1);
    if (!Buffer)
        return ERR_OUT_OF_MEMORY;

    Result = Stream_Read(Input,Buffer,(size_t)Element->Base.DataSize,NULL);
    if (Result != ERR_NONE)
        goto failed;

    Buffer[Element->Base.DataSize] = 0;
    Element->Buffer = Buffer;
    Element->Base.bValueIsSet = 1;
    return ERR_NONE;

failed:
    free(Buffer);
    Element->Buffer = NULL;
    return Result;
}

#if defined(CONFIG_EBML_WRITING)
/* VMT slot is err_t (*)(void *, stream *, bool_t, bool_t, int, filepos_t *). */
static err_t RenderData(void *raw, struct stream *Output, bool_t UNUSED_PARAM(bForceWithoutMandatory), bool_t UNUSED_PARAM(bWithDefault), int UNUSED_PARAM(ForProfile), filepos_t *Rendered)
{
    ebml_string *Element = (ebml_string *)raw;
    size_t Written;
    err_t Err = Stream_Write(Output,Element->Buffer,(size_t)Element->Base.DataSize,&Written);
    if (Rendered)
        *Rendered = Written;
    if ((Err == ERR_NONE) && (Element->Base.DefaultSize > (int)Element->Base.DataSize))
    {
        char *Padding = malloc(Element->Base.DefaultSize - (int)Element->Base.DataSize);
        if (!Padding)
            return ERR_OUT_OF_MEMORY;
        memset(Padding,0,Element->Base.DefaultSize - (int)Element->Base.DataSize);
        Err = Stream_Write(Output,Padding,Element->Base.DefaultSize - (int)Element->Base.DataSize,&Written);
        if (Rendered)
            *Rendered += Written;
        free(Padding);
    }
    return Err;
}
#endif

#if 0
err_t EBML_AsciiStringRead(ebml_string *Element, struct stream *Input, tchar_t *Out, size_t OutLen)
{
    if (Node_IsPartOf(Element,EBML_STRING_CLASS))
        return ERR_INVALID_DATA;
    else
    {
        err_t Result = EBML_ElementReadData(Element, Input);
        if (Result != ERR_NONE)
            return Result;
        Node_FromStr(Element,Out,OutLen,Element->Buffer);
        return Result;
    }
}

err_t EBML_UnicodeStringRead(ebml_string *Element, struct stream *Input, tchar_t *Out, size_t OutLen)
{
    if (Node_IsPartOf(Element,EBML_UNISTRING_CLASS))
        return ERR_INVALID_DATA;
    else
    {
        err_t Result = EBML_ElementReadData(Element, Input);
        if (Result != ERR_NONE)
            return Result;
        Node_FromUTF8(Element,Out,OutLen,Element->Buffer);
        return Result;
    }
}
#endif

static void Delete(node *raw)
{
    ebml_string *p = (ebml_string *)raw;
    if (p->Buffer)
        free((char*)p->Buffer);
}

/* VMT slot is filepos_t (*)(void *, bool_t, bool_t, int). */
static filepos_t UpdateDataSize(void *raw, bool_t bWithDefault, bool_t bForceWithoutMandatory, int ForProfile)
{
    ebml_string *Element = (ebml_string *)raw;
    if (EBML_ElementNeedsDataSizeUpdate(Element, bWithDefault))
    {
        if (Element->Buffer)
            Element->Base.DataSize = strlen(Element->Buffer);
        else
            Element->Base.DataSize = 0;
    }

    return INHERITED(Element,ebml_element_vmt,EBML_STRING_CLASS)->UpdateDataSize(Element, bWithDefault, bForceWithoutMandatory, ForProfile);
}

/* VMT slot is filepos_t (*)(void *, bool_t, bool_t, int). */
static filepos_t UpdateDataSizeUni(void *raw, bool_t bWithDefault, bool_t bForceWithoutMandatory, int ForProfile)
{
    ebml_string *Element = (ebml_string *)raw;
    if (EBML_ElementNeedsDataSizeUpdate(Element, bWithDefault))
    {
        if (Element->Buffer)
            Element->Base.DataSize = strlen(Element->Buffer);
        else
            Element->Base.DataSize = 0;
    }

    return INHERITED(Element,ebml_element_vmt,EBML_UNISTRING_CLASS)->UpdateDataSize(Element, bWithDefault, bForceWithoutMandatory, ForProfile);
}

/* VMT slot is bool_t (*)(const void *). */
static bool_t IsDefaultValue(const void *raw)
{
    const ebml_string *Element = (const ebml_string *)raw;

    /* A set value with no buffer is not the default. strcmp(NULL) is undefined. */
    if (Element->Base.bValueIsSet && Element->Buffer == NULL)
        return 0;
    return Element->Base.Context->HasDefault && (!Element->Base.bValueIsSet || strcmp(Element->Buffer,(const char*)Element->Base.Context->DefaultValue)==0);
}

/* VMT slot is void (*)(void *, bool_t, int). */
static void PostCreateString(void *raw, bool_t SetDefault, int ForProfile)
{
    ebml_element *Element = (ebml_element *)raw;
    INHERITED(Element,ebml_element_vmt,EBML_STRING_CLASS)->PostCreate(Element, SetDefault, ForProfile);
    if (SetDefault && Element->Context->HasDefault)
        EBML_StringSetValue((ebml_string*)Element, (const char *)Element->Context->DefaultValue);
}

/* VMT slot is void (*)(void *, bool_t, int). */
static void PostCreateUniString(void *raw, bool_t SetDefault, int ForProfile)
{
    ebml_element *Element = (ebml_element *)raw;
    INHERITED(Element,ebml_element_vmt,EBML_UNISTRING_CLASS)->PostCreate(Element, SetDefault, ForProfile);
    if (SetDefault && Element->Context->HasDefault)
        EBML_StringSetValue((ebml_string*)Element, (const char *)Element->Context->DefaultValue);
}

/* VMT slot is ebml_element *(*)(const void *). */
static ebml_element *Copy(const void *raw)
{
    const ebml_string *Element = (const ebml_string *)raw;
    ebml_string *Result = (ebml_string*)EBML_ElementCreate(Element,Element->Base.Context,0,EBML_ANY_PROFILE);
    if (Result)
    {
        if (Element->Buffer == NULL)
            Result->Buffer = NULL;
        else
        {
            Result->Buffer = malloc(Element->Base.DataSize + 1);
            if (Result->Buffer == NULL)
            {
                NodeDelete((node*)Result);
                return NULL;
            }
            strncpy((char*)Result->Buffer, Element->Buffer, Element->Base.DataSize + 1);
        }
        Result->Base.bValueIsSet = Element->Base.bValueIsSet;
        Result->Base.DataSize = Element->Base.DataSize;
        Result->Base.ElementPosition = Element->Base.ElementPosition;
        Result->Base.SizeLength = Element->Base.SizeLength;
        Result->Base.SizePosition = Element->Base.SizePosition;
        Result->Base.EndPosition = Element->Base.EndPosition;
        Result->Base.bNeedDataSizeUpdate = Element->Base.bNeedDataSizeUpdate;
    }
    return (ebml_element *)Result;
}

META_START(EBMLString_Class,EBML_STRING_CLASS)
META_CLASS(SIZE,sizeof(ebml_string))
META_CLASS(DELETE,Delete)
META_VMT(TYPE_FUNC,ebml_element_vmt,ReadData,ReadData)
META_VMT(TYPE_FUNC,ebml_element_vmt,IsDefaultValue,IsDefaultValue)
META_VMT(TYPE_FUNC,ebml_element_vmt,UpdateDataSize,UpdateDataSize)
#if defined(CONFIG_EBML_WRITING)
META_VMT(TYPE_FUNC,ebml_element_vmt,RenderData,RenderData)
#endif
META_VMT(TYPE_FUNC,ebml_element_vmt,PostCreate,PostCreateString)
META_VMT(TYPE_FUNC,ebml_element_vmt,Copy,Copy)
META_END_CONTINUE(EBML_ELEMENT_CLASS)

META_START_CONTINUE(EBML_UNISTRING_CLASS)
META_CLASS(SIZE,sizeof(ebml_string))
META_CLASS(DELETE,Delete)
META_VMT(TYPE_FUNC,ebml_element_vmt,ReadData,ReadData)
META_VMT(TYPE_FUNC,ebml_element_vmt,IsDefaultValue,IsDefaultValue)
META_VMT(TYPE_FUNC,ebml_element_vmt,UpdateDataSize,UpdateDataSizeUni)
#if defined(CONFIG_EBML_WRITING)
META_VMT(TYPE_FUNC,ebml_element_vmt,RenderData,RenderData)
#endif
META_VMT(TYPE_FUNC,ebml_element_vmt,PostCreate,PostCreateUniString)
META_VMT(TYPE_FUNC,ebml_element_vmt,Copy,Copy)
META_END(EBML_ELEMENT_CLASS)
