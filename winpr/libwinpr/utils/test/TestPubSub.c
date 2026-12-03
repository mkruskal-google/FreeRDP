
#include <winpr/crt.h>
#include <winpr/thread.h>
#include <winpr/collections.h>

DEFINE_EVENT_BEGIN(MouseMotion)
int x;
int y;
DEFINE_EVENT_END(MouseMotion)

DEFINE_EVENT_BEGIN(MouseButton)
int x;
int y;
int flags;
int button;
DEFINE_EVENT_END(MouseButton)

typedef struct
{
	wPubSub* pubSub;
	int motionCount;
	int motion2Count;
	int genericCount;
	int buttonCount;
	int reentrantCount;
	int lastX;
	int lastY;
	int lastFlags;
	int lastButton;
} TestPubSubContext;

static void MouseMotionEventHandler(void* context, const MouseMotionEventArgs* e)
{
	TestPubSubContext* ctx = (TestPubSubContext*)context;
	printf("MouseMotionEvent: x: %d y: %d\n", e->x, e->y);
	if (ctx)
	{
		ctx->motionCount++;
		ctx->lastX = e->x;
		ctx->lastY = e->y;
	}
}

static void MouseMotionEventHandler2(void* context, const MouseMotionEventArgs* e)
{
	TestPubSubContext* ctx = (TestPubSubContext*)context;
	if (ctx)
	{
		ctx->motion2Count++;
		ctx->lastX = e->x;
		ctx->lastY = e->y;
	}
}

static void ReentrantGrowEventHandler(void* context, const MouseMotionEventArgs* e)
{
	TestPubSubContext* ctx = (TestPubSubContext*)context;
	WINPR_UNUSED(e);
	if (ctx && ctx->pubSub)
	{
		wEventType extraEvents[70] = WINPR_C_ARRAY_INIT;
		for (size_t i = 0; i < ARRAYSIZE(extraEvents); i++)
			extraEvents[i].EventName = "ReentrantExtraEvent";

		PubSub_AddEventTypes(ctx->pubSub, extraEvents, ARRAYSIZE(extraEvents));
		ctx->reentrantCount++;
	}
}

static void GenericEventHandler(void* context, const wEventArgs* e)
{
	TestPubSubContext* ctx = (TestPubSubContext*)context;
	WINPR_UNUSED(e);
	if (ctx)
		ctx->genericCount++;
}

static void MouseButtonEventHandler(void* context, const MouseButtonEventArgs* e)
{
	TestPubSubContext* ctx = (TestPubSubContext*)context;
	printf("MouseButtonEvent: x: %d y: %d flags: %d button: %d\n", e->x, e->y, e->flags, e->button);
	if (ctx)
	{
		ctx->buttonCount++;
		ctx->lastX = e->x;
		ctx->lastY = e->y;
		ctx->lastFlags = e->flags;
		ctx->lastButton = e->button;
	}
}

static wEventType Node_Events[] = { DEFINE_EVENT_ENTRY(MouseMotion),
	                                DEFINE_EVENT_ENTRY(MouseButton) };

#define NODE_EVENT_COUNT (sizeof(Node_Events) / sizeof(wEventType))

int TestPubSub(int argc, char* argv[])
{
	int rc = -1;
	wPubSub* node = nullptr;
	TestPubSubContext ctx = WINPR_C_ARRAY_INIT;

	WINPR_UNUSED(argc);
	WINPR_UNUSED(argv);

	node = PubSub_New(TRUE);
	if (!node)
		return -1;

	PubSub_AddEventTypes(node, Node_Events, NODE_EVENT_COUNT);

	if (PubSub_SubscribeMouseMotion(node, MouseMotionEventHandler) < 0)
		goto fail;
	if (PubSub_SubscribeMouseButton(node, MouseButtonEventHandler) < 0)
		goto fail;

	/* Call Event Handler */
	{
		MouseMotionEventArgs e = WINPR_C_ARRAY_INIT;

		EventArgsInit(&e, "TestPubSub");
		e.x = 64;
		e.y = 128;

		if (PubSub_OnMouseMotion(node, &ctx, &e) != 1)
			goto fail;
		if ((ctx.motionCount != 1) || (ctx.lastX != 64) || (ctx.lastY != 128))
			goto fail;

		/* Direct generic PubSub_OnEvent dispatch to typed handler */
		if (PubSub_OnEvent(node, "MouseMotion", &ctx, &e.e) != 1)
			goto fail;
		if (ctx.motionCount != 2)
			goto fail;
	}

	{
		MouseButtonEventArgs e = WINPR_C_ARRAY_INIT;

		EventArgsInit(&e, "TestPubSub");
		e.x = 23;
		e.y = 56;
		e.flags = 7;
		e.button = 1;

		if (PubSub_OnMouseButton(node, &ctx, &e) != 1)
			goto fail;
		if ((ctx.buttonCount != 1) || (ctx.lastX != 23) || (ctx.lastY != 56) ||
		    (ctx.lastFlags != 7) || (ctx.lastButton != 1))
			goto fail;
	}

	/* Mix generic pEventHandler and multiple typed handlers, then unsubscribe in-order */
	if (PubSub_Subscribe(node, "MouseMotion", GenericEventHandler) < 0)
		goto fail;
	if (PubSub_SubscribeMouseMotion(node, MouseMotionEventHandler2) < 0)
		goto fail;

	{
		MouseMotionEventArgs e = WINPR_C_ARRAY_INIT;
		EventArgsInit(&e, "TestPubSub");
		e.x = 10;
		e.y = 20;

		if (PubSub_OnMouseMotion(node, &ctx, &e) != 3)
			goto fail;
		if ((ctx.motionCount != 3) || (ctx.genericCount != 1) || (ctx.motion2Count != 1))
			goto fail;

		/* Unsubscribe first typed handler and verify remaining generic + typed handlers stay
		 * aligned */
		if (PubSub_UnsubscribeMouseMotion(node, MouseMotionEventHandler) != 1)
			goto fail;
		if (PubSub_OnMouseMotion(node, &ctx, &e) != 2)
			goto fail;
		if ((ctx.motionCount != 3) || (ctx.genericCount != 2) || (ctx.motion2Count != 2))
			goto fail;

		/* Unsubscribe generic handler and verify remaining typed handler still invokes cleanly */
		if (PubSub_Unsubscribe(node, "MouseMotion", GenericEventHandler) != 1)
			goto fail;
		if (PubSub_OnMouseMotion(node, &ctx, &e) != 1)
			goto fail;
		if ((ctx.motionCount != 3) || (ctx.genericCount != 2) || (ctx.motion2Count != 3))
			goto fail;

		/* Subscribe duplicate typed handler twice and verify unsubscribe removes both */
		if (PubSub_SubscribeMouseMotion(node, MouseMotionEventHandler2) < 0)
			goto fail;
		if (PubSub_OnMouseMotion(node, &ctx, &e) != 2)
			goto fail;
		if (ctx.motion2Count != 5)
			goto fail;
		if (PubSub_UnsubscribeMouseMotion(node, MouseMotionEventHandler2) != 1)
			goto fail;
		if (PubSub_OnMouseMotion(node, &ctx, &e) != 0)
			goto fail;
	}

	/* Exercise invalid arguments and nullptr handler edge cases */
	{
		const pMouseMotionEventHandler validHandler = MouseMotionEventHandler;
		if (PubSub_SubscribeEx(node, "MouseMotion", nullptr, sizeof(pEventHandler), nullptr) >= 0)
			goto fail;
		if (PubSub_SubscribeEx(node, "MouseMotion", (const void*)&validHandler, 0, nullptr) >= 0)
			goto fail;
		if (PubSub_UnsubscribeEx(node, "MouseMotion", nullptr, sizeof(pEventHandler)) >= 0)
			goto fail;
		if (PubSub_UnsubscribeEx(node, "MouseMotion", (const void*)&validHandler, 0) >= 0)
			goto fail;

		if (PubSub_SubscribeMouseMotion(node, nullptr) < 0)
			goto fail;
		MouseMotionEventArgs e = WINPR_C_ARRAY_INIT;
		EventArgsInit(&e, "TestPubSub");
		if (PubSub_OnMouseMotion(node, &ctx, &e) != 0)
			goto fail;
		if (PubSub_UnsubscribeMouseMotion(node, nullptr) != 1)
			goto fail;
	}

	/* Exercise MAX_EVENT_HANDLERS capacity, overflow rejection, and slot 0 / 31 removal */
	{
		if (PubSub_SubscribeMouseMotion(node, MouseMotionEventHandler) < 0)
			goto fail;
		for (size_t i = 1; i < MAX_EVENT_HANDLERS - 1; i++)
		{
			if (PubSub_Subscribe(node, "MouseMotion", GenericEventHandler) < 0)
				goto fail;
		}
		if (PubSub_SubscribeMouseMotion(node, MouseMotionEventHandler2) < 0)
			goto fail;
		if (PubSub_SubscribeMouseMotion(node, MouseMotionEventHandler2) >= 0)
			goto fail;

		if (PubSub_UnsubscribeMouseMotion(node, MouseMotionEventHandler2) != 1)
			goto fail;
		if (PubSub_UnsubscribeMouseMotion(node, MouseMotionEventHandler) != 1)
			goto fail;
		if (PubSub_Unsubscribe(node, "MouseMotion", GenericEventHandler) != 1)
			goto fail;

		wEventType* motionEv = PubSub_FindEventType(node, "MouseMotion");
		if (!motionEv || (motionEv->EventHandlerCount != 0) ||
		    (motionEv->EventHandlers[0] != nullptr) ||
		    (motionEv->EventHandlers[MAX_EVENT_HANDLERS - 1] != nullptr))
			goto fail;
	}

	/* Exercise re-entrant table growth (> initial 64 capacity) inside a callback */
	{
		ctx.pubSub = node;
		if (PubSub_SubscribeMouseMotion(node, ReentrantGrowEventHandler) < 0)
			goto fail;
		if (PubSub_SubscribeMouseMotion(node, MouseMotionEventHandler) < 0)
			goto fail;

		MouseMotionEventArgs e = WINPR_C_ARRAY_INIT;
		EventArgsInit(&e, "TestPubSub");
		e.x = 99;
		e.y = 77;
		if (PubSub_OnMouseMotion(node, &ctx, &e) != 2)
			goto fail;
		if ((ctx.reentrantCount != 1) || (ctx.motionCount != 4) || (ctx.lastX != 99) ||
		    (ctx.lastY != 77))
			goto fail;
	}

	/* Exercise unsynchronized PubSub_New(FALSE) */
	{
		wPubSub* unsync = PubSub_New(FALSE);
		if (!unsync)
			goto fail;
		PubSub_AddEventTypes(unsync, Node_Events, NODE_EVENT_COUNT);
		if (PubSub_SubscribeMouseMotion(unsync, MouseMotionEventHandler) < 0)
		{
			PubSub_Free(unsync);
			goto fail;
		}
		MouseMotionEventArgs e = WINPR_C_ARRAY_INIT;
		EventArgsInit(&e, "TestPubSub");
		e.x = 5;
		e.y = 6;
		const int dispatched = PubSub_OnMouseMotion(unsync, &ctx, &e);
		const int unsub = PubSub_UnsubscribeMouseMotion(unsync, MouseMotionEventHandler);
		PubSub_Free(unsync);
		if ((dispatched != 1) || (unsub != 1) || (ctx.motionCount != 5) || (ctx.lastX != 5) ||
		    (ctx.lastY != 6))
			goto fail;
	}

	rc = 0;
fail:
	PubSub_Free(node);

	return rc;
}
