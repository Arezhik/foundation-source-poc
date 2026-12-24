/*****************************************************************************
 *
 * Copyright (c) 2008-2010, CoreCodec, Inc.
 * SPDX-License-Identifier: BSD-3-Clause
 *
 ****************************************************************************/

#include "node.h"
#include <corec/str/str.h>

static NOINLINE err_t SetParent(nodetree* p,nodetree* Parent,nodetree* Before)
{
    err_t Result = ERR_NONE;

    assert(!Before || Before->Parent == Parent); // make sure Before is in the right tree

	if (p!=Before && (p->Parent != Parent || p->Next != Before))
    {
	    if (p->Parent)
            VMT_FUNC(p->Parent,nodetree_vmt)->RemoveChild(p->Parent,p);

	    if (Parent)
            Result = VMT_FUNC(Parent,nodetree_vmt)->AddChild(Parent,p,Before);
        assert(p->Next != p);
    }
    return Result;
}

/* nodetree_vmt::SetParent is err_t (*)(void *, void *, void *).
 * SetParent stays nodetree * because NodeTree_Clear calls it directly. */
static err_t SetParentNode(void* p, void* Parent, void* Before)
{
    return SetParent((nodetree*)p, (nodetree*)Parent, (nodetree*)Before);
}

nodetree* NodeTree_DetachAndRelease(void* p)
{
    nodetree* Next = NodeTree_Next(p);
    NodeTree_SetParent(p,NULL,NULL);
    Node_Release(p);
    return Next;
}

void NodeTree_Clear(nodetree* p)
{
	while (p->Children)
    	NodeTree_DetachAndRelease(p->Children);

	SetParent(p,NULL,NULL);
}

/* CallDelete invokes this as void (*)(node*). NodeTree_Clear stays nodetree*
 * because callers pass that type directly. */
static void NodeTree_ClearNode(node* p)
{
    NodeTree_Clear((nodetree*)p);
}

static err_t AddChild(nodetree* p,nodetree* Child, nodetree* Before)
{
    nodetree** i;

    for (i=&p->Children;*i;i=&(*i)->Next)
        if (*i == Before)
            break;

    Child->Parent = p;
    Child->Next = Before;
    *i = Child;

    return ERR_NONE;
}

/* nodetree_vmt::AddChild is err_t (*)(void *, void *, void *).
 * AddChild stays nodetree * because NodeTree_MoveBefore calls it directly. */
static err_t AddChildNode(void* p, void* Child, void* Before)
{
    return AddChild((nodetree*)p, (nodetree*)Child, (nodetree*)Before);
}

static void RemoveChild(nodetree* p,nodetree* Child)
{
	nodetree** i;

	for (i=&p->Children;*i;i=&(*i)->Next)
		if (*i==Child)
		{
			*i=Child->Next;
			break;
		}

	Child->Next = NULL;
    Child->Parent = NULL;
}

/* nodetree_vmt::RemoveChild is void (*)(void *, void *).
 * RemoveChild stays nodetree * because NodeTree_MoveBefore calls it directly. */
static void RemoveChildNode(void* p, void* Child)
{
    RemoveChild((nodetree*)p, (nodetree*)Child);
}

void NodeTree_MoveBefore(void* p, void* Before)
{
    if (p != Before)
    {
        nodetree* Parent;
        Parent = NodeTree_Parent(p);
        RemoveChild(Parent,p);
        AddChild(Parent,p,Before);
    }
}

nodetree* NodeTree_ChildByName(const void* p,const tchar_t* Name, fourcc_t Class, bool_t Recursive)
{
    if (p && Name && Name[0])
    {
        nodetree* i;
        for (i=NodeTree_Children(p);i;i=NodeTree_Next(i))
            if (Node_IsPartOf(i,Class))
            {
                const tchar_t* s = (const tchar_t*)Node_GetData((node*)i,NODE_ID,TYPE_STRING);
                if (s && tcsisame_ascii(s,Name))
                    return i;
            }

        if (Recursive)
        {
            nodetree* j;
            for (i=NodeTree_Children(p);i;i=NodeTree_Next(i))
                if ((j = NodeTree_ChildByName(i,Name,Class,1))!=NULL)
                    return j;
        }
    }
    return NULL;
}

NOINLINE nodetree* NodeTree_CreateChild(void* p, const tchar_t* Name, fourcc_t ClassId, void* Before)
{
    nodetree* Child = (nodetree*)NodeCreate(p,ClassId);
    if (Child)
    {
        NodeTree_SetParent(Child,p,Before);
        if (Name && Name[0])
            Node_SetData((node*)Child,NODE_ID,TYPE_STRING,Name);
    }
    return Child;
}

NOINLINE nodetree* NodeTree_ChildByClass(const void *p, fourcc_t Class)
{
    if (Node_IsPartOf(p,Class))
        return (nodetree*)p;
    for (p=NodeTree_Children(p);p;p=NodeTree_Next(p))
    {
        nodetree *Result = NodeTree_ChildByClass(p,Class);
        if (Result)
            return Result;
    }
    return NULL;
}

/* nodetree_vmt::FindChild is nodetree *(*)(void *, const tchar_t *). */
static nodetree* FindChild(void* p, const tchar_t* Name)
{
    nodetree* Result;
    for (p=NodeTree_Children(p);p;p=NodeTree_Next(p))
    {
        const tchar_t* s = Node_GetData((node*)p,NODE_ID,TYPE_STRING);
        if (s)
        {
            if (tcsisame_ascii(Name,s))
                return p;
        }
        else
        if ((Result = NodeTree_FindChild(p,Name))!=NULL)
            return Result;
    }
    return NULL;
}

/* nodetree_vmt::AddData is nodetree *(*)(void *, const tchar_t *, dataflags). */
static nodetree* AddData(void* UNUSED_PARAM(i), const tchar_t* UNUSED_PARAM(Token), dataflags UNUSED_PARAM(Flags))
{
    return NULL;
}

META_START(NodeTree_Class,NODETREE_CLASS)
META_CLASS(VMT_SIZE,sizeof(nodetree_vmt))
META_CLASS(SIZE,sizeof(nodetree))
META_CLASS(DELETE,NodeTree_ClearNode)
META_PARAM(NAME,NODETREE_PARENT,T("Parent"))
META_PARAM(TYPE,NODETREE_PARENT,TYPE_NODE|TFLAG_DEFAULT|TFLAG_RDONLY)
META_DATA_RDONLY(TYPE_NODE,NODETREE_PARENT,nodetree,Parent)
META_PARAM(NAME,NODETREE_NEXT,T("Next"))
META_PARAM(TYPE,NODETREE_NEXT,TYPE_NODE|TFLAG_DEFAULT|TFLAG_RDONLY)
META_DATA_RDONLY(TYPE_NODE,NODETREE_NEXT,nodetree,Next)
META_VMT(TYPE_FUNC,nodetree_vmt,SetParent,SetParentNode)
META_VMT(TYPE_FUNC,nodetree_vmt,AddChild,AddChildNode)
META_VMT(TYPE_FUNC,nodetree_vmt,RemoveChild,RemoveChildNode)
META_VMT(TYPE_FUNC,nodetree_vmt,AddData,AddData)
META_VMT(TYPE_FUNC,nodetree_vmt,FindChild,FindChild)
META_END(NODE_CLASS)
