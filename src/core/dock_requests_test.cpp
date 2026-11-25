/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_requests.hpp"

#include "dock_testing.hpp"
#include "frame.hpp"
#include "testing.hpp"

namespace {

/* Spy — что дошло до дока. */
struct Spy {
	int views = 0;
	std::string once;
	std::string cue;
	float volume = -1.0F;

	overlay::dock::DockHandlers handlers()
	{
		overlay::dock::DockHandlers given;

		given.view = [this](const overlay::dock::View &) {
			views++;
		};
		given.ack = [this](const overlay::dock::Ack &ack) {
			once = ack.once;
		};
		given.cue = [this](const overlay::dock::Cue &given_cue) {
			cue = given_cue.name;
			volume = given_cue.volume;
		};

		return given;
	}
};

overlay::Answer run(const char *type, const std::string &data, Spy &spy)
{
	return overlay::dock::handle_request({type, data}, spy.handlers());
}

} // namespace

OVERLAY_TEST(GoodViewReachesTheDock)
{
	Spy spy;
	overlay::Answer answer = run("OverlayDockView", overlay::dock::testing::full_view(), spy);

	CHECK(answer.code == overlay::SUCCESS_CODE);
	CHECK(answer.data == "{}");
	CHECK(spy.views == 1);
}

OVERLAY_TEST(ViewOverALimitIsRefusedAndNotDrawn)
{
	Spy spy;
	overlay::Answer answer =
		run("OverlayDockView", overlay::dock::testing::full_view() + std::string(70000, ' '), spy);

	CHECK(answer.code == overlay::LIMIT_CODE);
	CHECK(answer.comment == "the view is over 64 KiB");
	CHECK(spy.views == 0);
}

OVERLAY_TEST(AckReachesTheDock)
{
	Spy spy;

	CHECK(run("OverlayDockAck", R"({"once":"k1","ok":true})", spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.once == "k1");
	CHECK(run("OverlayDockAck", R"({"ok":true})", spy).code == overlay::LIMIT_CODE);
}

OVERLAY_TEST(CueReachesTheDock)
{
	Spy spy;

	CHECK(run("OverlayDockCue", R"({"cue":"dock-hub","volume":0.5})", spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.cue == "dock-hub");
	CHECK(spy.volume == 0.5F);
	CHECK(run("OverlayDockCue", R"({"cue":"alarm"})", spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayDockCue", R"({"cue":"dock-health","volume":2})", spy).code == overlay::LIMIT_CODE);
	CHECK(spy.cue == "dock-hub");
}

OVERLAY_TEST(DockRequestsAreThree)
{
	CHECK(overlay::dock::request_names().size() == 3);
	CHECK(overlay::dock::is_dock_request("OverlayDockAck"));
	CHECK(!overlay::dock::is_dock_request("OverlayDock"));
}
