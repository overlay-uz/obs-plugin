/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "backoff.hpp"

#include "testing.hpp"

namespace {

using overlay::Clock;
using overlay::Milliseconds;

const Clock::time_point START = Clock::time_point(Milliseconds(1000000));

/* plan_for — следующий шаг после кода закрытия; случайное число — верхняя граница разброса. */
overlay::Redial plan_for(int close_code, overlay::Backoff &backoff)
{
	overlay::RedialInput input;

	input.close_code = close_code;
	input.now = START;
	input.random = [](Milliseconds limit) {
		return limit;
	};

	return overlay::plan_redial(input, backoff);
}

/* zero_jitter — то же, но разброс выпал нулём. */
overlay::Redial zero_jitter(int close_code, overlay::Backoff &backoff)
{
	overlay::RedialInput input;

	input.close_code = close_code;
	input.now = START;
	input.random = [](Milliseconds) {
		return Milliseconds(0);
	};

	return overlay::plan_redial(input, backoff);
}

} // namespace

OVERLAY_TEST(BackoffDoublesUpToThirtySeconds)
{
	overlay::Backoff backoff;
	long expected[] = {1000, 2000, 4000, 8000, 16000, 30000, 30000};

	for (long wait : expected) {
		CHECK(backoff.next(START).count() == wait);
	}
}

OVERLAY_TEST(BackoffResetsAfterTenStableSeconds)
{
	overlay::Backoff backoff;

	backoff.next(START);
	backoff.next(START);
	backoff.next(START);
	backoff.opened(START);

	CHECK(backoff.next(START + Milliseconds(10000)).count() == 1000);
}

OVERLAY_TEST(BackoffKeepsGrowingAfterAShortConnection)
{
	overlay::Backoff backoff;

	backoff.next(START);
	backoff.next(START);
	backoff.opened(START);

	CHECK(backoff.next(START + Milliseconds(9999)).count() == 4000);
}

OVERLAY_TEST(BackoffForgetsAnOldConnectionOnTheNextFailure)
{
	overlay::Backoff backoff;

	backoff.opened(START);
	backoff.next(START + Milliseconds(20000));
	backoff.next(START + Milliseconds(20000));

	CHECK(backoff.next(START + Milliseconds(40000)).count() == 4000);
}

OVERLAY_TEST(RevokedDeviceDropsItsTokenAndNeverRedials)
{
	overlay::Backoff backoff;
	overlay::Redial redial = plan_for(overlay::CLOSE_TOKEN_GONE, backoff);

	CHECK(redial.drop_token);
	CHECK(!redial.again);
}

OVERLAY_TEST(EveryOtherEndKeepsTheToken)
{
	const int codes[] = {
		overlay::NO_CLOSE_CODE,
		1000,
		overlay::CLOSE_GOING_AWAY,
		1006,
		1008,
		1011,
		overlay::CLOSE_RESTARTING,
		overlay::CLOSE_TRY_LATER,
		4001,
		4003,
		overlay::CLOSE_REPLACED,
	};

	for (int code : codes) {
		overlay::Backoff backoff;
		overlay::Redial redial = plan_for(code, backoff);

		CHECK(!redial.drop_token);
		CHECK(redial.again);
	}
}

OVERLAY_TEST(ReplacedDeviceWaitsFiveMinutes)
{
	overlay::Backoff backoff;

	CHECK(plan_for(overlay::CLOSE_REPLACED, backoff).wait == std::chrono::minutes(5));
	CHECK(zero_jitter(overlay::CLOSE_REPLACED, backoff).wait == std::chrono::minutes(5));
}

OVERLAY_TEST(DeployRedialsWithinTenSeconds)
{
	overlay::Backoff backoff;

	CHECK(plan_for(overlay::CLOSE_GOING_AWAY, backoff).wait == std::chrono::seconds(10));
	CHECK(plan_for(overlay::CLOSE_RESTARTING, backoff).wait == std::chrono::seconds(10));
	CHECK(zero_jitter(overlay::CLOSE_RESTARTING, backoff).wait == Milliseconds(0));
}

OVERLAY_TEST(DeployDoesNotSpendTheBackoff)
{
	overlay::Backoff backoff;

	plan_for(overlay::CLOSE_RESTARTING, backoff);

	CHECK(backoff.next(START).count() == 1000);
}

OVERLAY_TEST(TryLaterWaitsLong)
{
	overlay::Backoff backoff;

	CHECK(zero_jitter(overlay::CLOSE_TRY_LATER, backoff).wait == std::chrono::minutes(5));
	CHECK(plan_for(overlay::CLOSE_TRY_LATER, backoff).wait == std::chrono::minutes(6));
}

OVERLAY_TEST(BrokenLinkTakesFullJitterOverTheBackoff)
{
	overlay::Backoff backoff;

	CHECK(plan_for(overlay::NO_CLOSE_CODE, backoff).wait == Milliseconds(1000));
	CHECK(plan_for(overlay::NO_CLOSE_CODE, backoff).wait == Milliseconds(2000));
	CHECK(zero_jitter(overlay::NO_CLOSE_CODE, backoff).wait == Milliseconds(0));
	CHECK(plan_for(overlay::NO_CLOSE_CODE, backoff).wait == Milliseconds(8000));
}

OVERLAY_TEST(CloseCodeIsReadBigEndian)
{
	const char revoked[] = {0x0f, static_cast<char>(0xa2), 'x'};
	const char normal[] = {0x03, static_cast<char>(0xe8)};

	CHECK(overlay::close_code_of(revoked, 3) == 4002);
	CHECK(overlay::close_code_of(normal, 2) == 1000);
}

OVERLAY_TEST(CloseWithoutACodeHasNone)
{
	CHECK(overlay::close_code_of("", 0) == overlay::NO_CLOSE_CODE);
	CHECK(overlay::close_code_of("x", 1) == overlay::NO_CLOSE_CODE);
}
