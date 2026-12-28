// Host-side tests for touch scrolling: the arithmetic (GuiScroll.h) and GuiScrollTouch driven through the real
// InputController and gesture recognizer. Run with `make scroll_test` in test/.
#include "../source/libgui/GuiScroll.h"
#include "../source/libgui/GuiScrollTouch.h"
#include "../source/drivers/Platform.h"
#include <cstdio>

Platform * platform = nullptr; // never read by the code under test

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { checks++; if(!(cond)) { failures++; printf("FAIL %s:%d  %s  ", __FILE__, __LINE__, #cond); printf(__VA_ARGS__); printf("\n"); } } while(0)

static const float DT = 1.0f / 60.0f;

// A list of 100 rows, 10 shown, 30 px apart, with a scrollbar column to its right
struct Rig
{
	InputController c;
	GuiScrollTouch scroll;
	GuiScrollMetrics m;
	int first = 0;
	bool tapped = false;

	Rig(int channel = 0) : c(channel)
	{
		m.rowsTotal = 100; m.rowsVisible = 10; m.rowPitch = 30.0f;
		m.areaLeft = 0; m.areaTop = 0; m.areaRight = 400; m.areaBottom = 300;
		m.trackLeft = 420; m.trackRight = 442; m.trackTop = 20; m.trackHeight = 260; m.thumbHeight = 26;
	}

	// one frame with the finger at (x, y) in the given phase (nullptr: no contact); returns whether the list moved
	bool frame(TouchPhase ph, float x = 0, float y = 0)
	{
		InputPadData d;
		if(ph != TouchPhase::None)
		{
			d.touchCount = 1;
			d.touch[0].phase = ph;
			d.touch[0].x = x;
			d.touch[0].y = y;
		}
		c.update(d, DT);
		tapped |= c.touch().tapped;
		m.firstRow = first;
		int f;
		const bool moved = scroll.update(&c, m, f);
		first = f;
		return moved;
	}
};

int main()
{
	// ---- the arithmetic
	{
		float pos = 5.0f, vel = 400.0f;
		bool alive = true;
		for(int i = 0; i < 600 && alive; i++)
			alive = GuiScroll::Coast(pos, vel, DT, 0.0f, 90.0f, GuiScroll::ROW_FLING_STOP);
		CHECK(!alive && pos == 90.0f && vel == 0.0f, "coasting into the end stops on it: %g", pos);
		pos = 5.0f; vel = 12.0f;
		int frames = 0;
		while(GuiScroll::Coast(pos, vel, DT, 0.0f, 90.0f, GuiScroll::ROW_FLING_STOP) && frames < 6000) frames++;
		CHECK(frames > 20 && frames < 400 && pos > 5.0f && pos < 90.0f, "a gentle fling slows to a stop on its own: %d frames, at %g", frames, pos);

		CHECK(GuiScroll::DragRow(10.0f, 0.0f, 30.0f, 100, 10) == 10.0f, "no travel, no movement");
		CHECK(std::fabs(GuiScroll::DragRow(10.0f, -60.0f, 30.0f, 100, 10) - 12.0f) < 1e-4f, "finger up two rows: two rows on");
		CHECK(GuiScroll::DragRow(2.0f, 300.0f, 30.0f, 100, 10) == 0.0f, "held at the top");
		CHECK(GuiScroll::DragRow(85.0f, -300.0f, 30.0f, 100, 10) == 90.0f, "held at the bottom");
		CHECK(GuiScroll::RowFlingVelocity(-30.0f, 30.0f) > 0.99f && GuiScroll::RowFlingVelocity(-1e6f, 30.0f) == GuiScroll::ROW_FLING_MAX, "fling speed: direction and cap");

		CHECK(GuiScroll::FirstRowForThumb(0, 234, 100, 10) == 0 && GuiScroll::FirstRowForThumb(234, 234, 100, 10) == 90, "thumb ends are the first and last page");
		CHECK(GuiScroll::FirstRowForThumb(117, 234, 100, 10) == 45, "and the middle is the middle");
		CHECK(GuiScroll::ThumbPos(0.0f, 20, 26, 234) == 0 && GuiScroll::ThumbPos(1000.0f, 20, 26, 234) == 234 && GuiScroll::ThumbPos(20.0f + 13.0f + 40.0f, 20, 26, 234) == 40, "thumb under the finger, held to the track");
	}

	// ---- a slow drag moves the rows with the finger, and nothing flings
	{
		Rig r;
		r.first = 20;
		r.frame(TouchPhase::Began, 100, 250);
		bool moved = false;
		float y = 250;
		for(int i = 0; i < 30; i++)
		{
			y -= 3.0f; // 180 px/s: finger up, content up, later rows
			moved |= r.frame(TouchPhase::Moved, 100, y);
		}
		CHECK(moved, "dragging moves the list");
		CHECK(r.first > 20 && r.first <= 20 + 4, "the rows moved with the finger (90 px is 3 rows): %d", r.first);
		for(int i = 0; i < 12; i++) r.frame(TouchPhase::Stationary, 100, y); // a pause before letting go
		const int atRelease = r.first;
		r.frame(TouchPhase::Ended, 100, y);
		for(int i = 0; i < 60; i++) r.frame(TouchPhase::None);
		CHECK(r.first == atRelease, "letting go after a pause leaves it where it is: %d vs %d", r.first, atRelease);
		CHECK(!r.tapped, "a drag is not a tap");
	}

	// ---- a quick flick coasts on after the finger lifts
	{
		Rig r;
		r.first = 20;
		r.frame(TouchPhase::Began, 100, 280);
		float y = 280;
		for(int i = 0; i < 8; i++) { y -= 20.0f; r.frame(TouchPhase::Moved, 100, y); } // 1200 px/s
		r.frame(TouchPhase::Ended, 100, y);
		const int atRelease = r.first;
		int last = r.first, steps = 0;
		bool mono = true;
		for(int i = 0; i < 600; i++)
		{
			r.frame(TouchPhase::None);
			if(r.first < last) mono = false;
			if(r.first != last) steps++;
			last = r.first;
		}
		CHECK(r.first > atRelease + 5, "it carried on after letting go: %d -> %d", atRelease, r.first);
		CHECK(mono && steps > 5, "forward only, over several frames");
		CHECK(r.first <= 90, "and never past the end");
		const int rested = r.first;
		for(int i = 0; i < 120; i++) r.frame(TouchPhase::None);
		CHECK(r.first == rested, "then it is at rest");
	}

	// ---- a finger on a coasting list stops it, and is not a tap
	{
		Rig r;
		r.first = 20;
		r.frame(TouchPhase::Began, 100, 280);
		float y = 280;
		for(int i = 0; i < 8; i++) { y -= 20.0f; r.frame(TouchPhase::Moved, 100, y); }
		r.frame(TouchPhase::Ended, 100, y);
		for(int i = 0; i < 10; i++) r.frame(TouchPhase::None);
		const int before = r.first;
		r.frame(TouchPhase::Began, 100, 150);
		const int caught = r.first;
		for(int i = 0; i < 30; i++) r.frame(TouchPhase::Stationary, 100, 150);
		CHECK(r.first == caught && caught >= before, "put down on it, it stops (%d)", r.first);
		r.tapped = false;
		r.frame(TouchPhase::Ended, 100, 150);
		for(int i = 0; i < 5; i++) r.frame(TouchPhase::None);
		CHECK(!r.tapped, "and that touch does not click what is under it");
		// the next one does
		r.frame(TouchPhase::Began, 100, 150);
		r.frame(TouchPhase::Ended, 100, 150);
		CHECK(r.tapped, "a later tap is a tap");
	}

	// ---- the thumb is held from touch-down, and goes under the finger
	{
		Rig r;
		r.frame(TouchPhase::Began, 430, 20 + 13 + 117); // the middle of the track
		CHECK(r.scroll.thumbHeld(), "held at once");
		CHECK(r.first == 45 && r.scroll.thumbPos() == 117, "the list is already there: first %d, thumb %d", r.first, r.scroll.thumbPos());
		for(int i = 0; i < 20; i++) r.frame(TouchPhase::Moved, 430, 20 + 13 + 117 + (i + 1) * 5);
		CHECK(r.first > 60, "dragging it moves the list: %d", r.first);
		for(int i = 0; i < 40; i++) r.frame(TouchPhase::Moved, 430, 2000);
		CHECK(r.first == 90 && r.scroll.thumbPos() == 234, "past the end of the track it stays on the last page");
		r.frame(TouchPhase::Ended, 430, 2000);
		r.frame(TouchPhase::None);
		CHECK(!r.scroll.thumbHeld() && r.first == 90, "let go, and it stays");
	}

	// ---- touches that are not for the list do nothing
	{
		Rig r;
		r.first = 20;
		r.frame(TouchPhase::Began, 600, 100); // beside it all
		float y = 100;
		for(int i = 0; i < 20; i++) { y += 10; r.frame(TouchPhase::Moved, 600, y); }
		r.frame(TouchPhase::Ended, 600, y);
		for(int i = 0; i < 30; i++) r.frame(TouchPhase::None);
		CHECK(r.first == 20, "a drag outside the list and the bar leaves it alone");

		r.frame(TouchPhase::Began, 100, 100); // sideways
		float x = 100;
		for(int i = 0; i < 20; i++) { x += 10; r.frame(TouchPhase::Moved, x, 100); }
		r.frame(TouchPhase::Ended, x, 100);
		for(int i = 0; i < 30; i++) r.frame(TouchPhase::None);
		CHECK(r.first == 20, "a sideways drag does not scroll it");

		r.frame(TouchPhase::Began, 100, 100); // a tap
		r.frame(TouchPhase::Ended, 100, 100);
		for(int i = 0; i < 10; i++) r.frame(TouchPhase::None);
		CHECK(r.first == 20 && r.tapped, "a tap scrolls nothing and is a tap");
	}

	// ---- a list that fits does not scroll; other channels are not looked at
	{
		Rig r;
		r.m.rowsTotal = 8;
		r.frame(TouchPhase::Began, 100, 250);
		for(int i = 1; i <= 20; i++) r.frame(TouchPhase::Moved, 100, 250 - i * 5.0f);
		CHECK(r.first == 0 && !r.scroll.thumbHeld(), "nothing to scroll");

		Rig other(1);
		other.first = 20;
		other.frame(TouchPhase::Began, 100, 250);
		for(int i = 1; i <= 20; i++) other.frame(TouchPhase::Moved, 100, 250 - i * 5.0f);
		CHECK(other.first == 20, "touch is channel 0's");
	}

	// ---- the stick's pointer gives way to the D-pad at once
	{
		InputController c(0);
		c.setStickPointer(true);
		InputPadData d;
		d.stickX = 1.0f;
		c.update(d, DT);
		CHECK(c.getPadData().validPointer, "the stick shows the pointer");
		d.stickX = 0.0f;
		c.update(d, DT);
		CHECK(c.getPadData().validPointer, "which stays when the stick is let go");
		d.buttons_d = d.buttons_h = INPUT_BTN_RIGHT;
		c.update(d, DT);
		CHECK(!c.getPadData().validPointer && c.right(), "a D-pad press puts it away and still steps");
		d.buttons_d = d.buttons_h = 0;
		c.update(d, DT);
		CHECK(!c.getPadData().validPointer, "and it stays away");
	}

	printf("%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
