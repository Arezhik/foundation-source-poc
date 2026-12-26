/* Issue #5: Node_RemoveNotify from inside its own callback must not crash,
   and a later listener must still run (the in-use sentinel is cleared). */
#include <corec/node/node.h>
#include <corec/str/str.h>

#include <stdio.h>

void DebugMessage(const tchar_t* Msg,...)
{
    va_list Args;
    tchar_t Buffer[1024];

    va_start(Args,Msg);
    vstprintf_s(Buffer,TSIZEOF(Buffer), Msg, Args);
    va_end(Args);
    tcscat_s(Buffer,TSIZEOF(Buffer),T("\r\n"));

#ifdef UNICODE
    fprintf(stderr, "%ls", Buffer);
#else
    fprintf(stderr, "%s", Buffer);
#endif
}

enum { NOTIFY_ID = 1 };

static err_t notify_remove_self(void* Referer, nodeevt* Evt)
{
    int* Hits = (int*)Referer;

    *Hits += 1;
    Node_RemoveNotify(Evt->Node, Evt->Id, notify_remove_self, Referer);
    return ERR_NONE;
}

static err_t notify_count(void* Referer, nodeevt* Evt)
{
    int* Hits = (int*)Referer;

    (void)Evt;
    *Hits += 1;
    return ERR_NONE;
}

static int fail(const char* Msg)
{
    fprintf(stderr, "%s\n", Msg);
    return 1;
}

static int test_notify_without_listener(void)
{
    nodecontext Context;
    node* Node;

    NodeContext_Init(&Context,NULL,NULL,NULL);
    Node = NodeCreate(&Context,NODE_CLASS);
    if (!Node)
    {
        NodeContext_Done(&Context);
        return fail("NodeCreate failed");
    }

    if (Node_Notify(Node, NOTIFY_ID))
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("Node_Notify reported listeners when none were registered");
    }

    NodeDelete(Node);
    NodeContext_Done(&Context);
    return 0;
}

static int test_remove_self_then_second(void)
{
    nodecontext Context;
    node* Node;
    int self_hits = 0;
    int second_hits = 0;

    NodeContext_Init(&Context,NULL,NULL,NULL);
    Node = NodeCreate(&Context,NODE_CLASS);
    if (!Node)
    {
        NodeContext_Done(&Context);
        return fail("NodeCreate failed");
    }

    Node_AddNotify(Node, NOTIFY_ID, notify_remove_self, &self_hits);
    if (!Node_Notify(Node, NOTIFY_ID))
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("Node_Notify did not run the self-removing listener");
    }
    if (self_hits != 1)
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("self-removing listener did not run once");
    }

    Node_AddNotify(Node, NOTIFY_ID, notify_count, &second_hits);
    if (!Node_Notify(Node, NOTIFY_ID))
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("Node_Notify did not run after a new listener was added");
    }
    if (second_hits != 1 || self_hits != 1)
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("second listener did not run after self-removal");
    }

    NodeDelete(Node);
    NodeContext_Done(&Context);
    return 0;
}

typedef struct reenter_state
{
    int Hits;
    int NestedOk;
} reenter_state;

static err_t notify_reenter(void* Referer, nodeevt* Evt)
{
    reenter_state* State = (reenter_state*)Referer;

    State->Hits += 1;
    if (State->Hits == 1)
        State->NestedOk = Node_Notify(Evt->Node, Evt->Id) ? 1 : 0;
    return ERR_NONE;
}

static int test_reenter_ignored_then_marker_cleared(void)
{
    nodecontext Context;
    node* Node;
    reenter_state State;

    State.Hits = 0;
    State.NestedOk = 0;

    NodeContext_Init(&Context,NULL,NULL,NULL);
    Node = NodeCreate(&Context,NODE_CLASS);
    if (!Node)
    {
        NodeContext_Done(&Context);
        return fail("NodeCreate failed");
    }

    Node_AddNotify(Node, NOTIFY_ID, notify_reenter, &State);
    if (!Node_Notify(Node, NOTIFY_ID))
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("Node_Notify did not run the re-entrant listener");
    }
    if (State.Hits != 1)
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("re-entrant Node_Notify ran the listener again");
    }
    if (!State.NestedOk)
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("re-entrant Node_Notify reported no listeners");
    }

    if (!Node_Notify(Node, NOTIFY_ID))
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("Node_Notify did not run after the in-use marker was cleared");
    }
    if (State.Hits != 2)
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("in-use marker was not cleared after Node_Notify");
    }

    NodeDelete(Node);
    NodeContext_Done(&Context);
    return 0;
}

static int test_remove_first_keeps_second(void)
{
    nodecontext Context;
    node* Node;
    int remover_hits = 0;
    int keeper_hits = 0;

    NodeContext_Init(&Context,NULL,NULL,NULL);
    Node = NodeCreate(&Context,NODE_CLASS);
    if (!Node)
    {
        NodeContext_Done(&Context);
        return fail("NodeCreate failed");
    }

    /* AddNotify inserts at the front, so the remover runs first. */
    Node_AddNotify(Node, NOTIFY_ID, notify_count, &keeper_hits);
    Node_AddNotify(Node, NOTIFY_ID, notify_remove_self, &remover_hits);

    if (!Node_Notify(Node, NOTIFY_ID))
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("Node_Notify did not run two listeners");
    }
    if (remover_hits != 1 || keeper_hits != 1)
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("keeper did not run in the same Node_Notify as the remover");
    }

    if (!Node_Notify(Node, NOTIFY_ID))
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("later Node_Notify did not reach the remaining listener");
    }
    if (remover_hits != 1 || keeper_hits != 2)
    {
        NodeDelete(Node);
        NodeContext_Done(&Context);
        return fail("removed listener ran again, or the keeper was dropped");
    }

    NodeDelete(Node);
    NodeContext_Done(&Context);
    return 0;
}

/* Deleting a node with a listener must run NODE_DELETING, then free the
   notify record. DataFree no longer tests the NodeData_Data pointer. */
static int test_delete_with_registered_listener(void)
{
    nodecontext Context;
    node* Node;
    int hits = 0;

    NodeContext_Init(&Context,NULL,NULL,NULL);
    Node = NodeCreate(&Context,NODE_CLASS);
    if (!Node)
    {
        NodeContext_Done(&Context);
        return fail("NodeCreate failed");
    }

    Node_AddNotify(Node, NODE_DELETING, notify_count, &hits);
    NodeDelete(Node);
    if (hits != 1)
    {
        NodeContext_Done(&Context);
        return fail("NODE_DELETING listener did not run once");
    }

    NodeContext_Done(&Context);
    return 0;
}

int main(int UNUSED_PARAM(argc),char** UNUSED_PARAM(argv))
{
    int result;

    result = test_notify_without_listener();
    if (result)
        return result;
    result = test_remove_self_then_second();
    if (result)
        return result;
    result = test_reenter_ignored_then_marker_cleared();
    if (result)
        return result;
    result = test_remove_first_keeps_second();
    if (result)
        return result;
    result = test_delete_with_registered_listener();
    if (result)
        return result;
    return 0;
}
