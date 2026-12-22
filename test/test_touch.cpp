// Host-side tests for touch: the contact tracker, the gesture recognizer and the InputController's legacy pointer/A view.
// Run with `make touch_test` in test/ (no console toolchain needed).
#include "../source/drivers/InputTouch.h"
#include "../source/drivers/TouchGesture.h"
#include "../source/drivers/InputController.h"
#include "../source/drivers/Platform.h"
#include <cstdio>

Platform * platform = nullptr; // the controller only reads it for the stick pointer, which these tests leave off

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { checks++; if(!(cond)) { failures++; printf("FAIL %s:%d  %s  ", __FILE__, __LINE__, #cond); printf(__VA_ARGS__); printf("\n"); } } while(0)

static const float DT = 1.0f / 60.0f;

static TouchPoint pt(TouchPhase ph, float x, float y, int id = 0)
{
	TouchPoint p;
	p.id = id;
	p.x = x;
	p.y = y;
	p.phase = ph;
	return p;
}

static InputPadData pad(const TouchPoint * p)
{
	InputPadData d;
	if(p)
	{
		d.touchCount = 1;
		d.touch[0] = *p;
	}
	return d;
}

int main()
{
	// ---- mapping onto the canvas
	{
		float x, y;

		// a 16:9 canvas on a 1280x720 panel: it overhangs the panel by 2 pixels on each side
		const ViewTransform wide = ViewTransform::Fit(856, 480, 1280, 720, 16.0f / 9.0f);
		TouchMapToCanvas(640, 360, 1280, 720, wide, x, y);
		CHECK(x == 428 && y == 240, "centre maps to centre: %g,%g", x, y);
		TouchMapToCanvas(-5, 9999, 1280, 720, wide, x, y);
		CHECK(x == 0 && y == 480, "clamped to the canvas: %g,%g", x, y);

		// a 4:3 canvas on the same panel: 160 pixel bars at the sides
		const ViewTransform narrow = ViewTransform::Fit(640, 480, 1280, 720, 16.0f / 9.0f);
		TouchMapToCanvas(640, 360, 1280, 720, narrow, x, y);
		CHECK(x == 320 && y == 240, "centre maps to centre: %g,%g", x, y);
		TouchMapToCanvas(160, 0, 1280, 720, narrow, x, y);
		CHECK(x == 0 && y == 0, "the canvas starts after the bar: %g,%g", x, y);
		TouchMapToCanvas(1270, 360, 1280, 720, narrow, x, y);
		CHECK(x == 640 && y == 240, "a touch on a bar is clamped to the edge: %g,%g", x, y);
	}

	// ---- tracker: one primary finger
	{
		TouchTracker t;
		TouchSample a = { 7, 10, 10 }, b = { 9, 50, 50 };
		TouchSample both[2] = { a, b };

		TouchPoint p = t.update(nullptr, 0);
		CHECK(p.phase == TouchPhase::None, "nothing down: none");
		p = t.update(&a, 1);
		CHECK(p.phase == TouchPhase::Began && p.id == 7, "first contact begins");
		p = t.update(&a, 1);
		CHECK(p.phase == TouchPhase::Stationary, "same place: stationary");
		both[0].x = 20;
		p = t.update(both, 2);
		CHECK(p.phase == TouchPhase::Moved && p.x == 20 && p.id == 7, "a second finger does not take over");
		p = t.update(&b, 1); // the primary lifts, the other stays
		CHECK(p.phase == TouchPhase::Ended && p.x == 20 && p.y == 10, "primary lifts: ended where it was");
		p = t.update(&b, 1);
		CHECK(p.phase == TouchPhase::None, "the remaining finger is ignored while it is down");
		p = t.update(nullptr, 0);
		CHECK(p.phase == TouchPhase::None, "all up");
		p = t.update(&b, 1);
		CHECK(p.phase == TouchPhase::Began && p.id == 9, "then a new touch can begin");
	}

	// ---- recognizer: a tap
	{
		TouchRecognizer r;
		r.update(nullptr, DT);
		TouchPoint p = pt(TouchPhase::Began, 100, 100);
		r.update(&p, DT);
		CHECK(r.gesture().began && r.gesture().active && !r.gesture().dragging, "began");
		CHECK(r.gesture().pointerShown && r.gesture().pointerX == 100, "finger down: pointer shown");
		CHECK(!r.gesture().tapped, "no click on touch-down");

		p = pt(TouchPhase::Moved, 104, 103);
		r.update(&p, DT);
		CHECK(!r.gesture().dragging && r.gesture().pointerShown, "within the slop: still pending");

		p = pt(TouchPhase::Ended, 104, 103);
		r.update(&p, DT);
		const TouchGesture & g = r.gesture();
		CHECK(g.tapped && g.ended && !g.dragEnded && !g.active, "lift without drag: a tap");
		CHECK(g.pointerShown && g.pointerX == 104 && g.pointerY == 103, "pointer at the lift position on the tap frame");

		r.update(nullptr, DT);
		CHECK(r.gesture().tapReleased && !r.gesture().tapped && r.gesture().pointerShown && r.gesture().pointerX == 104, "next frame: A released, pointer still there");
		r.update(nullptr, DT);
		CHECK(!r.gesture().tapReleased && !r.gesture().pointerShown && r.gesture().pointerLost, "then it goes, and says so");
		r.update(nullptr, DT);
		CHECK(!r.gesture().pointerLost, "pointerLost is one frame");
	}

	// ---- recognizer: a drag, with a claim and a release velocity
	{
		TouchRecognizer r;
		TouchPoint p = pt(TouchPhase::Began, 100, 200);
		r.update(&p, DT);
		float x = 100;
		bool began = false;
		for(int i = 0; i < 6; i++)
		{
			x += 4; // 240 px/s
			p = pt(TouchPhase::Moved, x, 200);
			r.update(&p, DT);
			if(r.gesture().dragBegan)
				began = true;
		}
		const TouchGesture & g = r.gesture();
		CHECK(began && g.dragging, "moving past the slop begins a drag");
		CHECK(g.dragHorizontal, "mostly sideways");
		CHECK(!g.pointerShown && g.pointerLost == false, "the pointer is already hidden by now");
		CHECK(g.dragOriginX > 100 && g.dragOriginX <= 116, "drag origin is where the slop was crossed: %g", g.dragOriginX);

		int a = 0, b = 0;
		CHECK(!r.claimDrag(&a, false, true), "a vertical-only element cannot take a horizontal drag");
		CHECK(r.claimDrag(&a, true, false), "a horizontal element takes it");
		CHECK(!r.claimDrag(&b, true, true), "and nobody else does");
		CHECK(r.claimDrag(&a, true, false) && r.gesture().owner == &a, "the owner keeps asking true");

		p = pt(TouchPhase::Ended, x + 4, 200);
		r.update(&p, DT);
		CHECK(g.dragEnded && g.ended && !g.tapped, "a drag ends as a drag, never a tap");
		CHECK(g.owner == &a, "the owner still has it on the frame it ends");
		CHECK(g.vx > 200 && g.vx < 280 && std::fabs(g.vy) < 1.0f, "release velocity is about 240 px/s: %g", g.vx);

		r.update(nullptr, DT);
		CHECK(g.owner == nullptr && !g.dragging && g.vx == 0.0f, "everything is let go the frame after");
	}

	// ---- a pause before lifting leaves no fling
	{
		TouchRecognizer r;
		TouchPoint p = pt(TouchPhase::Began, 50, 50);
		r.update(&p, DT);
		for(int i = 0; i < 5; i++) { p = pt(TouchPhase::Moved, 50 + (i + 1) * 10, 50); r.update(&p, DT); }
		for(int i = 0; i < 10; i++) { p = pt(TouchPhase::Stationary, 100, 50); r.update(&p, DT); }
		p = pt(TouchPhase::Ended, 100, 50);
		r.update(&p, DT);
		CHECK(std::fabs(r.gesture().vx) < 1.0f, "stopped before lifting: no velocity (%g)", r.gesture().vx);
	}

	// ---- a driver that stops reporting a contact cancels it
	{
		TouchRecognizer r;
		TouchPoint p = pt(TouchPhase::Began, 10, 10);
		r.update(&p, DT);
		r.update(nullptr, DT);
		CHECK(r.gesture().ended && !r.gesture().tapped && !r.gesture().active && r.gesture().pointerLost, "lost contact: ended, not a tap");
		p = pt(TouchPhase::Began, 10, 10);
		r.update(&p, DT);
		p = pt(TouchPhase::Cancelled, 10, 10);
		r.update(&p, DT);
		CHECK(!r.gesture().tapped && r.gesture().ended, "cancelled is not a tap");
	}

	// ---- the controller's legacy view: a pointer and an A button
	{
		InputController c(0);
		TouchPoint p = pt(TouchPhase::Began, 300, 200);
		InputPadData d = pad(&p);
		c.update(d, DT);
		CHECK(c.getPadData().validPointer && c.getPadData().isTouch && c.getPadData().cursor_x == 300, "finger down: a pointer");
		CHECK(!(c.getPadData().buttons_d & INPUT_BTN_A) && !(c.getPadData().buttons_h & INPUT_BTN_A), "but no A");

		p = pt(TouchPhase::Ended, 300, 200);
		d = pad(&p);
		c.update(d, DT);
		CHECK((c.getPadData().buttons_d & INPUT_BTN_A) && (c.getPadData().buttons_h & INPUT_BTN_A), "A goes down when the tap lifts");
		CHECK(c.getPadData().validPointer && c.getPadData().cursor_x == 300, "with the pointer at the tap");
		c.update(InputPadData(), DT);
		CHECK((c.getPadData().buttons_r & INPUT_BTN_A) && !(c.getPadData().buttons_h & INPUT_BTN_A) && c.getPadData().validPointer, "A is released next frame");
		c.update(InputPadData(), DT);
		CHECK(!c.getPadData().validPointer && !c.getPadData().buttons_r, "and then it is gone");

		// a swipe never clicks and never shows a pointer once it is a drag
		p = pt(TouchPhase::Began, 100, 100);
		c.update(pad(&p), DT);
		bool everA = false, pointerAfterDrag = false;
		for(int i = 1; i <= 8; i++)
		{
			p = pt(TouchPhase::Moved, 100 + i * 10, 100);
			c.update(pad(&p), DT);
			everA |= (c.getPadData().buttons_d & INPUT_BTN_A) != 0;
			if(c.touch().dragging && c.getPadData().validPointer)
				pointerAfterDrag = true;
		}
		p = pt(TouchPhase::Ended, 180, 100);
		c.update(pad(&p), DT);
		everA |= (c.getPadData().buttons_d & INPUT_BTN_A) != 0;
		c.update(InputPadData(), DT);
		everA |= (c.getPadData().buttons_d & INPUT_BTN_A) != 0;
		CHECK(!everA, "a swipe does not click");
		CHECK(!pointerAfterDrag, "a drag hides the pointer");

		// a sideways Wiimote's primary button is 2
		c.setSideways(true);
		p = pt(TouchPhase::Began, 5, 5);
		c.update(pad(&p), DT);
		p = pt(TouchPhase::Ended, 5, 5);
		c.update(pad(&p), DT);
		CHECK((c.getPadData().buttons_d & INPUT_BTN_A) && (c.getPadData().buttons_d & INPUT_BTN_2), "sideways: the tap is A and 2");
	}

	printf("%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
